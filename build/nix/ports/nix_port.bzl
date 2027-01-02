"""One Nix package per port, from its checked package contents (BAZEL-PORTS-NIX).

nix_port turns the output of port_install (the tree usr/local/... and the sorted file list the plist check wrote) into
    <name>/files.tar      the files as one tar (store modes), which the derivation unpacks
    <name>/install.list   f <store mode> <real mode> <path> | s <path> <target>
    <name>/plist          the file list of the port, kept as nix-support/plist
    <name>/default.nix    the derivation: `{ deps ? [] }: derivation { ... }`
    <name>/needs.txt      DT_NEEDED sonames of every ELF file installed
    <name>/provides.txt   DT_SONAME of every shared object installed
    <name>/rdeps.txt      the packages of RUN_DEPENDS and LIB_DEPENDS (pnames)
Only what the plist lists is in the package, so what the plist check accepted is what Nix stores. Like nix_install of the
src module, the package has the layout of the installed port under $out, the Nix store cannot hold setuid or
group/other-writable files, so the real mode stays in $out/nix-support/install-manifest.

nix_ports_index reads those files of all packages and writes ports.nix, an attribute set with every package, each given
its run-time closure: the declared dependencies plus the packages that provide the sonames its ELF files need.
nix_ports() makes the packages and the index from the generated tables (nix/tables/*.bzl): see Tools/bazel/nixports.py.
Only origins with a :pkg port_install get a package (port_origins.bzl, written by port_origins.lua).
"""

load("//build/nix/ports:port_origins.bzl", "PORT_ORIGINS")
load("//build/ports:origins.bzl", "EXCLUDED_ORIGIN_PREFIXES", "ORIGIN_PKG")
load("//build/ports:ports.bzl", "PortInfo")

NixPortInfo = provider(fields = ["pname", "needs", "provides", "rdeps"], doc = "Closure inputs of one nix_port package.")

def _nix_port_impl(ctx):
    d = ctx.label.name
    root = ctx.attr.pkg[PortInfo].root
    plist = ctx.attr.pkg[PortInfo].plist
    tarball = ctx.actions.declare_file(d + "/files.tar")
    manifest = ctx.actions.declare_file(d + "/install.list")
    needs = ctx.actions.declare_file(d + "/needs.txt")
    provides = ctx.actions.declare_file(d + "/provides.txt")
    plist_copy = ctx.actions.declare_file(d + "/plist")
    rdeps = ctx.actions.declare_file(d + "/rdeps.txt")
    ctx.actions.write(rdeps, "".join([x + "\n" for x in ctx.attr.rdeps]))
    ctx.actions.run(
        executable = ctx.executable._nixtool,
        arguments = ["port", root.path, plist.path, tarball.path, manifest.path, needs.path, provides.path, plist_copy.path],
        inputs = [root, plist],
        outputs = [tarball, manifest, needs, provides, plist_copy],
        mnemonic = "NixPortStage",
        progress_message = "Staging Nix package %s" % ctx.attr.pname,
        execution_requirements = {"block-network": "1"},  # "requires-network", whatever its value, allows it
    )
    builder = ctx.actions.declare_file(d + "/builder.sh")
    ctx.actions.expand_template(template = ctx.file._builder, output = builder, substitutions = {})
    nix = ctx.actions.declare_file(d + "/default.nix")
    ctx.actions.expand_template(
        template = ctx.file._template,
        output = nix,
        substitutions = {
            "@PNAME@": ctx.attr.pname,
            "@VERSION@": ctx.attr.version,
            "@SYSTEM@": ctx.attr.system,
            "@ORIGIN@": ctx.attr.origin,
        },
    )
    return [
        DefaultInfo(files = depset([tarball, manifest, needs, provides, plist_copy, rdeps, builder, nix])),
        NixPortInfo(pname = ctx.attr.pname, needs = needs, provides = provides, rdeps = rdeps),
    ]

