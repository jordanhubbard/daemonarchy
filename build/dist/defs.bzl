"""dist_set: a DIST-001 set from Bazel-built components (INSTALL-001, image-assembly step 2).

The packages are nix_install targets (build/nix/world/install.bzl). One action (`disttool dist-set`, //build/tools) lays each out as a store
directory, writes the package index and packs the manifest's closure into a chunk store. Nothing is signed: signing is a release step
outside the build, and no key reaches Bazel. The set is named ``<manifest>-partial`` while roots of the manifest (Nix, ports) are not among the packages; the report says which.
"""

load("//build/nix:defs.bzl", "NixClosureInfo", "nix_closure_aspect")
load("//build/nix/world:install.bzl", "NixPkgInfo")

def _dist_set_impl(ctx):
    dist = ctx.actions.declare_directory(ctx.label.name + "/dist")
    store = ctx.actions.declare_directory(ctx.label.name + "/store")
    report = ctx.actions.declare_file(ctx.label.name + ".report")
    index = ctx.actions.declare_file(ctx.label.name + ".index.json")   # the package index (with its conflicts list)
    log = ctx.actions.declare_file(ctx.label.name + ".log")            # what mkindex and mkdist said: conflicts, missing refs, withheld packages
    rows, inputs = [], []
    names, refs, wanted = {}, {}, []
    for p in ctx.attr.pkgs:
        i = p[NixPkgInfo]
        ref = "bazel://%s:%s" % (p.label.package, p.label.name)
        names[i.pname] = True
        refs[ref] = True
        rows.append("\t".join([ref, i.pname, i.version, i.tree.path, i.manifest.path, i.needs.path, i.provides.path, ",".join(i.license_perms or [])]))
        inputs += [i.tree, i.manifest, i.needs, i.provides]
    for i in depset(transitive = [r[NixClosureInfo].rows for r in ctx.attr.closure_roots]).to_list():
        names[i.pname] = True
        wanted += [(i.ref, d) for d in i.rdeps]
        if i.ref in refs:
            continue
        refs[i.ref] = True
        rows.append("\t".join([i.ref, i.pname, i.version, i.tree.path, i.manifest.path, i.needs.path, i.provides.path, ",".join(i.license_perms)]))
        inputs += [i.tree, i.manifest, i.needs, i.provides]
    lacking = sorted(["%s needs %s" % (ref, d) for ref, d in wanted if d not in names and d not in ctx.attr.rdep_gaps])
    if lacking:
        fail("%s: run-time dependencies that no package of the set provides (add a root, or list it in rdep_gaps):\n  %s" % (ctx.label, "\n  ".join(lacking)))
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
        ] + (["--strict"] if ctx.attr.strict else []) + [x for g in ctx.attr.gaps for x in ("--allow-missing", g)],
        inputs = inputs + [list_file] + ctx.files.manifests,
        outputs = [dist, store, report, index, log],
        mnemonic = "DistSet",
        progress_message = "Packing the %s set %s" % (ctx.attr.manifest, ctx.label.name),
    )
    return [DefaultInfo(files = depset([dist, store, report, index, log]))]

dist_set = rule(
    implementation = _dist_set_impl,
    attrs = {
        "pkgs": attr.label_list(mandatory = True, providers = [NixPkgInfo], doc = "nix_install targets; every one is a member of world:members."),
        "closure_roots": attr.label_list(aspects = [nix_closure_aspect], doc = "Upstream and in-tree packages: each is packed with everything its deps name (nix_closure_aspect)."),
        "strict": attr.bool(doc = "Fail when a root of the manifest has no package and is not listed in gaps."),
        "gaps": attr.string_list(doc = "Manifest roots known to have no package yet (the set is still named -partial and the log lists them)."),
        "rdep_gaps": attr.string_list(doc = "pnames of run-time dependencies known to have no package yet."),
        "manifest": attr.string(default = "base", doc = "Name of the distribution manifest (profiles/<name>.manifest.json)."),
        "arch": attr.string(mandatory = True, values = ["amd64", "aarch64"]),
        "abi": attr.string(mandatory = True, doc = "The set's ABI string, e.g. freebsd16.0-amd64."),
        "manifests": attr.label(default = "//profiles:manifests", allow_files = True),
        "_disttool": attr.label(default = "//build/tools:disttool", executable = True, cfg = "exec"),
    },
)
