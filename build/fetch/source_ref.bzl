"""Reference components (monorepo-supersource-architecture.md 1b): fetch + patch driven only by SOURCE.json.

A component directory pkgs/<domain>/<name>/ holds SOURCE.json, patches/ and BUILD rules but no upstream source. The module
extension `source_refs` reads build/fetch/source_refs.json (a list of such package paths), fetches each (kind tarball, file or files by
sha256; git by commit; patches applied; result_digest verified) and makes the tree available as `@source_refs//:<pkg_path_with_underscores>`
(a filegroup of the tree). A missing commit, sha256 or result_digest is a hard error, so a malformed SOURCE.json never builds.

No Python. Downloads and archive extraction are Bazel's own (`rctx.download`, `rctx.extract`, which verify the sha256 and try mirrors in
order); everything that is not a download is `srcref` (build/fetch/srcref.cc, C++17): SOURCE.json validation, lzip decoding, the patch
stage and the tree digest, the Go module-cache hash check. Bootstrap: a repository rule cannot use a cc_binary, so `srcref_tool` below
compiles the few srcref sources once with the host C++ compiler (`c++`, which the FreeBSD base has; CXX overrides) into @srcref_tool//:srcref.
The only host tools a fetch uses are that compiler, patch(1) and, for git kinds, git; gzip(1) for bazel_archive and tar(1) for zig_deps.
"""

def _run(rctx, argv, what, timeout = 7200, env = {}):
    res = rctx.execute([str(a) for a in argv], timeout = timeout, environment = env)
    if res.return_code != 0:
        fail("source_ref %s: %s failed:\n%s%s" % (rctx.name, what, res.stdout, res.stderr))
    return res.stdout.strip()

def _acquire(rctx, tool, meta):
    """The download stage of every kind: the tree before patches in tree/ (srcref finish patches and verifies it)."""
    kind = meta["kind"]
    if kind == "tarball":
        # Python's tarfile sniffed the compression; so does `srcref magic` (an URL may end in .crate or have no suffix). lzip is not a
        # type Bazel extracts, so srcref decodes it to a plain tar first.
        rctx.download(url = meta["url"], output = "dl/archive", sha256 = meta["sha256"])
        archive = "dl/archive"
        typ = _run(rctx, [tool, "magic", archive], "magic")
        if typ == "tar.lz":
            _run(rctx, [tool, "unlz", archive, "dl/archive.tar"], "lzip decode")
            archive = "dl/archive.tar"
            typ = "tar"
        if meta.get("tar_extract"):
            # tar(1) keeps file names as bytes; Bazel's extractor (Java) cannot create a name that is not valid UTF-8 (the Go tree's
            # test/fixedbugs/issue27836.dir), the pax headers carry the name in UTF-8, which bsdtar writes only in a UTF-8 locale.
            prefix = meta.get("strip_prefix", "")
            strip = len([p for p in prefix.split("/") if p]) if prefix else 0
            rctx.execute(["mkdir", "-p", "tree"])
            _run(rctx, [rctx.which("tar"), "-xf", archive, "-C", "tree", "--strip-components=%d" % strip], "tar extract", 3600, {"LC_ALL": "C.UTF-8"})
        else:
            rctx.extract(archive, output = "tree", stripPrefix = meta.get("strip_prefix", ""), type = typ)
        rctx.delete("dl")
    elif kind == "file":
        # a single file pinned by sha256 and kept as it is (a vendor's self-extracting archive), as tree/<name>
        rctx.download(url = meta["url"], output = "tree/" + meta["name"], sha256 = meta["sha256"])
    elif kind == "files":
        # many files, each pinned by sha256 with mirrors tried in order (the Rocky Linux RPM set), kept as they are under tree/<name>; an
        # entry with an "arch" of the other architecture is not part of this tree
        arch = _run(rctx, [tool, "arch"], "arch")
        pending = []
        for f in meta["files"]:
            if f.get("arch") and f["arch"] != arch:
                continue
            pending.append(rctx.download(url = f["urls"], output = "tree/" + f["name"], sha256 = f["sha256"], block = False))
        for p in pending:
            p.wait()
    elif kind == "git":
        _run(rctx, ["git", "init", "-q", "tree"], "git init")
        _run(rctx, ["git", "-C", "tree", "fetch", "-q", "--depth", "1", meta["url"], meta["commit"]], "git fetch")
        _run(rctx, ["git", "-C", "tree", "checkout", "-q", "FETCH_HEAD"], "git checkout")
        head = _run(rctx, ["git", "-C", "tree", "rev-parse", "HEAD"], "git rev-parse")
        if head != meta["commit"]:
            fail("source_ref %s: git HEAD %s != %s" % (rctx.name, head, meta["commit"]))
        rctx.delete("tree/.git")
    else:
        fail("source_ref %s: kind %s cannot be fetched (the former `command` kind had no commands directory in the tree)" % (rctx.name, kind))

