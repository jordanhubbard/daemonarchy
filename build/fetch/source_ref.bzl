"""Reference components (monorepo-supersource-architecture.md 1b): fetch + patch driven only by SOURCE.json.

A component directory pkgs/<domain>/<name>/ holds SOURCE.json, patches/ and BUILD rules but no upstream source. The module
extension `source_refs` reads build/fetch/source_refs.json (a list of such package paths), runs build/fetch/source_ref.py for each
(kind git, tarball or command; patches applied; result_digest verified) and makes the tree available as
`@source_refs//:<pkg_path_with_underscores>` (a filegroup of the tree). A missing commit, sha256 or result_digest is a hard error
in source_ref.py, so a malformed SOURCE.json never builds.
"""

def _ref_impl(rctx):
    src_json = rctx.path(rctx.attr.source)
    py = None
    for name in ["python3", "python3.12", "python3.13", "python3.11", "python"]:
        py = rctx.which(name)
        if py:
            break
    if not py:
        fail("source_ref %s needs python3 on PATH" % rctx.name)
    script = rctx.path(rctx.attr._script)
    res = rctx.execute([py, "-I", str(script), "fetch", str(src_json), "tree", str(src_json.dirname)], timeout = 7200)
    if res.return_code != 0:
        fail("source_ref %s failed:\n%s%s" % (rctx.name, res.stdout, res.stderr))
    # "bazel_exclude" in SOURCE.json: tree paths left out of the filegroup (files Bazel cannot read, e.g. non-UTF-8 names, or test trees no build uses).
    excl = json.decode(rctx.read(src_json)).get("bazel_exclude", [])
    # "bazel_archive": also a single tarball of the tree (":archive"), for a build whose environment cannot list every file of the tree (a toolchain
    # with tens of thousands of files); the action unpacks it.
    meta = json.decode(rctx.read(src_json))
    extra = ""
    if meta.get("bazel_archive"):
        tar = rctx.which("tar")
        res = rctx.execute([tar, "-czf", "archive.tar.gz"] + ["--exclude=tree/" + e for e in excl] + ["tree"], timeout = 3600)
        if res.return_code != 0:
            fail("source_ref %s: tar failed:\n%s%s" % (rctx.name, res.stdout, res.stderr))
        extra = 'filegroup(name = "archive", srcs = ["archive.tar.gz"])\n'
    rctx.file("BUILD.bazel", 'package(default_visibility = ["//visibility:public"])\nfilegroup(name = "srcs", srcs = glob(["tree/**"], exclude = %s, exclude_directories = 1))\n%s' % (json.encode(["tree/" + e for e in excl] + ["tree/" + e + "/**" for e in excl]), extra))

source_ref = repository_rule(
    implementation = _ref_impl,
    attrs = {
        "source": attr.label(allow_single_file = True, mandatory = True),
        "patches": attr.label_list(allow_files = True),
        "_script": attr.label(default = "//build/fetch:source_ref.py", allow_single_file = True),
        "_digest": attr.label(default = "//build/fetch:tree_digest.py", allow_single_file = True),
    },
)

def _hub_impl(rctx):
    lines = ['package(default_visibility = ["//visibility:public"])', ""]
    for key, repo in rctx.attr.repos.items():
        lines.append('alias(name = "%s", actual = "@%s//:srcs")' % (key, repo))
        lines.append('alias(name = "%s_archive", actual = "@%s//:archive")' % (key, repo))
    rctx.file("BUILD.bazel", "\n".join(lines) + "\n")

_hub = repository_rule(implementation = _hub_impl, attrs = {"repos": attr.string_dict()})

def _refs_impl(mctx):
    pkgs = json.decode(mctx.read(Label("//build/fetch:source_refs.json")))
    repos = {}
    for pkg in pkgs:
        key = pkg.replace("/", "_").replace("-", "_").replace(".", "_")
        meta = json.decode(mctx.read(Label("//%s:SOURCE.json" % pkg)))
        source_ref(
            name = "ref_" + key,
            source = Label("//%s:SOURCE.json" % pkg),
            patches = [Label("//%s:%s" % (pkg, p)) for p in meta.get("patches", [])],
        )
        repos[key] = "ref_" + key
    _hub(name = "source_refs", repos = repos)
    return mctx.extension_metadata(reproducible = True)

source_refs = module_extension(implementation = _refs_impl)
