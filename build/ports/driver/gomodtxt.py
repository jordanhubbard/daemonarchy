#!/usr/bin/env python3
"""Write vendor/modules.txt for a Go source tree whose dependencies are vendored without one.

  gomodtxt.py SRCDIR

A port that uses USES=go:modules without GO_MODULE gets its dependencies from GH_TUPLE entries that are extracted
into vendor/<module path>. `go build -mod=vendor` needs vendor/modules.txt to agree with go.mod; this writes it the way
`go mod vendor` does, from go.mod (requirements and replacements) and the vendored directories, with no network access
and no module cache. Nothing is written when the tree has no vendor directory or already has the file.
"""
import os
import re
import sys


def parse_gomod(path):
    req, repl, gover = [], [], ''
    block = None
    with open(path, errors='replace') as f:
        for raw in f:
            line = raw.split('//')[0].strip() if not raw.strip().startswith('//') else ''
            if not line:
                continue
            if block:
                if line == ')':
                    block = None
                    continue
                words = line.split()
                (req if block == 'require' else repl).append(words)
                continue
            m = re.match(r'^(require|replace|exclude|retract|tool|godebug|ignore)\s*\($', line)
            if m:
                block = m.group(1)
                continue
            m = re.match(r'^(require|replace)\s+(.*)$', line)
            if m:
                (req if m.group(1) == 'require' else repl).append(m.group(2).split())
                continue
            m = re.match(r'^go\s+(\S+)', line)
            if m:
                gover = m.group(1)
    return req, repl, gover


def unquote(s):
    return s[1:-1] if len(s) > 1 and s[0] in '"`' and s[-1] == s[0] else s


def packages(vdir, mod, others):
    """Directories below vendor/<mod> that hold Go files, except those that belong to another vendored module."""
    root = os.path.join(vdir, mod)
    out = []
    for d, subs, files in os.walk(root):
        rel = os.path.relpath(d, vdir).replace(os.sep, '/')
        subs[:] = sorted(s for s in subs if not s.startswith(('_', '.')) and s != 'testdata'
                         and (rel + '/' + s) not in others)
        if any(x.endswith('.go') and not x.endswith('_test.go') for x in files):
            out.append(rel)
    return out


def main(src):
    vdir = os.path.join(src, 'vendor')
    gomod = os.path.join(src, 'go.mod')
    if not os.path.isdir(vdir) or not os.path.exists(gomod) or os.path.exists(os.path.join(vdir, 'modules.txt')):
        return 0
    req, repl, _ = parse_gomod(gomod)
    mods = {}
    for w in req:
        if len(w) >= 2:
            mods[unquote(w[0])] = w[1]
    rep = {}
    for w in repl:
        if '=>' not in w:
            continue
        i = w.index('=>')
        left, right = w[:i], w[i + 1:]
        key = unquote(left[0])
        rep[key] = (left[1] if len(left) > 1 else None, unquote(right[0]), right[1] if len(right) > 1 else None)
    out = []
    names = set(mods)
    for mod in sorted(mods):
        ver = mods[mod]
        head = '# %s %s' % (mod, ver)
        r = rep.get(mod)
        if r and (r[0] is None or r[0] == ver):
            head += ' => %s%s' % (r[1], ' ' + r[2] if r[2] else '')
        out.append(head)
        gv = ''
        mf = os.path.join(vdir, mod, 'go.mod')
        if os.path.exists(mf):
            gv = parse_gomod(mf)[2]
        out.append('## explicit' + ('; go ' + gv if gv else ''))
        others = {n for n in names if n != mod and n.startswith(mod + '/')}
        out += packages(vdir, mod, others)
    with open(os.path.join(vdir, 'modules.txt'), 'w') as f:
        f.write('\n'.join(out) + '\n')
    return 0


sys.exit(main(sys.argv[1]))