def _go_escape(s):
    return "".join(["!" + c.lower() if c.isupper() else c for c in s.elems()])

def _go_modcache(rctx, tool):
    """Every module of tree/go.sum from the Go proxy into modcache/ (a file:// GOPROXY layout); `srcref gomod` then checks each go.mod and
    zip against go.sum's own h1 hashes."""
    mods = {}
    for line in rctx.read("tree/go.sum").split("\n"):
        f = [x for x in line.replace("\t", " ").replace("\r", " ").split(" ") if x]
        if len(f) != 3:
            continue
        key = (f[0], f[1][:-7] if f[1].endswith("/go.mod") else f[1])
        mods.setdefault(key, {})["mod" if f[1].endswith("/go.mod") else "zip"] = f[2]
    pending = []
    for key, h in mods.items():
        mod, ver = key
        if "mod" not in h:
            fail("source_ref %s: go.sum has no go.mod hash for %s %s" % (rctx.name, mod, ver))
        base = "https://proxy.golang.org/%s/@v/%s" % (_go_escape(mod), _go_escape(ver))
        out = "modcache/%s/@v/%s" % (_go_escape(mod), ver)
        pending.append(rctx.download(url = base + ".mod", output = out + ".mod", block = False))
        rctx.file(out + ".info", '{"Version": "%s", "Time": "2000-01-01T00:00:00Z"}' % ver)
        if "zip" in h:
            pending.append(rctx.download(url = base + ".zip", output = out + ".zip", block = False))
    for p in pending:
        p.wait()
    _run(rctx, [tool, "gomod", "tree/go.sum", "modcache"], "go_modcache", 3600)

def _step(rctx, step):
    # The step view (build/rules/steps.sh, farmctl): fetching is a step of the package too. The repository lives in <output base>/external/<repo>,
    # and the record is appended beside the recipes'. Best effort: a fetch never fails because of it.
    ob = rctx.path(".").dirname.dirname
    pkg = rctx.attr.source.package
    label = "//%s:%s" % (pkg, pkg.split("/")[-1])
    rctx.report_progress("%s: %s" % (label, step))
    rctx.execute(["sh", "-c", 'printf "%s\\t%s\\t%s\\n" "$(date +%s)" "$1" "$2" >>"$3" 2>/dev/null || true', "step", label, step, str(ob) + "/steps.events"])

def _ref_impl(rctx):
    src_json = rctx.path(rctx.attr.source)
    tool = rctx.path(rctx.attr.tool)
    meta = json.decode(rctx.read(src_json))
    res = rctx.execute([str(tool), "check", str(src_json)])
    if res.return_code != 0:
        fail("source_ref %s: SOURCE.json is not valid:\n%s%s" % (rctx.name, res.stdout, res.stderr))
    _step(rctx, "fetch")
    _acquire(rctx, tool, meta)
    _step(rctx, "patch")
    _run(rctx, [tool, "finish", src_json, "tree", src_json.dirname], "patch and verify")
    # "bazel_exclude" in SOURCE.json: tree paths left out of the filegroup (files Bazel cannot read, e.g. non-UTF-8 names, or test trees no build uses).
    excl = meta.get("bazel_exclude", [])
    # "bazel_archive": also a single tarball of the tree (":archive"), for a build whose environment cannot list every file of the tree (a toolchain
    # with tens of thousands of files); the action unpacks it.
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
        # "go_modcache": every module of tree/go.sum fetched into modcache/ and verified against go.sum's own h1 hashes (srcref gomod); the
        # build runs with GOPROXY=file://.../modcache GOFLAGS=-mod=mod GONOSUMDB=* and no network.
        _go_modcache(rctx, tool)
        members.append("modcache")
    if meta.get("npm_lock"):
        # "npm_lock": path in the tree of a package-lock.json.  Every non-optional package of it is fetched from its "resolved" URL by the lock
        # file's own "integrity" (sha512) and unpacked where npm ci would put it, npm/node_modules/...; the build needs no registry and no npm.
        # Optional packages are the platform-specific prebuilt binaries (os/cpu), which are never fetched: the native code is built from source
        # (build/rules/node_native.bzl) and supplied by the component that needs it.
        lockfile = json.decode(rctx.read("tree/" + meta["npm_lock"]))
        todo = []
        for key, pkg in lockfile["packages"].items():
            if key == "" or pkg.get("link") or pkg.get("optional"):
                continue
            if not pkg.get("resolved") or not pkg.get("integrity"):
                fail("source_ref %s: package-lock entry %s has no resolved URL or integrity" % (rctx.name, key))
            todo.append((key, pkg))
        pending = []
        for i, kp in enumerate(todo):
            pending.append(rctx.download(url = kp[1]["resolved"], output = "npmdl/%d.tgz" % i, integrity = kp[1]["integrity"], block = False))
        for p in pending:
            p.wait()
        for i, kp in enumerate(todo):
            # the top directory of an npm tarball is usually "package" but not always (chai's is "chai"): strip whichever it is
            rctx.execute(["mkdir", "-p", "npm/" + kp[0]])
            _run(rctx, [rctx.which("tar"), "-xzf", "npmdl/%d.tgz" % i, "-C", "npm/" + kp[0], "--strip-components=1"], "npm extract " + kp[0], 600, {"LC_ALL": "C.UTF-8"})
        rctx.delete("npmdl")
        members.append("npm")
    if meta.get("extra_archives"):
        # "extra_archives": [{url, sha256, dir}]: release assets pinned by sha256 and unpacked into assets/<dir> (for example a frontend npm cache
        # that cannot be derived from the tree).
        for z in meta["extra_archives"]:
            rctx.download_and_extract(url = z["url"], sha256 = z["sha256"], output = "assets/" + z["dir"])
        members.append("assets")
    if meta.get("bazel_archive"):
        # The same bytes from every fetch (srcref archive: sorted, owner 0, mtime 0; gzip -n: no name or time), so that the actions that take
        # the archive keep their cache keys.
        _run(rctx, [tool, "archive", "archive.tar", "."] + ["tree/" + e for e in excl] + ["--"] + members, "archive", 3600)
        _run(rctx, [rctx.which("gzip"), "-n", "-f", "archive.tar"], "gzip", 3600)
        extra = 'filegroup(name = "archive", srcs = ["archive.tar.gz"])\n'
    _step(rctx, "fetched")
    rctx.file("BUILD.bazel", 'package(default_visibility = ["//visibility:public"])\nfilegroup(name = "srcs", srcs = glob(["tree/**"], exclude = %s, exclude_directories = 1))\n%s' % (json.encode(["tree/" + e for e in excl] + ["tree/" + e + "/**" for e in excl]), extra))

