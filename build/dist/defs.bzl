"""dist_set: a DIST-001 set from Bazel-built components (INSTALL-001, image-assembly step 2).

The packages are nix_install targets (build/nix/world/install.bzl). One action lays each out as a store directory
(build/dist/mkindex.py), writes the package index and packs the manifest's closure into a chunk store with
build/closure/mkdist.py. Nothing is signed: signing is a release step outside the build, and no key reaches Bazel. The set is
named ``<manifest>-partial`` while roots of the manifest (Nix, ports) are not among the packages; the report says which.
"""

load("//build/nix:defs.bzl", BundleInfo = "NixPkgInfo")
load("//build/nix/world:install.bzl", "NixPkgInfo")

def _dist_set_impl(ctx):
    dist = ctx.actions.declare_directory(ctx.label.name + "/dist")
    store = ctx.actions.declare_directory(ctx.label.name + "/store")
    report = ctx.actions.declare_file(ctx.label.name + ".report")
    index = ctx.actions.declare_file(ctx.label.name + ".index.json")   # the package index (with its conflicts list)
    log = ctx.actions.declare_file(ctx.label.name + ".log")            # what mkindex and mkdist said: conflicts, missing refs, withheld packages
    rows, inputs = [], []
    refs = {str(k.label): v for k, v in ctx.attr.refs.items()}   # label -> the ref a manifest root names it by
    for p in ctx.attr.pkgs:
        i = p[NixPkgInfo] if NixPkgInfo in p else p[BundleInfo]   # a world nix_install, or a nix_pkg bundle of an upstream_build
        ref = refs.get(str(p.label)) or "bazel://%s:%s" % (p.label.package, p.label.name)
        rows.append("\t".join([ref, i.pname, i.version, i.tree.path, i.manifest.path, i.needs.path, i.provides.path, ",".join(i.license_perms or [])]))
        inputs += [i.tree, i.manifest, i.needs, i.provides]
    list_file = ctx.actions.declare_file(ctx.label.name + ".list")
    ctx.actions.write(list_file, "\n".join(sorted(rows)) + "\n")
    tools = [ctx.file._mkindex, ctx.file._dist, ctx.file._mkdist, ctx.file._manifest] + ctx.files.manifests
    ctx.actions.run_shell(
        inputs = inputs + [list_file] + tools,
        outputs = [dist, store, report, index, log],
        mnemonic = "DistSet",
        progress_message = "Packing the %s set %s" % (ctx.attr.manifest, ctx.label.name),
        command = """set -e
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
python3 {mkindex} --list {lst} --store {store} --index "$W/index.json" --allow-conflicts 2> {log}
cp "$W/index.json" {index}
python3 {mkdist} set {name} --arch {arch} --index "$W/index.json" --out {out} --abi {abi} --dir {profiles} --partial > {report} 2>> {log}
""".format(
            mkindex = ctx.file._mkindex.path,
            mkdist = ctx.file._mkdist.path,
            lst = list_file.path,
            name = ctx.attr.manifest,
            arch = ctx.attr.arch,
            abi = ctx.attr.abi,
            store = store.path,
            out = dist.path,
            report = report.path,
            index = index.path,
            log = log.path,
            profiles = ctx.files.manifests[0].dirname,
        ),
        use_default_shell_env = True,
    )
    return [DefaultInfo(files = depset([dist, store, report, index, log]))]

dist_set = rule(
    implementation = _dist_set_impl,
    attrs = {
        "pkgs": attr.label_list(mandatory = True, providers = [[NixPkgInfo], [BundleInfo]], doc = "nix_install targets (members of world:members) and nix_pkg bundles of ports (reached by their ref)."),
        "refs": attr.label_keyed_string_dict(doc = "Package label -> the ref of the manifest root it satisfies (port:devel/git, bazel://pkgs/core/farmd:farmd_nix)."),
        "manifest": attr.string(default = "base", doc = "Name of the distribution manifest (profiles/<name>.manifest.json)."),
        "arch": attr.string(mandatory = True, values = ["amd64", "aarch64"]),
        "abi": attr.string(mandatory = True, doc = "The set's ABI string, e.g. freebsd16.0-amd64."),
        "manifests": attr.label(default = "//profiles:manifests", allow_files = True),
        "_mkindex": attr.label(default = "//build/dist:mkindex.py", allow_single_file = True),
        "_dist": attr.label(default = "//build/dist:dist.py", allow_single_file = True),
        "_mkdist": attr.label(default = "//build/closure:mkdist.py", allow_single_file = True),
        "_manifest": attr.label(default = "//build/closure:manifest.py", allow_single_file = True),
    },
)
