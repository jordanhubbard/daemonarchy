# SPDX-License-Identifier: BSD-2-Clause
"""Release manifests as nodes of the build graph.

profiles/<name>.manifest.json stays the only place a manifest's contents are written. The manifest_graph_repo repository rule reads
those files and resolves every root to a label; profiles/graph declares one release_manifest target per manifest and ABI whose deps are
the resolved roots and the included manifests. Building one builds its whole closure, dependencies first, like any other node; its
output is the release index of what was built.

The resolution rules are those of farmctl's (system/farmd-cpp/release_build.cpp, resolve and targets_for): keep them the same.
"""

_WORLD = "world:members"

def _arch_ok(arch, abi):
    return arch == None or abi in arch

def _own_refs(m, abi):
    refs = []
    groups = [m.get("roots", [])]
    for c in m.get("components", []):
        if c.get("default", False) and _arch_ok(c.get("arch"), abi):
            groups.append(c.get("roots", []))
    for roots in groups:
        for r in roots:
            if r.get("default", True) and _arch_ok(r.get("arch"), abi):
                refs.append(r["ref"])
    return refs

def _include_order(manifests, name, abi):
    """The manifests of name's include tree, included before including, each once."""
    order = []
    stack = [(name, False)]
    seen = {}

    # Starlark has no recursion or while; the bound is far above any include tree
    for _ in range(10000):
        if not stack:
            return order
        n, expanded = stack.pop()
        if expanded:
            if n not in order:
                order.append(n)
            continue
        if n in order:
            continue
        if seen.get(n):
            fail("manifest includes form a cycle at " + n)
        if n not in manifests:
            fail("no manifest named " + n)
        if abi not in manifests[n]["arches"]:
            fail("manifest %s does not support %s" % (n, abi))
        seen[n] = True
        stack.append((n, True))
        for inc in reversed(manifests[n].get("includes", [])):
            stack.append((inc, False))
    fail("manifest include tree too large at " + name)

def _label_of(rctx, ports, ref, cache):
    """(label, None), or (None, ref) for a ref with no single target to depend on."""
    if ref.startswith("bazel://"):
        return (ref[len("bazel:"):], None)
    if not ref.startswith("port:"):
        return (None, ref)
    if ref in cache:
        return cache[ref]
    origin = ref[len("port:"):]
    pkg = ports.get(origin, {}).get("pkg", "")
    if not pkg:
        pkg = {"lang/lua54": "pkgs/lang/lua", "lang/python3": "pkgs/lang/python312"}.get(origin, "pkgs/" + origin)
    build = None
    for f in ["BUILD.bazel", "BUILD"]:
        path = rctx.workspace_root.get_child(pkg).get_child(f)
        if path.exists:
            build = rctx.read(path)
            break
    result = (None, ref)
    if build != None:
        base = origin.split("/")[-1]
        dbase = pkg.split("/")[-1]
        for pick in [base, dbase]:
            if 'name = "%s"' % pick in build:
                labels = ["//%s:%s" % (pkg, pick)]
                if 'name = "%s_nix"' % pick in build:
                    labels.append("//%s:%s_nix" % (pkg, pick))
                result = (labels, None)
                break
    cache[ref] = result
    return result

def _manifest_graph_repo_impl(rctx):
    profiles = rctx.workspace_root.get_child("profiles")
    manifests = {}
    for f in profiles.readdir():
        if f.basename.endswith(".manifest.json"):
            m = json.decode(rctx.read(f))
            manifests[m["name"]] = m
    if not manifests:
        fail("no profiles/*.manifest.json in the tree")
    ports = json.decode(rctx.read(rctx.workspace_root.get_child("build").get_child("ports").get_child("ports_index.json")))
    cache = {}
    nodes = {}
    for name in sorted(manifests):
        m = manifests[name]
        for abi in m["arches"]:
            tree = _include_order(manifests, name, abi)
            excluded = {}
            for n in tree:
                for e in manifests[n].get("exclude", []):
                    excluded[e] = True
            if excluded:
                # an exclusion reaches into the included manifests, so they cannot be depended on as a whole
                includes = []
                refs = []
                for n in tree:
                    refs += _own_refs(manifests[n], abi)
            else:
                includes = m.get("includes", [])
                refs = _own_refs(m, abi)
            labels = {}
            unbuilt = []
            world = False
            for ref in refs:
                if ref in excluded:
                    continue
                if ref == _WORLD:
                    world = True
                    continue
                got, missing = _label_of(rctx, ports, ref, cache)
                if missing != None:
                    if missing not in unbuilt:
                        unbuilt.append(missing)
                    continue
                for label in (got if type(got) == "list" else [got]):
                    labels[label] = True
            nodes["%s-%s" % (name, abi)] = {
                "manifest": name,
                "abi": abi,
                "version": m["version"],
                "title": m["title"],
                "includes": ["%s-%s" % (i, abi) for i in includes],
                "labels": sorted(labels),
                "world_members": world,
                "unbuilt": unbuilt,
            }
    rctx.file("BUILD.bazel", "")
    rctx.file("manifests.bzl", "MANIFESTS = " + repr(nodes) + "\n")

manifest_graph_repo = repository_rule(
    implementation = _manifest_graph_repo_impl,
    local = True,
    doc = "Reads profiles/*.manifest.json and writes manifests.bzl: the resolved roots of every manifest per ABI.",
)

def _label_text(label):
    return str(label).lstrip("@")

def _release_manifest_impl(ctx):
    members = []
    closure = []
    for dep in ctx.attr.deps:
        files = dep[DefaultInfo].files
        closure.append(files)
        members.append({
            "label": _label_text(dep.label),
            "files": sorted([f.short_path for f in files.to_list()]),
        })
    index = ctx.actions.declare_file(ctx.label.name + ".release-index.json")
    ctx.actions.write(index, json.encode_indent({
        "format": "daemonarchy-release-index/1",
        "manifest": ctx.attr.manifest,
        "abi": ctx.attr.abi,
        "version": ctx.attr.version,
        "title": ctx.attr.title,
        "members": sorted(members, key = lambda m: m["label"]),
        "unbuilt": ctx.attr.unbuilt,
    }, indent = "  ") + "\n")

    # asking for a manifest asks for every file of its closure, so all of it is built
    return [DefaultInfo(files = depset([index], transitive = closure))]

release_manifest = rule(
    implementation = _release_manifest_impl,
    attrs = {
        "deps": attr.label_list(doc = "The roots of the manifest and the manifests it includes."),
        "manifest": attr.string(mandatory = True),
        "abi": attr.string(mandatory = True),
        "version": attr.string(),
        "title": attr.string(),
        "unbuilt": attr.string_list(doc = "Refs with no target in the tree; recorded in the index, not built."),
    },
)

def manifest_nodes(manifests, world_members):
    """One release_manifest per manifest and ABI. world_members maps an ABI to what `world:members` means for it."""
    for name, n in manifests.items():
        roots = n["labels"] + (world_members[n["abi"]] if n["world_members"] else [])
        release_manifest(
            name = name,
            deps = sorted({label: True for label in roots}) + [":" + i for i in n["includes"]],
            manifest = n["manifest"],
            abi = n["abi"],
            version = n["version"],
            title = n["title"],
            unbuilt = n["unbuilt"],
            # a wildcard build must not mean "build every release"
            tags = ["manual"],
        )
