#!/usr/bin/env python3
"""PEP 517 wheel build and a minimal wheel installer, for pure-Python ports.

  pyinstall.py build WHEELDIR           build the wheel of the project in the current directory
  pyinstall.py install WHEELDIR PREFIX  unpack the wheel under PREFIX the way the ports framework installs it
"""
import glob
import importlib
import os
import sys
import zipfile


def build(whl):
    try:
        import tomllib
        with open('pyproject.toml', 'rb') as f:
            bs = tomllib.load(f).get('build-system', {})
        backend = bs.get('build-backend', 'setuptools.build_meta:__legacy__')
        for bp in bs.get('backend-path', []):
            sys.path.insert(0, os.path.abspath(bp))
    except FileNotFoundError:
        backend = 'setuptools.build_meta:__legacy__'
    mod, _, obj = backend.partition(':')
    m = importlib.import_module(mod)
    for part in filter(None, obj.split('.')):
        m = getattr(m, part)
    print(m.build_wheel(whl))


def install(whl, prefix):
    site = os.path.join(prefix, 'lib', 'python%d.%d' % sys.version_info[:2], 'site-packages')
    for w in sorted(glob.glob(os.path.join(whl, '*.whl'))):
        with zipfile.ZipFile(w) as z:
            for n in z.namelist():
                if n.endswith('/'):
                    continue
                top = n.split('/', 1)[0]
                if top.endswith('.data'):
                    kind, _, rest = n.split('/', 1)[1].partition('/')
                    dest = {'scripts': 'bin', 'purelib': None, 'platlib': None}.get(kind, kind)
                    target = os.path.join(site if dest is None else os.path.join(prefix, dest), rest)
                else:
                    target = os.path.join(site, n)
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with open(target, 'wb') as f:
                    f.write(z.read(n))
        print('installed', os.path.basename(w))


if sys.argv[1] == 'build':
    build(sys.argv[2])
else:
    install(sys.argv[2], sys.argv[3])
