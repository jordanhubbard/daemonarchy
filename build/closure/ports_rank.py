#!/usr/bin/env python3
"""Rank the ports origins that are not yet native in the monorepo (MONO-001 ports expansion).

Static reader of the ports tree's Makefiles (no make): the *_DEPENDS lines name the origins a port needs, USES names the build
infrastructure. Combined with closure.py's port_state (imported, left-behind, replaced) it gives, per not-imported origin:
  dependents   ports that name it in a *_DEPENDS line (build = BUILD_DEPENDS, run = LIB/RUN_DEPENDS), counted over the whole tree
  transitive   ports that reach it through those lines
  manifest     number of manifest roots (closure.py roots) that reach it through the Makefile dependency lines
  buildable    "easy" when USES is made of C/C++ build systems the native recipes already cover; "eco" when it needs an ecosystem
               (python, perl, go, cargo, java, ruby, node, ...); "hard" for anything else
It is a build-time tool: nothing shipped uses it.

    ports_rank.py --tree . --ports-tree PORTS [--top N] [--out FILE.tsv]
"""
import argparse
import collections
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import closure as cl  # noqa: E402
import manifest as mf  # noqa: E402

DEP = re.compile(r"^\s*(\w+_)?(BUILD|LIB|RUN|TEST|FETCH|EXTRACT|PATCH)_DEPENDS\s*[+?:]?=\s*(.*)$")
USES = re.compile(r"^\s*(?:\w+_)?USES\s*[+?:]?=\s*(.*)$")
ORIGIN = re.compile(r"^(?:\$\{PORTSDIR\}/|\.\./\.\./)?([a-z0-9][\w.+-]*/[\w.+-]+)")
EASY = {"cmake", "meson", "ninja", "gmake", "pkgconfig", "libtool", "autoreconf", "tar", "compiler", "localbase", "iconv", "shebangfix",
        "makeinstall", "gettext", "gettext-runtime", "gettext-tools", "readline", "ssl", "alias", "desktop-file-utils", "shared-mime-info",
        "ncurses", "execinfo", "cpe", "lua", "xorg", "gl", "sdl", "xorg-cat", "jpeg", "zip", "bz2"}
LANG_PREFIX = ("py-", "p5-", "rubygem-", "php-", "php8", "node-", "lua-", "ocaml-", "hs-", "linux-", "elixir-", "erlang-", "gnome-shell", "R-", "perl")
ECO = {"python", "perl5", "go", "cargo", "java", "ruby", "gem", "node", "npm", "php", "lazarus", "mono", "ocaml", "dotnet", "erlang",
       "elixir", "haskell", "cabal", "lua-ext", "gnome", "kde", "qt", "qt-dist", "mate", "xfce", "gstreamer", "fortran", "scons", "waf",
       "linux", "kmod", "linuxgl"}


