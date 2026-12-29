"""Unified package staging rules for in-tree and upstream modules (MONO-001).

Both daemonarchy_pkg (for native Bazel targets) and upstream_build (for fetched upstream build systems
such as CMake, Meson, Autotools, Cargo, Go, or PEP 517) emit the same PkgOutputInfo provider.
"""

load(":providers.bzl", "BuildDepsInfo", "KernelKbiInfo", "PkgOutputInfo", "STRATA", "SbomInfo")

# What a build must not read from the worker: the prefixes of hermetic-cc's deny list (system/hermetic-cpp/hcc.cpp) that cmake would
# otherwise search by itself. cmake treats /usr/local as a system prefix on FreeBSD.
_CMAKE_IGNORE = "/usr/local:/opt:/usr/X11R6:/usr/pkg"

# Runs first in every hermetic recipe: sets up the compiler shims, the DA_HCC_* configuration and PATH/CC/CXX/CPP/CMAKE_TOOLCHAIN_FILE.
_HERMETIC_PRELUDE = "eval \"$(\"$DA_HCC_TOOL\" env)\"\n"

def _hermetic_env(ctx):
    """(inputs, env) that confine the compiler of an upstream_build action to declared inputs (docs/hermetic-builds.md).

    The compiler driver is hermetic-cc (system/hermetic-cpp), a program of this tree; the real compiler it runs is the worker's
    /usr/bin/cc and c++ (pinned by //build/sysroot:fingerprint), or the clang built from this tree with --//build/sysroot:native_cc.
    There is no opt-out and no fallback to the worker's headers or libraries.
    It runs it with -nostdinc -nostdinc++ and the headers the C toolchain of cc_* rules uses (//build/toolchain: the sysroot's
    libc++, compiler and base headers, and the generated overlay), and removes the worker's /usr/local, /usr/include and /usr/lib
    from every -I, -L, -rpath and library operand.
    """
    root = ctx.file._sysroot_root.dirname
    croot = ctx.file._compiler_root.dirname
    inputs = list(ctx.files._sysroot_include) + list(ctx.files._compiler_include) + [ctx.file._sysroot_root, ctx.file._compiler_root, ctx.executable._hcc]
    isystem = [croot + "/include", root + "/include"]
    ov = ctx.file._overlay
    inputs.append(ov)
    isystem.append(ov.path)
    env = {
        "DA_HCC_TOOL": ctx.executable._hcc.path,
        "DA_HCC_CXX_ISYSTEM": root + "/include/c++/v1",
        "DA_HCC_ISYSTEM": ":".join(isystem),
        "DA_HCC_IDIRAFTER": ":".join([root + "/include/" + d for d in ["infiniband", "edit", "rpcsvc", "dev/filemon"]] + [ov.path + "/rpcsvc"]),
        "DA_HCC_CMAKE_IGNORE": _CMAKE_IGNORE,
        "DA_HCC_REAL": "/usr/bin/cc",
        "DA_HCC_REAL_CXX": "/usr/bin/c++",
    }
    native = [f for f in ctx.files._native if f.basename in ("clang", "ld.lld") or "/lib/" in f.path]
    clang = [f for f in native if f.basename == "clang"]
    lld = [f for f in native if f.basename == "ld.lld"]
    if clang and lld:
        inputs.extend(ctx.files._native)
        env["DA_HCC_REAL"] = clang[0].path
        env["DA_HCC_REAL_CXX"] = ""
        env["DA_HCC_PREARGS"] = "--ld-path=" + lld[0].path
        env["DA_HCC_LIBPATH"] = clang[0].dirname + "/../lib"
    # Strict: libraries come from the staged libc and base libraries of //build/sysroot:libs and from deps, never the worker's /usr/lib.
    inputs.append(ctx.file._libs)
    env["DA_HCC_LINK_SYSROOT"] = ctx.file._libs.path
    return inputs, env

