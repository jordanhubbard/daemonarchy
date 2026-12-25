"""A stand-in for nix_install (build/nix/world/install.bzl) that works on any host: one file laid out under usr/bin.

nix_install stages with BSD tar and readelf, so the dist_set rule cannot be exercised with it on a Linux development host. This provides the
same NixPkgInfo from fixed files, which is all dist_set reads."""

load("//build/nix/world:install.bzl", "NixPkgInfo")

def _impl(ctx):
    d = ctx.label.name
    tree = ctx.actions.declare_directory(d + "/files")
    manifest = ctx.actions.declare_file(d + "/install.list")
    needs = ctx.actions.declare_file(d + "/needs.txt")
    provides = ctx.actions.declare_file(d + "/provides.txt")
    ctx.actions.write(manifest, "f 0555 0555 usr/bin/%s\n" % ctx.attr.pname)
    ctx.actions.write(needs, "")
    ctx.actions.write(provides, "")
    ctx.actions.run_shell(
        inputs = [ctx.file.src],
        outputs = [tree],
        command = 'mkdir -p "$1/usr/bin" && cp "$2" "$1/usr/bin/$3" && chmod 555 "$1/usr/bin/$3"',
        arguments = [tree.path, ctx.file.src.path, ctx.attr.pname],
    )
    return [
        DefaultInfo(files = depset([tree, manifest, needs, provides])),
        NixPkgInfo(pname = ctx.attr.pname, needs = needs, provides = provides, version = ctx.attr.version, tree = tree, manifest = manifest, license_perms = []),
    ]

fake_install = rule(
    implementation = _impl,
    attrs = {
        "pname": attr.string(mandatory = True),
        "version": attr.string(default = "1.0"),
        "src": attr.label(allow_single_file = True, mandatory = True),
    },
)