def joined(path):
    out, buf = [], ""
    try:
        with open(path, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                line = line.rstrip("\n")
                if line.endswith("\\"):
                    buf += line[:-1] + " "
                    continue
                out.append(buf + line)
                buf = ""
    except OSError:
        pass
    return out


def read_port(path):
    deps = {"build": set(), "run": set(), "default": set()}
    uses = set()
    for line in joined(path):
        m = DEP.match(line)
        if m:
            kind = "build" if m.group(2) in ("BUILD", "FETCH", "EXTRACT", "PATCH", "TEST") else "run"
            for tok in m.group(3).split():
                if ":" in tok:
                    o = ORIGIN.match(tok.split(":", 1)[1])
                    if o:
                        deps[kind].add(o.group(1).split("@")[0])
                        if not m.group(1):
                            deps["default"].add(o.group(1).split("@")[0])
            continue
        m = USES.match(line)
        if m:
            for u in m.group(1).split():
                if u and not u.startswith("$"):
                    uses.add(re.split(r"[:,]", u)[0])
    return deps, uses


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tree", required=True)
    ap.add_argument("--ports-tree", required=True)
    ap.add_argument("--top", type=int, default=150)
    ap.add_argument("--out")
    a = ap.parse_args()
    inp = cl.Inputs(a.tree, (), a.ports_tree)
    roots, builddeps, _, _ = cl.compute(inp, os.path.join(a.tree, "profiles"))
    ports = {}
    for cat in sorted(os.listdir(a.ports_tree)):
        d = os.path.join(a.ports_tree, cat)
        if cat.startswith((".", "_")) or not os.path.isdir(d):
            continue
        for name in sorted(os.listdir(d)):
            mk = os.path.join(d, name, "Makefile")
            if os.path.isfile(mk):
                ports[cat + "/" + name] = read_port(mk)
    rev = collections.defaultdict(lambda: {"build": set(), "run": set()})
    for o, (deps, _) in ports.items():
        if o.rsplit("/", 1)[-1].startswith(LANG_PREFIX):
            continue  # modules of a language ecosystem do not count as dependents: no Python (or Perl, Ruby, ...) ships
        for k in ("build", "run"):
            for t in deps[k]:
                rev[t][k].add(o)
    state = {}
    # a native component names the origin it replaces (`origin = "archivers/liblz4"` in pkgs/archivers/lz4): count it as imported
    native_origin = set()
    for root, _dirs, files in os.walk(os.path.join(a.tree, "pkgs")):
        if "BUILD.bazel" in files:
            with open(os.path.join(root, "BUILD.bazel"), encoding="utf-8", errors="replace") as fh:
                native_origin.update(re.findall(r'^\s*origin = "([^"]+)"', fh.read(), re.M))

    def st(o):
        if o in native_origin:
            return cl.IMPORTED
        if o not in state:
            state[o] = cl.port_state(inp, o)[0]
        return state[o]

    done = (cl.IMPORTED, cl.SRC_WINS, cl.LEFT, cl.REPLACED)
    # transitive dependents (count of ports reaching it) and manifest reach
    def reach(start, edges):
        seen, todo = set(), list(start)
        while todo:
            x = todo.pop()
            if x in seen:
                continue
            seen.add(x)
            todo.extend(edges(x))
        return seen

    root_origins = [r["ref"][5:] for r in roots if r["ref"].startswith("port:") and r["ref"] != "port:www/chromium"]
    mreach = collections.Counter()
    for r in root_origins:
        for o in reach([r], lambda x: ports[x][0]["default"] if x in ports else ()):
            mreach[o] += 1
    rows = []
    for o in ports:
        if st(o) in done or o.rsplit("/", 1)[-1].startswith(LANG_PREFIX):
            continue
        base = o.rsplit("/", 1)[-1]
        stem = re.sub(r"(-libs|-lib|-devel|[0-9]+(\.[0-9]+)*)$", "", base)
        stem = stem[3:] if stem.startswith("lib") else stem
        poss = [c for c in (os.listdir(os.path.join(a.tree, "pkgs"))) for n in (base, stem, "lib" + stem) if os.path.isdir(os.path.join(a.tree, "pkgs", c, n))]
        if poss:
            state[o] = "possible-native"
        deps, uses = ports[o]
        direct_b, direct_r = len(rev[o]["build"]), len(rev[o]["run"])
        if direct_b + direct_r == 0 and mreach[o] == 0:
            continue
        trans = len(reach(list(rev[o]["build"] | rev[o]["run"]), lambda x: rev[x]["build"] | rev[x]["run"]) - {o})
        kind = "easy" if uses and uses <= EASY else ("eco" if uses & ECO else ("hard" if uses else "easy"))
        rows.append((o, mreach[o], direct_b, direct_r, trans, kind, st(o), ",".join(sorted(uses))))
    rows.sort(key=lambda r: (-r[1], -(r[2] + r[3]), -r[4], r[0]))
    out = open(a.out, "w") if a.out else sys.stdout
    out.write("origin\tmanifest\tbuild_dependents\trun_dependents\ttransitive\tbuildable\tstate\tuses\n")
    for r in rows[: a.top] if not a.out else rows:
        out.write("\t".join(str(x) for x in r) + "\n")
    sys.stderr.write("ports=%d not-imported-with-dependents=%d roots=%d\n" % (len(ports), len(rows), len(root_origins)))


if __name__ == "__main__":
    main()