def _daemonarchy_pkg_impl(ctx):
    spec = ctx.actions.declare_file(ctx.label.name + ".stage.spec")
    rows = []
    inputs = []
    seen = {}
    for target, dest_spec in ctx.attr.files.items():
        parts = dest_spec.split(":")
        dest_dir = parts[0].strip("/")
        mode = parts[1] if len(parts) > 1 else "0444"
        for f in target[DefaultInfo].files.to_list():
            name = ctx.attr.renames.get(f.basename, f.basename)
            dest = (dest_dir + "/" + name) if dest_dir else name
            if dest in seen:
                fail("%s: duplicate destination path %s" % (ctx.label, dest))
            seen[dest] = True
            inputs.append(f)
            rows.append("cp\t%s\t%s\t%s" % (f.path, dest, mode))
    for target in ctx.attr.man:
        for f in target[DefaultInfo].files.to_list():
            nm = ctx.attr.renames.get(f.basename, f.basename)
            sec = nm.rpartition(".")[2]
            if not sec:
                fail("%s: man page %s has no section suffix" % (ctx.label, nm))
            dest = "usr/share/man/man%s/%s.gz" % (sec, nm)
            if dest in seen:
                fail("%s: duplicate man page destination %s" % (ctx.label, dest))
            seen[dest] = True
            inputs.append(f)
            rows.append("gz\t%s\t%s\t0444" % (f.path, dest))
    ctx.actions.write(spec, "".join([r + "\n" for r in rows]))

    kbi_req = [(k[KernelKbiInfo].kind, k[KernelKbiInfo].digest_file) for k in ctx.attr.kbi_requires]
    kbi_prov = [(k[KernelKbiInfo].kind, k[KernelKbiInfo].digest_file) for k in ctx.attr.kbi_provides]
    compiled = depset(
        direct = ctx.attr.compiled_deps,
        transitive = [s[SbomInfo].entries for s in ctx.attr.sbom_deps],
    )
    origin = ctx.attr.origin or ctx.label.package or ctx.label.name
    return [
        DefaultInfo(files = depset([spec] + inputs)),
        PkgOutputInfo(
            pname = ctx.attr.pname,
            version = ctx.attr.version,
            origin = origin,
            owner = ctx.attr.owner,
            stratum = ctx.attr.stratum,
            root = None,
            stage_spec = spec,
            file_inputs = depset(inputs),
            links = ctx.attr.links,
            symlinks = ctx.attr.symlinks,
            modes = ctx.attr.modes,
            rdeps = ctx.attr.rdeps,
            compiled_deps = compiled,
            kbi_requires = kbi_req,
            kbi_provides = kbi_prov,
            aliases = ctx.attr.aliases,
            license_perms = ctx.attr.license_perms,
        ),
    ]

daemonarchy_pkg = rule(
    implementation = _daemonarchy_pkg_impl,
    attrs = {
        "pname": attr.string(mandatory = True),
        "version": attr.string(default = "1.7.0-dev"),
        "origin": attr.string(default = ""),
        "owner": attr.string(mandatory = True, doc = "Literate AI Component ID owning this package."),
        "stratum": attr.string(default = "system", values = STRATA),
        "files": attr.label_keyed_string_dict(
            allow_files = True,
            doc = "Target -> 'destdir[:octal_mode]' (DESTDIR-relative, unified /usr root).",
        ),
        "renames": attr.string_dict(doc = "Source basename -> installed basename."),
        "man": attr.label_list(allow_files = True, doc = "Manual pages gzipped into usr/share/man/man<N>."),
        "links": attr.string_list(doc = "Hard links as 'dest:target', both DESTDIR-relative."),
        "symlinks": attr.string_list(doc = "Symbolic links as 'dest:target'."),
        "modes": attr.string_list(doc = "dest:mode[:owner:group]: the real mode (the files entry's :mode already sets one) and the owner a file installs with; see upstream_build."),
        "rdeps": attr.string_list(doc = "Explicit runtime dependency pnames."),
        "compiled_deps": attr.string_list(doc = "Static compile-time SBOM entries '<eco>:<name>@<ver>[:<lic>[:<sha>]]'."),
        "sbom_deps": attr.label_list(providers = [SbomInfo]),
        "kbi_requires": attr.label_list(providers = [KernelKbiInfo]),
        "kbi_provides": attr.label_list(providers = [KernelKbiInfo]),
        "aliases": attr.string_list(doc = "Short user-facing names for pkg-names.tsv."),
        "license_perms": attr.string_list(doc = "LICENSE_PERMS words of the port (no-pkg-sell, no-pkg-mirror, no-dist-mirror, ...) recorded in the package metadata and the index report so the cache, release media and installer honour them."),
    },
    provides = [PkgOutputInfo],
)

