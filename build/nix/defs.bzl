"""Unified Nix packaging and global closure index rules for Daemonarchy 1.7 (MONO-001).

nix_pkg          converts any PkgOutputInfo (in-tree C, kernel, driver, or upstream_build) into a Nix package bundle
nix_system_index resolves DT_NEEDED, rdeps, and KBI bindings across all packages into one packages.nix + pkg-names.tsv
"""

load("//build/rules:providers.bzl", "PkgOutputInfo")

NixPkgInfo = provider(
    doc = "Unified Nix package bundle outputs consumed by nix_system_index.",
    fields = {
        "pname": "Canonical package name.",
        "pkg_dir": "Relative directory name inside the Bazel package output.",
        "meta": "JSON metadata file (pname, version, origin, owner, needs, provides, rdeps, kbi).",
        "needs": "Sorted DT_NEEDED sonames file.",
        "provides": "Sorted DT_SONAME file.",
        "rdeps": "Sorted explicit runtime deps file.",
        "manifest": "install.list file with store and real modes.",
        "tarball": "Deterministic files.tar.",
        "nix_file": "Generated default.nix.",
        "version": "Package version.",
        "tree": "The files directory (store modes applied): what dist_set lays out as a store directory.",
        "rdeps_names": "The package's declared run-time dependencies (pnames).",
        "license_perms": "LICENSE_PERMS words of the port; a set leaves out a package that may not be redistributed.",
    },
)

def _stage(ctx, info, d):
    """Stages one PkgOutputInfo under the directory `d` of the current package; returns the NixPkgInfo and its other outputs."""

    tree = ctx.actions.declare_directory(d + "/files")
    tarball = ctx.actions.declare_file(d + "/files.tar")
    manifest = ctx.actions.declare_file(d + "/install.list")
    needs = ctx.actions.declare_file(d + "/needs.txt")
    provides = ctx.actions.declare_file(d + "/provides.txt")
    rdeps = ctx.actions.declare_file(d + "/rdeps.txt")
    meta = ctx.actions.declare_file(d + "/meta.json")

    inputs = []
    args = ctx.actions.args()
    args.add("stage")
    args.add("--pname", info.pname)
    args.add("--version", info.version)
    args.add("--origin", info.origin)
    args.add("--owner", info.owner)
    args.add("--stratum", info.stratum)

    if info.stage_spec:
        inputs.append(info.stage_spec)
        inputs.extend(info.file_inputs.to_list())
        args.add("--spec", info.stage_spec.path)
    if info.root:
        inputs.append(info.root)
        args.add("--root", info.root.path)

    args.add("--links", "\n".join(info.links))
    args.add("--symlinks", "\n".join(info.symlinks))
    args.add("--modes", "\n".join(info.modes or []))
    args.add("--rdeps", "\n".join(info.rdeps))
    args.add("--compiled-deps", "\n".join(sorted(info.compiled_deps.to_list())))
    args.add("--aliases", "\n".join(info.aliases))
    args.add("--license-perms", "\n".join(getattr(info, "license_perms", None) or []))

    for kind, digest_file in info.kbi_requires:
        inputs.append(digest_file)
        args.add("--kbi-requires", "%s=%s" % (kind, digest_file.path))
    for kind, digest_file in info.kbi_provides:
        inputs.append(digest_file)
        args.add("--kbi-provides", "%s=%s" % (kind, digest_file.path))

    args.add("--out-tree", tree.path)
    args.add("--out-tar", tarball.path)
    args.add("--out-manifest", manifest.path)
    args.add("--out-needs", needs.path)
    args.add("--out-provides", provides.path)
    args.add("--out-rdeps", rdeps.path)
    args.add("--out-meta", meta.path)

    ctx.actions.run(
        executable = ctx.executable._nixtool,
        inputs = inputs,
        outputs = [tree, tarball, manifest, needs, provides, rdeps, meta],
        mnemonic = "NixPkgStage",
        progress_message = "Staging unified Nix package %s" % info.pname,
        arguments = [args],
    )

    builder = ctx.actions.declare_file(d + "/builder.sh")
    ctx.actions.expand_template(template = ctx.file._builder, output = builder, substitutions = {})
    nix = ctx.actions.declare_file(d + "/default.nix")
    ctx.actions.expand_template(
        template = ctx.file._template,
        output = nix,
        substitutions = {
            "@PNAME@": info.pname,
            "@VERSION@": info.version,
            "@ORIGIN@": info.origin,
            "@OWNER@": info.owner,
            "@STRATUM@": info.stratum,
            "@SYSTEM@": ctx.attr.system if hasattr(ctx.attr, "system") else "",
        },
    )

    return NixPkgInfo(
        pname = info.pname,
        pkg_dir = d,
        meta = meta,
        needs = needs,
        provides = provides,
        rdeps = rdeps,
        manifest = manifest,
        tarball = tarball,
        nix_file = nix,
        version = info.version,
        tree = tree,
        rdeps_names = info.rdeps,
        license_perms = getattr(info, "license_perms", None) or [],
    ), builder

def _nix_pkg_impl(ctx):
    n, builder = _stage(ctx, ctx.attr.pkg[PkgOutputInfo], ctx.label.name)
    return [
        DefaultInfo(files = depset([n.tree, n.tarball, n.manifest, n.needs, n.provides, n.rdeps, n.meta, builder, n.nix_file])),
        OutputGroupInfo(
            manifest = depset([n.manifest]),
            meta = depset([n.meta]),
            nix = depset([n.nix_file]),
            tarball = depset([n.tarball]),
        ),
        n,
    ]

