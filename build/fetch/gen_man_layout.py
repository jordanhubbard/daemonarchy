#!/usr/bin/env python3
"""Read the install layout of share/man from its Makefiles, without make (MONO-001; docs/roadmap/monorepo-data-packages.md).

    gen_man_layout.py --src SRCDIR_OF_share  --out pkgs/core/data/man_layout.bzl

A static reader for the few constructs the share/man Makefiles use: VAR=, VAR+=, line continuations, .if/.elif/.else/.endif on
${MK_X}, ${MACHINE_CPUARCH}, empty() and exists(), and the groups named in MANGROUPS. Options take the defaults of share/mk/src.opts.mk
(DEFAULT_YES / DEFAULT_NO lists; an option the file does not know is empty, so `!= "no"` is true, as in make), with MK_TESTS=no (tests
wait; this drops tests.7 and the ATF pages) and MK_SENDMAIL=no, MK_MAILWRAPPER=no (no MTA by default). It writes the pages and
MLINKS pairs for amd64 and for aarch64; what is the same on both is in the common lists.  Python 3 standard library only.
"""
import argparse
import os
import re
import sys

CPUS = {"amd64": "amd64", "aarch64": "aarch64"}


def opt_lists(srcopts):
    t = open(srcopts, encoding="utf-8").read().replace("\\\n", " ")
    def lst(name):
        m = re.search(r"^%s\s*=\s*(.*)$" % name, t, re.M)
        return set(m.group(1).split()) if m else set()
    return lst("__DEFAULT_YES_OPTIONS"), lst("__DEFAULT_NO_OPTIONS")


def logical_lines(path):
    out, cur = [], ""
    for raw in open(path, encoding="utf-8"):
        line = raw.rstrip("\n")
        if line.endswith("\\"):
            cur += line[:-1] + " "
            continue
        out.append(cur + line)
        cur = ""
    return out


class Env:
    def __init__(self, cpu, yes, no, makedir):
        self.v = {"MACHINE_CPUARCH": cpu, "MACHINE_ARCH": cpu}
        self.yes, self.no, self.makedir = yes, no, makedir
        for o in ("TESTS", "SENDMAIL", "MAILWRAPPER"):
            self.v["MK_" + o] = "no"

    def get(self, name):
        if name in self.v:
            return self.v[name]
        if name.startswith("MK_"):
            o = name[3:]
            if o in self.no:
                return "no"
            if o in self.yes:
                return "yes"
        return ""

    def expand(self, s):
        for _ in range(8):
            n = re.sub(r"\$\{([A-Za-z0-9_.]+)\}", lambda m: self.get(m.group(1)), s)
            if n == s:
                break
            s = n
        return s

    def cond(self, expr):
        e = re.sub(r"\$\{([A-Za-z0-9_.]+)\}", lambda m: '"%s"' % self.expand("${%s}" % m.group(1)), expr)
        e = re.sub(r"exists\(([^)]*)\)", lambda m: "True" if os.path.exists(m.group(1).strip()) else "False", e)
        e = re.sub(r"empty\(([^)]*)\)", lambda m: "True" if not self.expand(m.group(1)).strip() else "False", e)
        e = e.replace("||", " or ").replace("&&", " and ")
        e = re.sub(r"!(?!=)", " not ", e)
        e = re.sub(r"!defined\(.*?\)", "True", e)
        return bool(eval(e, {"__builtins__": {}}, {}))  # only comparisons of quoted words survive expansion


def evaluate(path, env):
    stack = []  # (active, taken)
    pages, mlinks = [], []
    groups = ["MAN"]
    for line in logical_lines(path):
        s = line.strip()
        if not s or s.startswith("#"):
            continue
        active = all(a for a, _ in stack)
        if s.startswith(".if"):
            c = env.cond(s[3:]) if active else False
            stack.append((c, c))
            continue
        if s.startswith(".elif"):
            a, taken = stack.pop()
            c = (not taken) and all(x for x, _ in stack) and env.cond(s[5:])
            stack.append((c, taken or c))
            continue
        if s.startswith(".else"):
            a, taken = stack.pop()
            stack.append((not taken, True))
            continue
        if s.startswith(".endif"):
            stack.pop()
            continue
        if s.startswith("."):
            continue
        m = re.match(r"([A-Za-z0-9_.${}]+)\s*([+?:]?=)\s*(.*)$", s)
        if not m or not active:
            continue
        name, op, val = m.groups()
        if op == ":=":
            val = env.expand(val)
            op = "="
        if op == "+=":
            env.v[name] = (env.v.get(name, "") + " " + val).strip()
        elif op == "?=":
            env.v.setdefault(name, val)
        else:
            env.v[name] = val
    for g in env.expand(env.v.get("MANGROUPS", "MAN")).split():
        pages += env.expand(env.v.get(g, "")).split()
        env.v.pop(g, None)
    ml = env.expand(env.v.pop("MLINKS", "")).split()
    mlinks = ["%s %s" % (ml[i], ml[i + 1]) for i in range(0, len(ml) - 1, 2)]
    return sorted(set(pages)), mlinks


def run(src):
    src = os.path.abspath(src)
    yes, no = opt_lists(os.path.join(src, "mk", "src.opts.mk"))
    res = {}
    for cpu in CPUS:
        pages, links = [], []
        base = os.path.join(src, "man")
        for d in sorted(os.listdir(base)):
            p = os.path.join(base, d)
            if not os.path.isdir(p):
                continue
            dirs = [p] + [os.path.join(p, x) for x in sorted(os.listdir(p)) if x.startswith(d + ".") and os.path.isdir(os.path.join(p, x))]
            for dd in dirs:
                mk = os.path.join(dd, "Makefile")
                if not os.path.exists(mk):
                    continue
                env = Env(cpu, yes, no, dd)
                cwd = os.getcwd()
                os.chdir(dd)
                try:
                    pg, ml = evaluate(mk, env)
                finally:
                    os.chdir(cwd)
                pages += pg
                links += ml
        res[cpu] = (sorted(set(pages)), sorted(set(links)))
    return res


def render(res):
    a, b = res["amd64"], res["aarch64"]
    def split(x, y):
        return sorted(set(x) & set(y)), sorted(set(x) - set(y)), sorted(set(y) - set(x))
    pc, pa, pb = split(a[0], b[0])
    lc, la, lb = split(a[1], b[1])
    def block(n, items):
        return "%s = [\n%s]\n" % (n, "".join('    "%s",\n' % i for i in items))
    return ('"""The pages and MLINKS share/man installs (generated by build/fetch/gen_man_layout.py from the Makefiles of share/man; do not edit).\n\n'
            'Defaults of src.opts.mk, MK_TESTS=no (tests wait), no MTA. COMMON is the same on amd64 and aarch64."""\n\n'
            + block("MAN_COMMON", pc) + "\n" + block("MAN_AMD64", pa) + "\n" + block("MAN_AARCH64", pb) + "\n"
            + block("MLINKS_COMMON", lc) + "\n" + block("MLINKS_AMD64", la) + "\n" + block("MLINKS_AARCH64", lb))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", required=True, help="the share/ directory of daemonarchy-src")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    text = render(run(a.src))
    with open(a.out, "w", encoding="utf-8") as f:
        f.write(text)
    print("wrote", a.out)


if __name__ == "__main__":
    sys.exit(main())