# The build tools every upstream_build recipe gets from the monorepo instead of the worker (operator order 2026-12-26).
BUILDTOOLS = [
    "//pkgs/devel/cmake:cmake",
    "//pkgs/devel/gmake:gmake",
    "//pkgs/devel/ninja:ninja",
    "//pkgs/devel/meson:meson",
    "//pkgs/devel/pkgconf:root",
    "//pkgs/sysutils/patchelf:patchelf",  # the RPATH clean-up that ends most recipes
    "//pkgs/lang/python312:python312",  # the interpreter of meson (a Python program) and of the scripts of GLib and friends
    "//pkgs/devel/libz:root",  # python312's run-time libraries, found through LD_LIBRARY_PATH
    "//pkgs/devel/libffi:libffi",
    "//pkgs/security/openssl:root",
]

# The tools of a recipe that regenerates a configure script (autoreconf): `tools = AUTOTOOLS`. Autoconf, automake and libtool are installed
# under /usr like any package; _tool_prologue points them at the tool root they run from.
AUTOTOOLS = [
    "//pkgs/devel/autoconf:autoconf",
    "//pkgs/devel/automake:automake",
    "//pkgs/devel/libtool:libtool",
    "//pkgs/devel/gm4:gm4",
    "//pkgs/lang/perl542:perl542",
]

def _tool_prologue(ctx):
    """Shell that starts every recipe: PATH = declared tool roots, the worker's base system and then its /usr/local (perl, bison, gperf, flex ... that no package provides; build/rules policy 2026-12-28), and the environment that points autoconf, automake, libtool and m4 at the tool root they run from."""
    p = """_tp=""; _tl=""; _roots=""
_ifs=$IFS; IFS=:
for _r in $TOOL_ROOTS; do
  [ -n "$_r" ] || continue
  case "$_r" in /*) ;; *) _r="$PWD/$_r" ;; esac
  _tp="$_tp:$_r/$PREFIX/bin"; _tl="$_tl:$_r/$PREFIX/lib"; _roots="$_roots $_r"
done
IFS=$_ifs
PATH="${_tp#:}:/usr/bin:/bin:/usr/sbin:/sbin:/usr/local/bin:/usr/local/sbin"; LD_LIBRARY_PATH="${_tl#:}"
"""
    p += """for _r in $_roots; do
  _u="$_r/$PREFIX"
  [ -x "$_u/bin/autom4te" ] && { AUTOCONF="$_u/bin/autoconf"; AUTOHEADER="$_u/bin/autoheader"; AUTOM4TE="$_u/bin/autom4te"; AUTORECONF="$_u/bin/autoreconf"
    AUTOUPDATE="$_u/bin/autoupdate"; AUTOSCAN="$_u/bin/autoscan"; IFNAMES="$_u/bin/ifnames"; trailer_m4="$_u/share/autoconf/autoconf/trailer.m4"; autom4te_perllibdir="$_u/share/autoconf"; AC_MACRODIR="$_u/share/autoconf"
    AUTOM4TE_CFG="$(mktemp "${TMPDIR:-/tmp}/autom4te.cfg.XXXXXX")"; sed "s|/usr/share/autoconf|$_u/share/autoconf|g" "$_u/share/autoconf/autom4te.cfg" >"$AUTOM4TE_CFG"; export trailer_m4 AUTOCONF AUTOHEADER AUTOM4TE AUTORECONF AUTOUPDATE AUTOSCAN IFNAMES autom4te_perllibdir AC_MACRODIR AUTOM4TE_CFG; }
  [ -x "$_u/bin/automake" ] && { AUTOMAKE="$_u/bin/automake"; ACLOCAL="$_u/bin/aclocal --system-acdir=$_u/share/aclocal"; for _d in "$_u"/share/automake-*; do AUTOMAKE_LIBDIR="$_d"; perllibdir="$_d"; PERL5LIB="$_d${PERL5LIB:+:$PERL5LIB}"; done
    for _d in "$_u"/share/aclocal-*; do ACLOCAL_AUTOMAKE_DIR="$_d"; done; export AUTOMAKE ACLOCAL AUTOMAKE_LIBDIR perllibdir PERL5LIB ACLOCAL_AUTOMAKE_DIR; }
  [ -x "$_u/bin/libtoolize" ] && { LIBTOOLIZE="$_u/bin/libtoolize"; _lt_pkgdatadir="$_u/share/libtool-src"; export LIBTOOLIZE _lt_pkgdatadir; }
  [ -d "$_u/share/bison/m4sugar" ] && { BISON_PKGDATADIR="$_u/share/bison"; export BISON_PKGDATADIR; }
  [ -x "$_u/bin/m4" ] && { M4="$_u/bin/m4"; export M4; }
  [ -d "$_u/share/aclocal" ] && ACLOCAL_PATH="$_u/share/aclocal${ACLOCAL_PATH:+:$ACLOCAL_PATH}" && export ACLOCAL_PATH
done
export PATH LD_LIBRARY_PATH
"""
    if not [t for t in ctx.attr.tools if t.label.name == "autoconf"]:
        # Maintainer mode off: a source tree whose file times make `make` think configure.ac or aclocal.m4 is newer than its outputs (shards,
        # extraction, patches) must not re-run aclocal-1.16 and friends. Variables in MAKEFLAGS override the Makefile's own. A recipe that
        # regenerates the build system (tools = AUTOTOOLS) runs the real tools.
        p += 'MAKEFLAGS="${MAKEFLAGS:+$MAKEFLAGS }-- ACLOCAL=: AUTOMAKE=: AUTOCONF=: AUTOHEADER=: AUTORECONF=:"; export MAKEFLAGS\n'
    if hasattr(ctx.attr, "_buildtools"):
        # The one guard kept: each packaged build tool resolves into a declared root, never to the worker's copy.
        p += """for _t in cmake meson ninja gmake pkgconf pkg-config python3 patchelf; do
  _p="$(command -v "$_t" 2>/dev/null || true)"
  case "$_p" in "$PWD"/*) ;; *) echo "upstream_build: $_t resolves to '$_p', not to a declared tool root" >&2; exit 1 ;; esac
done
"""
    return p

