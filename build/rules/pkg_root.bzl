"""pkg_root: turn in-tree C libraries into a PkgOutputInfo root under /usr (MONO-001).

An in-tree cc_library / cc_binary(linkshared) set has no staged tree, so upstream_build cannot take it as a dependency
(deps contribute DEP_ROOTS only when they carry a root). pkg_root stages one:

    <root>/usr/include/...        hdrs, with hdr_strip removed from each path (default: the file name)
    <root>/usr/lib/<name>         every shared file; for lib<x>.so.<N> the development link lib<x>.so is added
    <root>/usr/lib/lib<x>.a       the static archive of every cc_library in static
    <root>/usr/bin/<name>         programs
    <root>/usr/libdata/pkgconfig/<n>.pc  generated, prefix=/usr; build/rules/dep_env.sh rewrites prefix to the dependency root

No /usr/local anywhere.  CMake config files are not generated (consumers use pkg-config).
"""

load("@rules_cc//cc/common:cc_info.bzl", "CcInfo")
load(":providers.bzl", "PkgOutputInfo", "STRATA")

def _static_archive(dep):
    if CcInfo not in dep:
        fs = dep.files.to_list()
        if len(fs) != 1:
            fail("%s must provide exactly one archive" % dep.label)
        return fs[0]
    for li in dep[CcInfo].linking_context.linker_inputs.to_list():
        if li.owner == dep.label:
            for l in li.libraries:
                a = l.pic_static_library or l.static_library
                if a:
                    return a
    fail("%s has no static archive" % dep.label)

def _pkg_root_impl(ctx):
    out = ctx.actions.declare_directory(ctx.label.name + ".root")
    inputs = []
    lines = []  # kind|src|dest (dest relative to usr/)
    for f in ctx.files.hdrs:
        p = f.short_path
        dest = f.basename
        if ctx.attr.hdr_strip and ctx.attr.hdr_strip in p:
            dest = p.split(ctx.attr.hdr_strip, 1)[1].lstrip("/")
        lines.append("f|%s|include/%s" % (f.path, dest))
        inputs.append(f)
    for dep, name in ctx.attr.shared.items():
        fs = dep.files.to_list()
        if len(fs) != 1:
            fail("%s must provide exactly one file" % dep.label)
        lines.append("f|%s|lib/%s" % (fs[0].path, name))
        inputs.append(fs[0])
        i = name.find(".so.")
        if i > 0:
            lines.append("l|%s|lib/%s" % (name, name[:i + 3]))
    for dep, name in ctx.attr.static.items():
        a = _static_archive(dep)
        lines.append("f|%s|lib/%s" % (a.path, name))
        inputs.append(a)
    for dep, name in ctx.attr.bins.items():
        fs = dep.files.to_list()
        lines.append("x|%s|bin/%s" % (fs[0].path, name))
        inputs.append(fs[0])
    for s in ctx.attr.symlinks:  # "dest:target", dest relative to usr/
        d, t = s.split(":", 1)
        lines.append("l|%s|%s" % (t, d))
    for pc in ctx.attr.pc:
        # name|description|libs|cflags|requires|libs_private
        f = ctx.attr.pc[pc].split("|")
        text = "prefix=/usr\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\n\nName: %s\nDescription: %s\nVersion: %s\nLibs: -L${libdir} %s\nCflags: -I${includedir} %s\n" % (pc, f[0], ctx.attr.version, f[1], f[2] if len(f) > 2 else "")
        if len(f) > 3 and f[3]:
            text += "Requires: %s\n" % f[3]
        if len(f) > 4 and f[4]:
            text += "Libs.private: %s\n" % f[4]
        w = ctx.actions.declare_file("%s.%s.pc" % (ctx.label.name, pc))
        ctx.actions.write(w, text)
        lines.append("f|%s|libdata/pkgconfig/%s.pc" % (w.path, pc))
        inputs.append(w)
    spec = ctx.actions.declare_file(ctx.label.name + ".spec")
    ctx.actions.write(spec, "\n".join(lines) + "\n")
    ctx.actions.run_shell(
        inputs = inputs + [spec],
        outputs = [out],
        mnemonic = "PkgRoot",
        progress_message = "Staging root of %s" % ctx.attr.pname,
        command = """set -eu
R="%s/usr"; mkdir -p "$R"
while IFS="|" read -r k s d; do
  [ -n "$k" ] || continue
  mkdir -p "$R/$(dirname "$d")"
  case "$k" in
    f) cp -L "$s" "$R/$d" ;;
    x) cp -L "$s" "$R/$d"; chmod 755 "$R/$d" ;;
    l) ln -sf "$s" "$R/$d" ;;
  esac
done < %s""" % (out.path, spec.path),
    )
    return [
        DefaultInfo(files = depset([out])),
        PkgOutputInfo(
            pname = ctx.attr.pname,
            version = ctx.attr.version,
            origin = ctx.attr.origin or ctx.label.package,
            owner = ctx.attr.owner,
            stratum = ctx.attr.stratum,
            root = out,
            stage_spec = None,
            file_inputs = depset([]),
            links = [],
            symlinks = [],
            rdeps = ctx.attr.rdeps,
            compiled_deps = depset([]),
            kbi_requires = [],
            kbi_provides = [],
            modes = [],
            aliases = [],
        ),
    ]

pkg_root = rule(
    implementation = _pkg_root_impl,
    attrs = {
        "pname": attr.string(mandatory = True),
        "version": attr.string(mandatory = True),
        "origin": attr.string(default = ""),
        "owner": attr.string(mandatory = True),
        "stratum": attr.string(default = "core", values = STRATA),
        "hdrs": attr.label_list(allow_files = True),
        "hdr_strip": attr.string(doc = "Path fragment up to which a header path is cut, e.g. include/ (default: file name only)."),
        "shared": attr.label_keyed_string_dict(doc = "linkshared cc_binary -> installed file name, e.g. libz.so.6.", allow_files = True),
        "static": attr.label_keyed_string_dict(allow_files = True, doc = "cc_library or a target yielding one archive -> archive name, e.g. libz.a."),
        "bins": attr.label_keyed_string_dict(allow_files = True),
        "symlinks": attr.string_list(doc = "dest:target, dest relative to usr/."),
        "pc": attr.string_dict(doc = "pkg-config module -> description|libs|cflags|requires|libs.private."),
        "rdeps": attr.string_list(),
    },
    provides = [PkgOutputInfo],
)
