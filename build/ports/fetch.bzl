"""Repository rule that fetches a port's distfiles and verifies them against the port's distinfo.

The checksums are not copied into any generated file: the rule reads the port's own `distinfo`
(the single source of truth that FreeBSD committers maintain) and passes the SHA-256 found there
for each distfile to the downloader. A distfile that is absent from distinfo, or whose digest
differs, fails the fetch.

Ordinary ports keep each distfile as the one file it is (`dist/<name>`); the build driver unpacks it inside
the action, so Bazel tracks one input instead of the tens of thousands of files in a source tree, and
BUILD files shipped inside upstream sources cannot interfere with the package structure. A `native` port
(hand-written cc rules) is unpacked at the repository root instead.
"""

def _distinfo(ctx, label):
    sums = {}
    for line in ctx.read(label).splitlines():
        if not line.startswith("SHA256 ("):
            continue
        name, _, digest = line[len("SHA256 ("):].partition(") = ")
        sums[name] = digest.strip()
    return sums

def _port_fetch_impl(ctx):
    sums = _distinfo(ctx, ctx.attr.distinfo)
    native = ctx.attr.native
    srcs, patches, crates = [], [], []
    for d in ctx.attr.dists:
        e = json.decode(d)
        name = e["name"]
        if name not in sums:
            fail("%s is not in distinfo of this port: refusing to fetch it unchecked" % name)
        kind = e.get("kind", "src")
        base = name.rsplit("/", 1)[-1]
        if kind == "src" and native:
            ctx.download_and_extract(
                url = e["urls"],
                output = ".",
                sha256 = sums[name],
                stripPrefix = e.get("strip", ""),
                type = e.get("type", ""),
            )
            continue
        out = "dist/" + base
        ctx.download(url = e["urls"], output = out, sha256 = sums[name])
        if kind == "src":
            srcs.append(out)
        elif kind == "crate":
            crates.append(out)
        else:
            patches.append(out)
    gomod = []
    if ctx.attr.golock:
        # Go module dependencies: the files of bazel/golock/<port>.json, each with the SHA-256 pinned there
        lock = json.decode(ctx.read(ctx.attr.golock))
        for e in lock["files"]:
            out = "gomod/" + e["file"]
            ctx.download(url = [lock["proxy"] + "/" + e["file"]], output = out, sha256 = e["sha256"])
            gomod.append(out)
    body = []
    if ctx.attr.build_file:
        # Hand-written targets of the port (loads must come first in a BUILD file).
        body.append(ctx.read(ctx.attr.build_file))
    else:
        body.append('package(default_visibility = ["//visibility:public"])')
    if native:
        ctx.file(".port_root", "")
        body.append('filegroup(name = "src", srcs = glob(["**"], exclude = ["BUILD.bazel", "BUILD", "**/BUILD.bazel", "**/BUILD"], allow_empty = True))')
    else:
        body.append("filegroup(name = \"src\", srcs = %s)" % json.encode(srcs))
    body.append("filegroup(name = \"patches\", srcs = %s)" % json.encode(patches))
    body.append("filegroup(name = \"crates\", srcs = %s)" % json.encode(crates))
    body.append("filegroup(name = \"gomod\", srcs = %s)" % json.encode(gomod))
    ctx.file("BUILD.bazel", "\n".join(body) + "\n")

port_fetch = repository_rule(
    implementation = _port_fetch_impl,
    attrs = {
        "distinfo": attr.label(allow_single_file = True, mandatory = True),
        "dists": attr.string_list(doc = "JSON objects: name, urls, kind (src|patch|crate), strip, type"),
        "native": attr.bool(default = False, doc = "Extract at the repository root, for a hand-written BUILD file"),
        "build_file": attr.label(allow_single_file = True),
        "golock": attr.label(allow_single_file = True, doc = "build/ports/golock/<port>.json: the dependency modules of a GO_MODULE port, from the Go module proxy, with their SHA-256"),
    },
)