nix_port = rule(
    implementation = _nix_port_impl,
    attrs = {
        "pkg": attr.label(mandatory = True, providers = [PortInfo], doc = "The port_install target (//category/port:pkg)."),
        "pname": attr.string(mandatory = True),
        "version": attr.string(default = "0"),
        "origin": attr.string(mandatory = True, doc = "category/port"),
        "rdeps": attr.string_list(doc = "pnames of the packages of the port's RUN_DEPENDS and LIB_DEPENDS."),
        "system": attr.string(default = "x86_64-freebsd", doc = "Nix system: x86_64-freebsd or aarch64-freebsd."),
        "_nixtool": attr.label(default = "//build/tools:nixtool", executable = True, cfg = "exec"),
        "_builder": attr.label(default = "//build/nix/ports:builder.sh", allow_single_file = True),
        "_template": attr.label(default = "//build/nix/ports:default.nix.tpl", allow_single_file = True),
    },
)

def _index_impl(ctx):
    out = ctx.actions.declare_file(ctx.label.name + ".nix")
    unres = ctx.actions.declare_file(ctx.label.name + ".unresolved")
    report = ctx.actions.declare_file(ctx.label.name + ".report")
    rows = []
    inputs = []
    for p in sorted(ctx.attr.pkgs, key = lambda p: p[NixPortInfo].pname):
        i = p[NixPortInfo]
        rows.append("%s\t%s\t%s\t%s\t%s" % (i.pname, p.label.name, i.provides.path, i.needs.path, i.rdeps.path))
        inputs += [i.provides, i.needs, i.rdeps]
    list_file = ctx.actions.declare_file(ctx.label.name + ".list")
    ctx.actions.write(list_file, "\n".join(rows) + "\n")
    ctx.actions.run(
        executable = ctx.executable._nixtool,
        arguments = ["port-index", list_file.path, out.path, unres.path, report.path],
        inputs = inputs + [list_file],
        outputs = [out, unres, report],
        mnemonic = "NixPortIndex",
    )
    return [DefaultInfo(files = depset([out, unres, report, list_file]))]

nix_ports_index = rule(
    implementation = _index_impl,
    attrs = {
        "pkgs": attr.label_list(providers = [NixPortInfo]),
        "_nixtool": attr.label(default = "//build/tools:nixtool", executable = True, cfg = "exec"),
    },
)

def _excluded(origin):
    for pre in EXCLUDED_ORIGIN_PREFIXES:
        if origin == pre or origin.startswith(pre + "/"):
            return True
    return False

def _check_excluded(origin):
    if not _excluded(origin):
        fail("%s has no package: not in ORIGIN_PKG and not in EXCLUDED_ORIGIN_PREFIXES (build/ports/origins.bzl)" % origin)
    return True

def target_of(origin):
    return origin.replace("/", "_")

def pname_of(origin):
    return origin.replace("/", "-")

def names_of(rows):
    """The labels (in this package) of the packages of the table rows."""
    return [":" + target_of(r.split("|")[0]) for r in rows if r.split("|")[0] in PORT_ORIGINS or (r.split("|")[0] not in ORIGIN_PKG and not _check_excluded(r.split("|")[0]))]

def nix_ports(rows):
    """One nix_port per row `origin|version|rdep-origins` (comma separated) whose origin has a port package (PORT_ORIGINS); the names of the targets, in row order."""
    names = []
    for row in rows:
        f = row.split("|")
        origin = f[0]
        if origin not in ORIGIN_PKG:
            if not _excluded(origin):
                fail("%s has no package: not in ORIGIN_PKG and not in EXCLUDED_ORIGIN_PREFIXES (build/ports/origins.bzl)" % origin)
            continue
        if origin not in PORT_ORIGINS:
            continue  # a native package, or a port that is not in the tree: there is no port_install to wrap
        nix_port(
            name = target_of(origin),
            pname = pname_of(origin),
            version = f[1],
            origin = origin,
            pkg = ORIGIN_PKG[origin] + ":pkg",
            rdeps = [pname_of(o) for o in f[2].split(",") if o],
            system = select({
                "@platforms//cpu:aarch64": "aarch64-freebsd",
                "//conditions:default": "x86_64-freebsd",
            }),
            tags = ["nix_port"],
        )
        names.append(target_of(origin))
    return names
