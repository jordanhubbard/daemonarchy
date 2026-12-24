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
    members = ["tree"]
    if meta.get("cargo_vendor"):
        # "cargo_vendor": every crate of tree/Cargo.lock fetched by the lock file's own checksum into vendor/<name>-<version>/ (with the
        # .cargo-checksum.json cargo's vendored-source replacement expects), so the build needs no network.  Registry crates only.
        lock = rctx.read("tree/" + meta.get("cargo_lock", "Cargo.lock"))
        for blk in lock.split("[[package]]")[1:]:
            f = {}
            for line in blk.split("\n"):
                if line.startswith("[") and not line.startswith("[["):
                    break
                if " = " in line:
                    k, v = line.split(" = ", 1)
                    f[k.strip()] = v.strip().strip('"')
            if "source" not in f:
                continue  # the workspace's own crates
            if not f["source"].startswith("registry+"):
                fail("source_ref %s: Cargo.lock crate %s is not a registry crate (%s)" % (rctx.name, f["name"], f["source"]))
            if "checksum" not in f:
                fail("source_ref %s: Cargo.lock crate %s has no checksum" % (rctx.name, f["name"]))
            nv = "%s-%s" % (f["name"], f["version"])
            rctx.download_and_extract(
                url = "https://static.crates.io/crates/%s/%s.crate" % (f["name"], nv),
                sha256 = f["checksum"],
                output = "vendor",
                type = "tar.gz",
            )
            rctx.file("vendor/%s/.cargo-checksum.json" % nv, '{"files":{},"package":"%s"}' % f["checksum"])
        members.append("vendor")
    if meta.get("zig_deps"):
        # "zig_deps": [{url, sha256, dir}]: zig packages fetched by sha256 and unpacked (first path component stripped) into zigdeps/<dir>, the
        # layout a `zig build --system zigdeps` expects (the port's ZIG_TUPLE).
        tar = rctx.which("tar")
        for z in meta["zig_deps"]:
            rctx.download(url = z["url"], sha256 = z["sha256"], output = "zigdl/" + z["dir"] + ".tar")
            rctx.execute(["mkdir", "-p", "zigdeps/" + z["dir"]])
            res = rctx.execute([tar, "-xf", "zigdl/" + z["dir"] + ".tar", "-C", "zigdeps/" + z["dir"], "--strip-components=1"], timeout = 600)
            if res.return_code != 0:
                fail("source_ref %s: zig dep %s failed:\n%s%s" % (rctx.name, z["dir"], res.stdout, res.stderr))
        rctx.delete("zigdl")
        members.append("zigdeps")
    if meta.get("go_modcache"):
        # "go_modcache": every module of tree/go.sum fetched into modcache/ (a file:// GOPROXY layout) and verified against go.sum's own h1 hashes
        # (build/fetch/go_modcache.py); the build runs with GOPROXY=file://.../modcache GOFLAGS=-mod=mod GONOSUMDB=* and no network.
        res = rctx.execute([py, "-I", str(rctx.path(rctx.attr._gomod)), "tree/go.sum", "modcache"], timeout = 3600)
        if res.return_code != 0:
            fail("source_ref %s: go_modcache failed:\n%s%s" % (rctx.name, res.stdout, res.stderr))
        members.append("modcache")
    if meta.get("extra_archives"):
        # "extra_archives": [{url, sha256, dir}]: release assets pinned by sha256 and unpacked into assets/<dir> (for example a frontend npm cache
        # that cannot be derived from the tree).
        for z in meta["extra_archives"]:
            rctx.download_and_extract(url = z["url"], sha256 = z["sha256"], output = "assets/" + z["dir"])
        members.append("assets")
    if meta.get("bazel_archive"):
        tar = rctx.which("tar")
        res = rctx.execute([tar, "-czf", "archive.tar.gz"] + ["--exclude=tree/" + e for e in excl] + members, timeout = 3600)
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
        "_gomod": attr.label(default = "//build/fetch:go_modcache.py", allow_single_file = True),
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
