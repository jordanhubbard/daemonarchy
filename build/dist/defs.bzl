"""dist_set: a DIST-001 set from Bazel-built components (INSTALL-001, image-assembly step 2).

The packages are nix_install targets (build/nix/world/install.bzl). One action (`disttool dist-set`, //build/tools) lays each out as a store
directory, writes the package index and packs the manifest's closure into a chunk store. Nothing is signed: signing is a release step
outside the build, and no key reaches Bazel. The set is named ``<manifest>-partial`` while roots of the manifest (Nix, ports) are not among the packages; the report says which.
"""

load("//build/nix:defs.bzl", UnifiedNixPkgInfo = "NixPkgInfo")
load("//build/nix/world:install.bzl", "NixPkgInfo")

def _dist_set_impl(ctx):
    dist = ctx.actions.declare_directory(ctx.label.name + "/dist")
    store = ctx.actions.declare_directory(ctx.label.name + "/store")
    report = ctx.actions.declare_file(ctx.label.name + ".report")
    index = ctx.actions.declare_file(ctx.label.name + ".index.json")   # the package index (with its conflicts list)
    log = ctx.actions.declare_file(ctx.label.name + ".log")            # what mkindex and mkdist said: conflicts, missing refs, withheld packages
    rows, inputs = [], []
    for p in ctx.attr.pkgs:
        i = p[NixPkgInfo] if NixPkgInfo in p else p[UnifiedNixPkgInfo]   # a nix_install package or a nix_pkg of a package (both lay out files/ and install.list alike)
        ref = "bazel://%s:%s" % (p.label.package, p.label.name)
        rows.append("\t".join([ref, i.pname, i.version, i.tree.path, i.manifest.path, i.needs.path, i.provides.path, ",".join(i.license_perms or [])]))
        inputs += [i.tree, i.manifest, i.needs, i.provides]
    list_file = ctx.actions.declare_file(ctx.label.name + ".list")
    ctx.actions.write(list_file, "\n".join(sorted(rows)) + "\n")
    ctx.actions.run(
        executable = ctx.executable._disttool,
        arguments = [
            "dist-set",
            "--list", list_file.path,
            "--store", store.path,
            "--index", index.path,
            "--name", ctx.attr.manifest,
            "--arch", ctx.attr.arch,
            "--abi", ctx.attr.abi,
            "--dir", ctx.files.manifests[0].dirname,
            "--out", dist.path,
            "--report", report.path,
            "--log", log.path,
        ],
        inputs = inputs + [list_file] + ctx.files.manifests,
        outputs = [dist, store, report, index, log],
        mnemonic = "DistSet",
        progress_message = "Packing the %s set %s" % (ctx.attr.manifest, ctx.label.name),
    )
    return [DefaultInfo(files = depset([dist, store, report, index, log]))]

dist_set = rule(
    implementation = _dist_set_impl,
    attrs = {
        "pkgs": attr.label_list(mandatory = True, providers = [[NixPkgInfo], [UnifiedNixPkgInfo]], doc = "nix_install targets (members of world:members) or nix_pkg targets (the manifest roots that are upstream_build packages and their runtime closure)."),
        "manifest": attr.string(default = "base", doc = "Name of the distribution manifest (profiles/<name>.manifest.json)."),
        "arch": attr.string(mandatory = True, values = ["amd64", "aarch64"]),
        "abi": attr.string(mandatory = True, doc = "The set's ABI string, e.g. freebsd16.0-amd64."),
        "manifests": attr.label(default = "//profiles:manifests", allow_files = True),
        "_disttool": attr.label(default = "//build/tools:disttool", executable = True, cfg = "exec"),
    },
)