nix_pkg = rule(
    implementation = _nix_pkg_impl,
    attrs = {
        "pkg": attr.label(mandatory = True, providers = [PkgOutputInfo]),
        "system": attr.string(default = "x86_64-freebsd", doc = "Target Nix system: x86_64-freebsd, aarch64-freebsd, x86_64-linux or aarch64-linux."),
        "_nixtool": attr.label(default = "//build/tools:nixtool", executable = True, cfg = "exec"),
        "_builder": attr.label(default = "//build/nix:builder.sh", allow_single_file = True),
        "_template": attr.label(default = "//build/nix:pkg.nix.tpl", allow_single_file = True),
    },
    provides = [NixPkgInfo],
)

def _nix_system_index_impl(ctx):
    out_nix = ctx.actions.declare_file(ctx.label.name + ".nix")
    out_unres = ctx.actions.declare_file(ctx.label.name + ".unresolved")
    out_report = ctx.actions.declare_file(ctx.label.name + ".report.json")
    out_names = ctx.actions.declare_file(ctx.label.name + ".names.tsv")
    list_file = ctx.actions.declare_file(ctx.label.name + ".list")

    rows = []
    inputs = [list_file]
    for p in ctx.attr.pkgs:
        info = p[NixPkgInfo]
        rel_dir = (p.label.package + "/" + info.pkg_dir) if p.label.package else info.pkg_dir
        rows.append("%s\t%s" % (rel_dir, info.meta.path))
        inputs.append(info.meta)
    ctx.actions.write(list_file, "\n".join(sorted(rows)) + "\n")

    args = ctx.actions.args()
    args.add("index")
    args.add("--list", list_file.path)
    args.add("--out-nix", out_nix.path)
    args.add("--out-unresolved", out_unres.path)
    args.add("--out-report", out_report.path)
    args.add("--out-names", out_names.path)
    for so in ctx.attr.ignore_sonames:
        args.add("--ignore-soname", so)
    if ctx.attr.allow_unresolved:
        args.add("--allow-unresolved")

    ctx.actions.run(
        executable = ctx.executable._nixtool,
        inputs = inputs,
        outputs = [out_nix, out_unres, out_report, out_names],
        mnemonic = "NixSystemIndex",
        progress_message = "Resolving unified Daemonarchy package index %s" % ctx.label.name,
        arguments = [args],
    )
    return [
        DefaultInfo(files = depset([out_nix, out_unres, out_report, out_names, list_file])),
        OutputGroupInfo(
            nix = depset([out_nix]),
            unresolved = depset([out_unres]),
            report = depset([out_report]),
            names = depset([out_names]),
        ),
    ]

nix_system_index = rule(
    implementation = _nix_system_index_impl,
    attrs = {
        "pkgs": attr.label_list(mandatory = True, providers = [NixPkgInfo]),
        "ignore_sonames": attr.string_list(
            doc = "Transitional bootstrap SONAMEs allowed outside the index until //pkgs/libc/libc is imported.",
        ),
        "allow_unresolved": attr.bool(
            default = False,
            doc = "Fail closed by default; set True only for diagnostic partial-closure inspections.",
        ),
        "_nixtool": attr.label(default = "//build/tools:nixtool", executable = True, cfg = "exec"),
    },
)

NixClosureInfo = provider(
    doc = "The packages of a target and of everything its `deps` name, for a distribution set.",
    fields = {"rows": "depset of struct(ref, pname, version, tree, manifest, needs, provides, rdeps, license_perms)."},
)

def _row(ref, n):
    return struct(
        ref = ref,
        pname = n.pname,
        version = n.version,
        tree = n.tree,
        manifest = n.manifest,
        needs = n.needs,
        provides = n.provides,
        rdeps = tuple(n.rdeps_names),
        license_perms = tuple(n.license_perms),
    )

def _nix_closure_impl(target, ctx):
    deps = getattr(ctx.rule.attr, "deps", None) or []
    below = [d[NixClosureInfo].rows for d in deps if NixClosureInfo in d]
    ref = "bazel://%s:%s" % (target.label.package, target.label.name)
    direct = []
    if NixPkgInfo in target:  # a nix_pkg target: its outputs are the package, under its own label
        direct = [_row(ref, target[NixPkgInfo])]
    elif PkgOutputInfo in target:
        n, _ = _stage(ctx, target[PkgOutputInfo], target.label.name + ".setpkg")
        direct = [_row(ref, n)]
    return [NixClosureInfo(rows = depset(direct, transitive = below))]

# Packages a set root and, through `deps` (not `tools`), every package it was built and linked against. Build-only libraries come along;
# what a recipe needs only at run time is not in `deps` and must be named as a root of its own (checked against `rdeps` by dist_set).
nix_closure_aspect = aspect(
    implementation = _nix_closure_impl,
    attr_aspects = ["deps"],
    attrs = {
        "_nixtool": attr.label(default = "//build/tools:nixtool", executable = True, cfg = "exec"),
        "_builder": attr.label(default = "//build/nix:builder.sh", allow_single_file = True),
        "_template": attr.label(default = "//build/nix:pkg.nix.tpl", allow_single_file = True),
    },
)
