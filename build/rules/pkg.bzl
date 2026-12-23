"""Unified package staging rules for in-tree and upstream modules (MONO-001).

Both daemonarchy_pkg (for native Bazel targets) and upstream_build (for fetched upstream build systems
such as CMake, Meson, Autotools, Cargo, Go, or PEP 517) emit the same PkgOutputInfo provider.
"""

load(":providers.bzl", "KernelKbiInfo", "PkgOutputInfo", "STRATA", "SbomInfo")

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

def _upstream_build_impl(ctx):
    """Build and stage an upstream package into a DESTDIR tree, emitting PkgOutputInfo."""
    stage = ctx.actions.declare_directory(ctx.label.name + ".stage")
    inputs = list(ctx.files.srcs)
    dep_roots = []
    for d in ctx.attr.deps:
        info = d[PkgOutputInfo]
        if info.root:
            dep_roots.append(info.root)
            inputs.append(info.root)
        elif info.stage_spec:
            inputs.append(info.stage_spec)
            inputs.extend(info.file_inputs.to_list())
    tool_roots = []
    for t in ctx.attr.tools:
        info = t[PkgOutputInfo]
        if info.root:
            tool_roots.append(info.root)
            inputs.append(info.root)

    env = dict(ctx.attr.env)
    env["STAGE_OUT"] = stage.path
    env["PREFIX"] = ctx.attr.prefix
    env["DEP_ROOTS"] = ":".join([r.path for r in dep_roots])
    env["TOOL_ROOTS"] = ":".join([r.path for r in tool_roots])
    srcs_joined = " ".join([f.path for f in ctx.files.srcs])
    env["SRCS"] = srcs_joined if len(srcs_joined) < 100000 else ""  # a reference component (boost) has too many files for one environment variable

    ctx.actions.run_shell(
        inputs = inputs,
        outputs = [stage],
        mnemonic = "UpstreamBuild",
        progress_message = "Building upstream package %s (%s)" % (ctx.attr.pname, ctx.attr.build_system),
        command = "set -eu\nmkdir -p \"$STAGE_OUT\"\n" + ctx.attr.cmd,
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

upstream_build = rule(
    implementation = _upstream_build_impl,
    attrs = {
        "pname": attr.string(mandatory = True),
        "version": attr.string(mandatory = True),
        "origin": attr.string(default = ""),
        "owner": attr.string(mandatory = True),
        "stratum": attr.string(default = "app", values = STRATA),
        "build_system": attr.string(default = "custom"),
        "prefix": attr.string(default = "usr"),
        "srcs": attr.label_list(allow_files = True, mandatory = True),
        "deps": attr.label_list(providers = [PkgOutputInfo]),
        "tools": attr.label_list(providers = [PkgOutputInfo]),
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
    },
    provides = [PkgOutputInfo],
)