def _upstream_build_impl(ctx):
    """Build and stage an upstream package into a DESTDIR tree, emitting PkgOutputInfo."""
    stage = ctx.actions.declare_directory(ctx.label.name + ".stage")
    inputs = list(ctx.files.srcs)
    dep_roots = []
    closure = []  # BuildDepsInfo of the deps: their dependencies' roots, for the pkg-config files only
    for d in ctx.attr.deps:
        info = d[PkgOutputInfo]
        if BuildDepsInfo in d:
            closure.append(d[BuildDepsInfo].roots)
        if info.root:
            dep_roots.append(info.root)
            inputs.append(info.root)
        elif info.stage_spec:
            inputs.append(info.stage_spec)
            inputs.extend(info.file_inputs.to_list())
    tool_roots = []
    for t in ctx.attr.tools + getattr(ctx.attr, "_buildtools", []):
        info = t[PkgOutputInfo]
        if info.root and info.root not in tool_roots:
            tool_roots.append(info.root)
            inputs.append(info.root)

    hermetic_inputs, hermetic_env = _hermetic_env(ctx)
    inputs.extend(hermetic_inputs)
    env = dict(ctx.attr.env)
    env.update(hermetic_env)
    env["STAGE_OUT"] = stage.path
    env["PREFIX"] = ctx.attr.prefix
    env["DEP_ROOTS"] = ":".join([r.path for r in dep_roots])
    closure_roots = depset(direct = dep_roots, transitive = closure)
    pc_only = [r for r in closure_roots.to_list() if r not in dep_roots]
    inputs.extend(pc_only)
    env["PC_ROOTS"] = ":".join([r.path for r in pc_only])
    env["TOOL_ROOTS"] = ":".join([r.path for r in tool_roots])
    srcs_joined = " ".join([f.path for f in ctx.files.srcs])
    env["SRCS"] = srcs_joined if len(srcs_joined) < 100000 else ""  # a reference component (boost) has too many files for one environment variable

    ctx.actions.run_shell(
        inputs = inputs,
        outputs = [stage],
        mnemonic = "UpstreamBuild",
        progress_message = "Building upstream package %s (%s)" % (ctx.attr.pname, ctx.attr.build_system),
        # The tool prologue (PATH of the tool roots and the base system) first, then hermetic-cc, which puts its cc/c++/cpp shims in front.
        command = "set -eu\nmkdir -p \"$STAGE_OUT\"\n" + _tool_prologue(ctx) + _HERMETIC_PRELUDE + ctx.attr.cmd,
        env = env,
        execution_requirements = {"requires-network": "0"},
    )

    compiled = depset(
        direct = ctx.attr.compiled_deps,
        transitive = [s[SbomInfo].entries for s in ctx.attr.sbom_deps],
    )
    origin = ctx.attr.origin or ctx.label.package or ctx.label.name
    return [
        DefaultInfo(files = depset([stage])),
        BuildDepsInfo(roots = depset(direct = [stage], transitive = [closure_roots])),
        PkgOutputInfo(
            pname = ctx.attr.pname,
            version = ctx.attr.version,
            origin = origin,
            owner = ctx.attr.owner,
            stratum = ctx.attr.stratum,
            root = stage,
            stage_spec = None,
            file_inputs = depset([]),
            links = ctx.attr.links,
            symlinks = ctx.attr.symlinks,
            modes = ctx.attr.modes,
            rdeps = ctx.attr.rdeps,
            compiled_deps = compiled,
            kbi_requires = [],
            kbi_provides = [],
            aliases = ctx.attr.aliases,
            license_perms = ctx.attr.license_perms,
        ),
    ]

