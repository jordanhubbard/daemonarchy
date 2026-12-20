"""Compile-time SBOM provenance rules for multi-language dependencies (MONO-001).

Allows Rust crates, Go modules, Python wheels, Swift packages and static C libraries to declare
and transitively propagate structured SBOM records into PkgOutputInfo and packages.report.json,
even when statically linked into an executable where ELF DT_NEEDED sees nothing.
"""

load(":providers.bzl", "SbomInfo")

def _sbom_dep_impl(ctx):
    entry = "%s:%s@%s" % (ctx.attr.ecosystem, ctx.attr.dep_name, ctx.attr.version)
    if ctx.attr.license:
        entry += ":" + ctx.attr.license
        if ctx.attr.sha256:
            entry += ":" + ctx.attr.sha256
    elif ctx.attr.sha256:
        entry += "::" + ctx.attr.sha256

    entries = depset(
        direct = [entry],
        transitive = [d[SbomInfo].entries for d in ctx.attr.deps],
    )
    return [SbomInfo(entries = entries)]

sbom_dep = rule(
    implementation = _sbom_dep_impl,
    attrs = {
        "ecosystem": attr.string(
            mandatory = True,
            values = ["in-tree", "cc", "cargo", "gomod", "pypi", "npm", "swift"],
        ),
        "dep_name": attr.string(mandatory = True),
        "version": attr.string(mandatory = True),
        "license": attr.string(default = ""),
        "sha256": attr.string(default = ""),
        "deps": attr.label_list(providers = [SbomInfo]),
    },
    provides = [SbomInfo],
)
