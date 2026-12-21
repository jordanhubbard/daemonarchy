"""Module extension: one repository per converted port, plus a hub that aliases them.

The converted ports are listed in //bazel:ports_index.json, written by Tools/bazel/mk2bazel.py from each
port's Makefile and distinfo. BUILD files refer to a port's sources through the hub, `@ports_hub//:<cat>_<port>_src`,
so MODULE.bazel does not grow by a line per port.
"""

load(":fetch.bzl", "port_fetch")

def _hub_impl(ctx):
    lines = ['package(default_visibility = ["//visibility:public"])', ""]
    for key, repo in ctx.attr.repos.items():
        lines.append('alias(name = "%s_src", actual = "@%s//:src")' % (key, repo))
        lines.append('alias(name = "%s_patches", actual = "@%s//:patches")' % (key, repo))
        lines.append('alias(name = "%s_crates", actual = "@%s//:crates")' % (key, repo))
        lines.append('alias(name = "%s_gomod", actual = "@%s//:gomod")' % (key, repo))
    for alias, actual in ctx.attr.aliases.items():
        lines.append('alias(name = "%s", actual = "%s")' % (alias, actual))
    ctx.file("BUILD.bazel", "\n".join(lines) + "\n")

_hub = repository_rule(
    implementation = _hub_impl,
    attrs = {
        "repos": attr.string_dict(),
        "aliases": attr.string_dict(),
    },
)

def _ports_impl(mctx):
    index = json.decode(mctx.read(Label("//build/ports:ports_index.json")))
    repos = {}
    aliases = {}
    for origin, e in index.items():
        key = origin.replace("/", "_").replace("-", "_").replace(".", "_").replace("+", "_")
        repo = "port_" + key
        port_fetch(
            name = repo,
            distinfo = Label(e.get("distinfo", "//%s:distinfo" % e["pkg"])),
            dists = [json.encode(d) for d in e["dists"]],
            native = e.get("native", False),
            build_file = Label(e["build_file"]) if e.get("build_file") else None,
            golock = Label(e["golock"]) if e.get("golock") else None,
        )
        repos[key] = repo
        for t in e.get("aliases", []):
            aliases["%s_%s" % (key, t)] = "@%s//:%s" % (repo, t)
    _hub(name = "ports_hub", repos = repos, aliases = aliases)
    return mctx.extension_metadata(reproducible = True)

ports = module_extension(implementation = _ports_impl)