_UPSTREAM_ATTRS = {
        "pname": attr.string(mandatory = True),
        "version": attr.string(mandatory = True),
        "origin": attr.string(default = ""),
        "owner": attr.string(mandatory = True),
        "stratum": attr.string(default = "app", values = STRATA),
        "build_system": attr.string(default = "custom"),
        "prefix": attr.string(default = "usr"),
        "srcs": attr.label_list(allow_files = True, mandatory = True),
        "deps": attr.label_list(providers = [PkgOutputInfo]),
        "tools": attr.label_list(providers = [PkgOutputInfo], cfg = "exec", doc = "Packages whose bin directories lead PATH (and lib directories LD_LIBRARY_PATH) in the action: build tools run on the worker, so they are built for the exec platform."),
        "env": attr.string_dict(),
        "cmd": attr.string(mandatory = True, doc = "Shell recipe writing installed files under $STAGE_OUT."),
        "links": attr.string_list(),
        "symlinks": attr.string_list(),
        "modes": attr.string_list(doc = "dest:mode[:owner:group] for a staged file, e.g. usr/bin/sudo:4111:root:wheel. Written to the package manifest (install.list) because the stage and the Nix store cannot carry setuid or ownership; the installer applies it."),
        "rdeps": attr.string_list(),
        "compiled_deps": attr.string_list(),
        "sbom_deps": attr.label_list(providers = [SbomInfo]),
        "aliases": attr.string_list(),
        "license_perms": attr.string_list(doc = "LICENSE_PERMS words of the port; see daemonarchy_pkg."),
        "_hcc": attr.label(default = "//system/hermetic-cpp:hermetic_cc", executable = True, cfg = "exec"),
        "_sysroot_include": attr.label(default = "//build/sysroot:include"),
        "_sysroot_root": attr.label(default = "//build/sysroot:root", allow_single_file = True),
        "_compiler_include": attr.label(default = "//build/sysroot:compiler_include"),
        "_compiler_root": attr.label(default = "//build/sysroot:compiler_root", allow_single_file = True),
        "_overlay": attr.label(default = "//build/sysroot:overlay", allow_single_file = True),
        "_libs": attr.label(default = "//build/sysroot:libs_upstream", allow_single_file = True),
        "_native": attr.label(default = "//build/toolchain:native_files"),
}

# upstream_build: the recipe's PATH holds the monorepo build tools (BUILDTOOLS: cmake, meson, ninja, gmake, pkgconf and the python meson
# runs on), the base system, and last the worker's /usr/local/bin (docs/roadmap/build-environment-policy-20261228.md).
upstream_build = rule(
    implementation = _upstream_build_impl,
    attrs = dict(_UPSTREAM_ATTRS, _buildtools = attr.label_list(default = BUILDTOOLS, cfg = "exec", providers = [PkgOutputInfo])),
    provides = [PkgOutputInfo],
)

# upstream_seed: the same, for the packages BUILDTOOLS is made of (a tool cannot be built with itself); it gets only the tools it names.
upstream_seed = rule(
    implementation = _upstream_build_impl,
    attrs = _UPSTREAM_ATTRS,
    provides = [PkgOutputInfo],
)