source_ref = repository_rule(
    implementation = _ref_impl,
    attrs = {
        "source": attr.label(allow_single_file = True, mandatory = True),
        "patches": attr.label_list(allow_files = True),
        "tool": attr.label(allow_single_file = True, mandatory = True),
    },
)

def _tool_impl(rctx):
    # srcref is a few C++17 files with no dependency beyond the C++ standard library and POSIX. A repository rule cannot build a cc_binary
    # (no toolchain is resolved at fetch time), so the host compiler builds it once here: `c++` is in the FreeBSD base, CXX overrides it.
    cands = []
    if rctx.getenv("CXX"):
        cands.append(rctx.getenv("CXX"))
    cands += ["c++", "clang++", "g++"]
    cxx = None
    for c in cands:
        cxx = rctx.path(c) if c.startswith("/") else rctx.which(c)
        if cxx:
            break
    if not cxx:
        fail("srcref_tool: no C++ compiler found (set CXX, or install c++/clang++/g++): %s" % cands)
    srcs = []
    for l in rctx.attr.srcs:
        p = rctx.path(l)
        rctx.watch(p)
        if str(p).endswith(".cc"):
            srcs.append(str(p))
    res = rctx.execute([str(cxx), "-std=c++17", "-O2", "-o", "srcref", "-I", str(rctx.path(rctx.attr.srcs[0]).dirname)] + srcs, timeout = 900)
    if res.return_code != 0:
        fail("srcref_tool: %s failed:\n%s%s" % (cxx, res.stdout, res.stderr))
    rctx.file("BUILD.bazel", 'exports_files(["srcref"], visibility = ["//visibility:public"])\n')

_srcref_tool = repository_rule(
    implementation = _tool_impl,
    attrs = {
        "srcs": attr.label_list(allow_files = True, mandatory = True),
    },
    environ = ["CXX"],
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
    _srcref_tool(name = "srcref_tool", srcs = [Label("//build/fetch:srcref.h"), Label("//build/fetch:srcref.cc"), Label("//build/fetch:srcref_main.cc")])
    for pkg in pkgs:
        key = pkg.replace("/", "_").replace("-", "_").replace(".", "_")
        meta = json.decode(mctx.read(Label("//%s:SOURCE.json" % pkg)))
        source_ref(
            name = "ref_" + key,
            source = Label("//%s:SOURCE.json" % pkg),
            tool = "@srcref_tool//:srcref",
            patches = [Label("//%s:%s" % (pkg, p)) for p in meta.get("patches", [])],
        )
        repos[key] = "ref_" + key
    _hub(name = "source_refs", repos = repos)
    return mctx.extension_metadata(reproducible = True)

source_refs = module_extension(implementation = _refs_impl)
