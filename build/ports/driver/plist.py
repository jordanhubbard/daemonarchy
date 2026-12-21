#!/usr/bin/env python3
"""Check a staged tree against a port's pkg-plist and write the package-contents tree.

usage: plist.py --stage DIR --out DIR --list FILE [--plist FILE] [--plist-file NAME]... [--sub K=V]... [--autoplist]

Expands the %%VAR%% substitutions of the plist, understands the plist keywords that name no file
(@comment, @dir, @owner, @group, @mode, @ldconfig, @shell ...), and compares the listed files with what the
port staged. Files listed but not staged, and staged but not listed, are errors unless --autoplist.
The out tree holds exactly the listed files, so dependents see the package and nothing else.
"""
import argparse
import os
import re
import shutil
import sys

ap = argparse.ArgumentParser()
ap.add_argument('--stage', required=True)
ap.add_argument('--out', required=True)
ap.add_argument('--list', required=True)
ap.add_argument('--plist')
ap.add_argument('--plist-file', action='append', default=[])
ap.add_argument('--sub', action='append', default=[])
ap.add_argument('--autoplist', action='store_true')
ap.add_argument('--prefix', default='usr/local')
ap.add_argument('--info', action='append', default=[])
ap.add_argument('--docsdir', default='')
ap.add_argument('--docs', action='append', default=[], help='PORTDOCS pattern, relative to the docs directory')
ap.add_argument('--examplesdir', default='')
ap.add_argument('--examples', action='append', default=[], help='PORTEXAMPLES pattern')
ap.add_argument('--auto-file', action='append', default=[], help='file the framework adds to the plist')
ap.add_argument('--auto-dir', action='append', default=[], help='directory whose files the framework adds to the plist')
ap.add_argument('--perl-packlist', action='store_true', help='USES=perl5: .packlist files are added to the plist')
ap.add_argument('--tolerate-unlisted', action='append', default=[], help='directory whose unlisted files are left out of the package')
a = ap.parse_args()

subs = dict(s.split('=', 1) for s in a.sub)
lines = []
if a.plist:
    lines += open(a.plist).read().splitlines()
lines += a.plist_file


def subst(s):
    return re.sub(r'%%(\w+)%%', lambda m: subs.get(m.group(1), m.group(0)), s)


NOFILE = ('@owner', '@group', '@mode', '@ldconfig', '@exec', '@unexec', '@preexec', '@postexec', '@preunexec',
          '@postunexec', '@desktop-file-utils', '@glib-schemas', '@kld', '@lib32', '@shared-mime-info',
          '@gtk-icon-cache', '@fcfontsdir', '@fontsdir', '@fc', '@touch')
expected, dirs = [], []
for raw in lines:
    s = subst(raw).strip()
    if not s or s.startswith('@comment'):
        continue
    m = re.match(r'^@\([^)]*\)\s*(.*)$', s)        # @(owner,group,mode) file
    if m:
        s = m.group(1)
    s = re.sub(r'^(@(?:dir|rmdir|dirrm))\([^)]*\)', r'\1', s)   # @dir(owner,group,mode) path
    if s.startswith('@'):
        kw, _, arg = s.partition(' ')
        if kw in ('@dir', '@rmdir', '@dirrm'):
            dirs.append(arg.strip())
        elif kw == '@sample':
            expected.append(arg.split()[0])       # the .sample file itself is packaged
        elif kw in ('@info', '@shell'):
            expected.append(arg.strip())
        elif kw in NOFILE:
            pass
        else:
            print('plist.py: keyword %s not understood: %s' % (kw, s), file=sys.stderr)
            sys.exit(3)
        continue
    expected.append(s)

root = os.path.join(a.stage, a.prefix)
actual = []
for dp, dn, fn in os.walk(root):
    for f in fn:
        actual.append(os.path.relpath(os.path.join(dp, f), root))
    for d in dn:
        p = os.path.join(dp, d)
        if os.path.islink(p):
            actual.append(os.path.relpath(p, root))
actual = sorted(set(actual))
import fnmatch


def auto_list(dirrel, pats):
    # PORTDOCS / PORTEXAMPLES: staged files matching the patterns are packaged without a plist entry.
    out = []
    for f in actual:
        if f.startswith(dirrel + '/'):
            rel = f[len(dirrel) + 1:]
            if any(fnmatch.fnmatchcase(rel, p) or rel.split('/')[0] == p for p in pats):
                out.append(f)
    return out


if a.docs and a.docsdir and subs.get('PORTDOCS', '') == '':
    expected += auto_list(a.docsdir, a.docs)
if a.examples and a.examplesdir and subs.get('PORTEXAMPLES', '') == '':
    expected += auto_list(a.examplesdir, a.examples)
for f in a.auto_file:
    expected.append(subst(f))
for d in a.auto_dir:
    d = subst(d)
    expected += [f for f in actual if f.startswith(d + '/')]
if a.perl_packlist:
    expected += [f for f in actual if os.path.basename(f) == '.packlist']
for i in a.info:
    # the info file and the pieces texinfo splits it into (name.info-1.gz ...)
    expected += [f for f in actual if f == 'share/info/%s.info.gz' % i or (f.startswith('share/info/%s.info-' % i) and f.endswith('.gz'))]
if a.autoplist:
    expected = list(actual)
exp = sorted(set(expected))
missing = [f for f in exp if f not in actual]
extra = [f for f in actual if f not in exp and not any(f.startswith(d + '/') for d in a.tolerate_unlisted)]
with open(a.list, 'w') as f:
    f.write(''.join(x + '\n' for x in exp))
if missing or extra:
    print('plist mismatch: %d listed and not staged, %d staged and not listed' % (len(missing), len(extra)), file=sys.stderr)
    for m in missing:
        print('  listed, not staged: ' + m, file=sys.stderr)
    for m in extra:
        print('  staged, not listed: ' + m, file=sys.stderr)
    sys.exit(1)
os.makedirs(os.path.join(a.out, a.prefix), exist_ok=True)
for rel in exp:
    src = os.path.join(root, rel)
    dst = os.path.join(a.out, a.prefix, rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if os.path.islink(src):
        os.symlink(os.readlink(src), dst)
    else:
        shutil.copy2(src, dst)
for d in dirs:
    # an absolute @dir (/var/log/x) belongs to the root of the image, a relative one to the prefix
    os.makedirs(os.path.join(a.out, d.lstrip('/')) if d.startswith('/') else os.path.join(a.out, a.prefix, d), exist_ok=True)
print('plist ok: %d files' % len(exp))
