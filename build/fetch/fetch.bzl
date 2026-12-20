"""Content-addressed upstream archive fetcher for Daemonarchy 1.7 (MONO-001).

Replaces both src/contrib/ vendoring and ports distfile fetching with one digest-verified repository rule.
Every external archive requires an explicit SHA-256 checksum; mirror URLs are tried before upstream URLs.
"""

def _upstream_archive_impl(rctx):
    if not rctx.attr.sha256:
        fail("upstream_archive %s requires an explicit sha256 digest" % rctx.name)
    urls = list(rctx.attr.mirror_urls) + list(rctx.attr.urls)
    if not urls:
        fail("upstream_archive %s requires at least one url" % rctx.name)
    rctx.download_and_extract(
        url = urls,
        sha256 = rctx.attr.sha256,
        stripPrefix = rctx.attr.strip_prefix,
    )
    rctx.file(
        "BUILD.bazel",
        'exports_files(glob(["**"]))\nfilegroup(name = "all_srcs", srcs = glob(["**"]), visibility = ["//visibility:public"])\n',
    )

upstream_archive = repository_rule(
    implementation = _upstream_archive_impl,
    attrs = {
        "urls": attr.string_list(mandatory = True),
        "mirror_urls": attr.string_list(),
        "sha256": attr.string(mandatory = True),
        "strip_prefix": attr.string(default = ""),
    },
)
