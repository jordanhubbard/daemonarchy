#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Convert a FreeBSD port into a native super-source package of the monorepo (MONO-001, monorepo-supersource-architecture.md).

    portgen.py plan [--ports DIR] [--manifest FILE] [--tree .]        what is left to convert, by build system, as TSV
    portgen.py gen  ORIGIN... [--ports DIR] [--tree .] [--dry-run]    create pkgs/<category>/<name>/{BUILD.bazel,SOURCE.json,src,patches}
    portgen.py show ORIGIN [--ports DIR]                              what the generator read from the port, without writing anything

The port's Makefile is read, not run (no make): plain assignments only, `.if` and `.for` blocks are skipped and counted, the common
variable modifiers (:tl :tu :S/x/y/) are expanded, and what cannot be expanded is reported, never guessed.  The distfile comes from
the upstream URL when it can be derived (GitHub) or from the FreeBSD distfile cache by file name, and its SHA-256 must equal the
port's distinfo.  build/fetch/unpack_upstream.py unpacks it, applies files/patch-* and records SOURCE.json.  The recipe is chosen
from USES: cmake, meson, GNU configure (with or without autoreconf) and plain make are generated; qmake, cargo, go, python, perl,
gnome and other ecosystems are reported as "manual" with the reason.  Dependencies that already exist in the monorepo become `deps`;
the others are listed in a comment, as the old converter did.  A generated package is a first draft: the farm build decides.

Standard library only.
"""
import argparse
import csv
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
DISTCACHE = "http://distcache.freebsd.org/ports-distfiles/"  # http on purpose: its certificate does not match; distinfo's SHA-256 is the check

# USES words that mean the port needs more than a C or C++ build system and a handful of libraries.
ECOSYSTEM = ("python", "perl5", "cargo", "go", "gnome", "qt", "kde", "ruby", "gem", "lua", "php", "java", "mono", "dotnet", "elixir", "erlang",
             "node", "npm", "tcl", "tk", "fortran", "ocaml", "haskell", "dlang", "zig", "scons", "waf", "qmake", "sdl", "gl", "xorg", "gtk")


class Makefile:
    """The plain assignments of a port Makefile, in order, with conditional blocks left out."""

    ASSIGN = re.compile(r"^([A-Za-z0-9_.]+?)\s*([+?:!]?=)\s*(.*)$")

    def __init__(self, text):
        self.vars, self.skipped, self.unresolved = {}, 0, set()
        self.hooks = sorted(set(re.findall(r"^((?:pre|post|do)-(?:patch|configure|build|install|extract)(?:-[A-Za-z0-9_]+)*):", text, flags=re.M)))
        text = text.replace("\\\n", " ")
        depth = 0
        for raw in text.splitlines():
            line = raw.strip()
            if re.match(r"^\.\s*(if|ifdef|ifndef|for|ifmake)\b", line):
                depth += 1
                self.skipped += 1
                continue
            if re.match(r"^\.\s*(endif|endfor)\b", line):
                depth = max(0, depth - 1)
                continue
            if depth or not line or line.startswith(("#", ".", "\t")):
                continue
            m = self.ASSIGN.match(re.sub(r"\s+#.*$", "", line))
            if not m:
                continue
            name, op, val = m.groups()
            if op == "+=":
                self.vars[name] = (self.vars.get(name, "") + " " + val).strip()
            elif op == "?=":
                self.vars.setdefault(name, val)
            else:
                self.vars[name] = val

    def get(self, name, default=""):
        return self.expand(self.vars.get(name, default))

    def words(self, name):
        return self.get(name).split()

    def expand(self, s, depth=0):
        def sub(m):
            name, mods = m.group(1), m.group(2) or ""
            v = self.vars.get(name)
            if v is None:
                v = {"LOCALBASE": "/usr", "PREFIX": "/usr", "WRKSRC": ".", "FILESDIR": "files", "DATADIR": "/usr/share/" + self.vars.get("PORTNAME", ""),
                     "MAKE_CMD": "make", "CC": "cc", "CXX": "c++", "ARCH": "amd64", "OPSYS": "FreeBSD", "STAGEDIR": "$STAGE_OUT",
                     "SH": "sh", "TRUE": "true", "ECHO_CMD": "echo", "RM": "rm", "MKDIR": "mkdir -p", "CP": "cp", "MV": "mv", "LN": "ln",
                     "PORTVERSION": self.vars.get("DISTVERSION", "")}.get(name)
            if v is None:
                self.unresolved.add(name)
                return m.group(0)
            v = self.expand(v, depth + 1) if depth < 8 else v
            for mod in [x for x in re.split(r":(?![^/]*/[^/]*/)", mods) if x]:
                if mod == "tl":
                    v = v.lower()
                elif mod == "tu":
                    v = v.upper()
                elif mod.startswith("S") and len(mod) > 1:
                    d = mod[1]
                    parts = mod[2:].split(d)
                    if len(parts) >= 2:
                        pat, rep = parts[0], parts[1]
                        flags = parts[2] if len(parts) > 2 else ""
                        v = re.sub(re.escape(pat.strip("^$")) if not pat.startswith("^") else "^" + re.escape(pat[1:]), rep.replace("\\", "\\\\"), v, count=0 if "g" in flags else 1)
                else:
                    self.unresolved.add(name + ":" + mod)
            return v
        return re.sub(r"\$\{([A-Za-z0-9_.]+)((?::[^}]*)?)\}", lambda m: sub(m), s)


def read_distinfo(path):
    out = {}
    if os.path.exists(path):
        for line in open(path):
            m = re.match(r"SHA256 \((.+)\) = ([0-9a-f]{64})", line)
            if m:
                out[m.group(1)] = m.group(2)
    return out


def split_deps(mk, name):
    """'lib:origin' pairs of a *_DEPENDS variable (a ':tag' after the origin and ':build' style suffixes are dropped)."""
    res = []
    for w in mk.words(name):
        parts = w.split(":")
        if len(parts) >= 2:
            res.append((parts[0], parts[1].rstrip("/")))
    return res


def option_flags(mk, kind):
    """Flags the per-option variables add, from each option's default state (OPTIONS_DEFINE and OPTIONS_DEFAULT)."""
    on = set(mk.words("OPTIONS_DEFAULT"))
    out = []
    for opt in mk.words("OPTIONS_DEFINE") + mk.words("OPTIONS_DEFAULT"):
        state = opt in on
        if kind == "cmake":
            out += ["-D%s=%s" % (x, "ON" if state else "OFF") for x in mk.words(opt + "_CMAKE_BOOL")]
            out += ["-D%s=%s" % (x, "OFF" if state else "ON") for x in mk.words(opt + "_CMAKE_BOOL_OFF")]
            out += mk.words(opt + ("_CMAKE_ON" if state else "_CMAKE_OFF"))
        elif kind == "meson":
            out += ["-D%s=%s" % (x, "true" if state else "false") for x in mk.words(opt + "_MESON_TRUE")]
            out += ["-D%s=%s" % (x, "false" if state else "true") for x in mk.words(opt + "_MESON_FALSE")]
            out += ["-D%s=%s" % (x, "enabled" if state else "disabled") for x in mk.words(opt + "_MESON_ENABLED")]
            out += ["-D%s=%s" % (x, "disabled" if state else "enabled") for x in mk.words(opt + "_MESON_DISABLED")]
            out += mk.words(opt + ("_MESON_ON" if state else "_MESON_OFF"))
        else:
            out += [("--enable-%s" if state else "--disable-%s") % x for x in mk.words(opt + "_CONFIGURE_ENABLE")]
            out += [("--with-%s" if state else "--without-%s") % x for x in mk.words(opt + "_CONFIGURE_WITH")]
            out += mk.words(opt + ("_CONFIGURE_ON" if state else "_CONFIGURE_OFF"))
    return out


def option_args(mk, var, suffix):
    """Arguments an option adds when it is on by default (OPTIONS_DEFAULT), e.g. FOO_CONFIGURE_ON."""
    out = []
    for opt in mk.words("OPTIONS_DEFAULT"):
        out += mk.words("%s_%s_ON" % (opt, suffix)) if suffix else mk.words("%s_%s" % (opt, var))
    return out


class Port:
    def __init__(self, origin, ports_dir):
        self.origin, self.dir = origin, os.path.join(ports_dir, origin)
        self.mk = Makefile(open(os.path.join(self.dir, "Makefile")).read())
        mk = self.mk
        self.name = mk.get("PORTNAME")
        self.version = mk.get("DISTVERSIONPREFIX") + (mk.get("DISTVERSION") or mk.get("PORTVERSION")) + mk.get("DISTVERSIONSUFFIX")
        self.uses = [u.split(":")[0] for u in mk.words("USES")]
        self.use_args = {u.split(":")[0]: u.split(":")[1:] for u in mk.words("USES")}
        self.distinfo = read_distinfo(os.path.join(self.dir, "distinfo"))
        self.patches = sorted(os.path.join(self.dir, "files", f) for f in os.listdir(os.path.join(self.dir, "files")) if f.startswith("patch-")) \
            if os.path.isdir(os.path.join(self.dir, "files")) else []
        # what the options that are on by default add: their extra patches, in option order, after the plain ones
        self.on = mk.words("OPTIONS_DEFAULT")
        for opt in self.on:
            for x in mk.words(opt + "_EXTRA_PATCHES"):
                f = os.path.join(self.dir, x.replace("${FILESDIR}", "files").replace("files/", "files/", 1))
                if os.path.exists(f):
                    self.patches.append(f)
                else:
                    self.unresolved_extra = getattr(self, "unresolved_extra", []) + [x]

    # -- build system ------------------------------------------------------------------------------------------------------------
    def build_system(self):
        u = self.uses
        eco = [w for w in u if any(w == e or w.startswith(e) for e in ECOSYSTEM) and w not in ("gl",)]
        if "cmake" in u and not eco:
            return "cmake", ""
        if "meson" in u and not [e for e in eco if e != "meson"]:
            return "meson", ""
        if eco:
            return "manual", "USES " + ",".join(eco)
        if self.mk.get("GNU_CONFIGURE"):
            return "gnu_configure", ""
        if self.mk.get("USE_GNOME") or self.mk.get("USE_QT") or self.mk.get("USE_KDE") or self.mk.get("USE_XORG") or self.mk.get("USE_GL"):
            return "manual", "USE_GNOME/QT/KDE/XORG/GL"
        if "gmake" in u or "makefile" in u or not u or True:
            return "make", ""

    # -- the distfile ----------------------------------------------------------------------------------------------------------
    def distfile(self):
        """(file name, sha256, upstream url or '')"""
        mk = self.mk
        names = [n for n in self.distinfo]
        if not names:
            return None
        name = names[0]
        url = ""
        if mk.get("USE_GITHUB") and "_GH" in name:
            acct = mk.get("GH_ACCOUNT") or self.name
            proj = mk.get("GH_PROJECT") or self.name
            tag = mk.get("GH_TAGNAME") or (mk.get("DISTVERSIONPREFIX") + (mk.get("DISTVERSION") or mk.get("PORTVERSION")) + mk.get("DISTVERSIONSUFFIX"))
            url = "https://codeload.github.com/%s/%s/tar.gz/%s" % (acct, proj, tag)
        return name, self.distinfo[name], url

    # -- the recipe --------------------------------------------------------------------------------------------------------------
    def args(self, var):
        mk = self.mk
        return [self.clean(a) for a in mk.words(var)]

    def clean(self, a):
        return a.replace("${PREFIX}", "/usr").replace("${LOCALBASE}", "/usr").replace("/usr/local", "/usr")

    def recipe(self, system, dest, links=()):
        mk = self.mk
        W = ['set -eu', 'PATH="$PATH:/usr/local/bin"; export PATH', 'OUT="$(cd "$STAGE_OUT" && pwd)"',
             'W="$(mktemp -d "${TMPDIR:-/tmp}/%s-build.XXXXXX")"' % self.name, 'trap \'rm -rf "$W"\' EXIT', 'export TMPDIR="$W"',
             '. build/rules/dep_env.sh', 'cp -R %s/src "$W/src"' % dest, 'chmod -R u+w "$W/src"', 'cd "$W/src"',
             'GM=gmake', 'command -v "$GM" >/dev/null 2>&1 || GM=/usr/local/bin/gmake']
        for path, target in links:   # symlinks that loop or point at directories were dropped from the tree (Bazel's glob cannot follow them)
            W.append("mkdir -p %s && ln -s %s %s" % (shq(os.path.dirname(path) or "."), shq(target), shq(path)))
        env = []
        for k in ("CONFIGURE_ENV", "MAKE_ENV", "CFLAGS", "CXXFLAGS", "LDFLAGS", "CPPFLAGS"):
            for w in mk.words(k) if k.endswith("ENV") else []:
                if "=" in w and "$" not in self.clean(w):
                    env.append(self.clean(w))
        for k in ("CFLAGS", "CXXFLAGS", "LDFLAGS", "CPPFLAGS"):
            v = self.clean(mk.get(k))
            if v and "$" not in v:
                W.append('export %s="${%s:-} %s"' % (k, k, v))
        if system == "cmake":
            extra = self.args("CMAKE_ARGS") + ["-D%s=ON" % x for x in mk.words("CMAKE_ON")] + ["-D%s=OFF" % x for x in mk.words("CMAKE_OFF")]
            extra += [a for a in option_args(mk, "", "CMAKE") ]
            extra += option_flags(mk, "cmake")
            W += ['mkdir "$W/b"',
                  'cmake -S . -B "$W/b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib %s >cmake.log 2>&1 || { tail -40 cmake.log; exit 1; }' % " ".join(shq(x) for x in extra),
                  'cmake --build "$W/b" -j"${JOBS:-4}" >build.log 2>&1 || { tail -40 build.log; exit 1; }',
                  'DESTDIR="$OUT" cmake --install "$W/b" >install.log 2>&1 || { tail -40 install.log; exit 1; }']
        elif system == "meson":
            extra = self.args("MESON_ARGS") + ["-D%s=true" % x for x in mk.words("MESON_TRUE")] + ["-D%s=false" % x for x in mk.words("MESON_FALSE")] + option_flags(mk, "meson")
            W += ['meson setup "$W/b" . --prefix=/usr --libdir=lib --buildtype=release --wrap-mode=nodownload %s >meson.log 2>&1 || { tail -40 meson.log; exit 1; }' % " ".join(shq(x) for x in extra),
                  'ninja -C "$W/b" -j "${JOBS:-4}" >build.log 2>&1 || { tail -40 build.log; exit 1; }',
                  'DESTDIR="$OUT" meson install -C "$W/b" --no-rebuild >install.log 2>&1 || { tail -40 install.log; exit 1; }']
        elif system == "gnu_configure":
            extra = self.args("CONFIGURE_ARGS") + [self.clean(a) for a in option_flags(mk, "configure")]
            pre = []
            if "autoreconf" in self.uses:
                pre.append("autoreconf -fi >autoreconf.log 2>&1 || { tail -40 autoreconf.log; exit 1; }")
            else:
                pre.append('sleep 1; touch aclocal.m4 2>/dev/null || true; sleep 1; touch configure; sleep 1; find . \\( -name Makefile.in -o -name config.h.in \\) -exec touch {} +')
            if "libtool" in self.uses:
                pass
            W += pre
            W += ['%s./configure --prefix=/usr --mandir=/usr/share/man --infodir=/usr/share/info --disable-static --enable-shared %s >configure.log 2>&1 || { tail -40 configure.log; exit 1; }' % (" ".join(shq(e) for e in env) + " " if env else "", " ".join(shq(x) for x in extra)),
                  '"$GM" -j"${JOBS:-4}" %s %s >make.log 2>&1 || { tail -40 make.log; exit 1; }' % (self.mk.get("ALL_TARGET"), " ".join(shq(x) for x in self.args("MAKE_ARGS"))),
                  '"$GM" %s DESTDIR="$OUT" %s >install.log 2>&1 || { tail -40 install.log; exit 1; }' % (self.mk.get("INSTALL_TARGET") or "install", " ".join(shq(x) for x in self.args("MAKE_ARGS"))),
                  "find \"$OUT\" -name '*.la' -delete"]
        else:  # plain make
            mj = "-j\"${JOBS:-4}\" " + self.mk.get("ALL_TARGET")
            W += ['"$GM" %s PREFIX=/usr %s >make.log 2>&1 || { tail -40 make.log; exit 1; }' % (mj, " ".join(shq(x) for x in self.args("MAKE_ARGS"))),
                  '"$GM" %s PREFIX=/usr DESTDIR="$OUT" %s >install.log 2>&1 || { tail -40 install.log; exit 1; }' % (self.mk.get("INSTALL_TARGET") or "install", " ".join(shq(x) for x in self.args("MAKE_ARGS")))]
        W.insert(W.index('GM=gmake') + 2 if system in ("gnu_configure", "make") else len(W), 'mkdir -p "$OUT/usr/bin" "$OUT/usr/sbin" "$OUT/usr/lib" "$OUT/usr/libexec" "$OUT/usr/include" "$OUT/usr/share/man/man1" "$OUT/usr/share/man/man8"') if system in ("gnu_configure", "make") else None
        W += ['find "$OUT" -type d -empty -delete 2>/dev/null || true',
              'if [ -d "$OUT/usr/lib/pkgconfig" ]; then mkdir -p "$OUT/usr/libdata"; mv "$OUT/usr/lib/pkgconfig" "$OUT/usr/libdata/pkgconfig"; fi',
              'if [ -d "$OUT/usr/local" ]; then echo "installed under /usr/local; the recipe must use /usr" >&2; exit 1; fi']
        return "\n".join(W)


def shq(x):
    return x if re.fullmatch(r"[A-Za-z0-9_./:=+,@%-]+", x) else "'" + x.replace("'", "'\\''") + "'"


def load_manifest(path):
    rows = {}
    for r in csv.DictReader(open(path), delimiter="\t"):
        rows[r["origin"]] = r
    return rows


def label_for(tree, manifest, origin):
    """The label of an origin already converted to a native package (upstream_build or daemonarchy_pkg), or None.  An old port() wrapper
    returns PortInfo, which a native package cannot depend on, so it counts as not converted."""
    r = manifest.get(origin)
    cands = [r["monorepo_pkg"]] if r else []
    cands.append("pkgs/" + origin)
    for c in cands:
        b = os.path.join(tree, c, "BUILD.bazel")
        if not os.path.exists(b):
            continue
        text = open(b).read()
        m = re.search(r"(?:upstream_build|daemonarchy_pkg|cc_pkg)\(\s*name\s*=\s*\"([^\"]+)\"", text)
        if not m:
            continue
        base = os.path.basename(c)
        return "//" + c + ("" if m.group(1) == base else ":" + m.group(1))
    return None


def build_text(port, system, dest, tree, manifest, dist, links=()):
    deps, missing = [], []
    pairs = []
    for var in ("LIB_DEPENDS", "BUILD_DEPENDS", "RUN_DEPENDS"):
        pairs += split_deps(port.mk, var)
        for opt in port.on:
            pairs += split_deps(port.mk, opt + "_" + var)
    for var in (0,):
        for _, origin in pairs:
            lab = label_for(tree, manifest, origin)
            if lab and lab not in deps:
                deps.append(lab)
            elif not lab and origin not in missing:
                missing.append(origin)
    lic = port.mk.get("LICENSE")
    head = "# %s %s, unpacked in src/ (SOURCE.json), built with the recipe below against the dependency roots, staged under /usr.\n" % (port.name, port.version)
    head += "# Generated by tools/portgen/portgen.py from the port %s (%s); a first draft that the farm build confirms or fixes.\n" % (port.origin, system)
    if port.mk.hooks:
        head += "# Port hooks not carried over (check them against the build): %s\n" % " ".join(port.mk.hooks)
    if missing:
        head += "# Dependencies not in the monorepo yet (the host provides them for now): %s\n" % " ".join(missing)
    pn = os.path.basename(dest)   # the label is //pkgs/<category>/<dir>, so the target is named after the directory
    out = head + 'load("//build/rules:pkg.bzl", "upstream_build")\n\npackage(default_visibility = ["//visibility:public"])\n\nupstream_build(\n'
    out += '    name = %s,\n    aliases = [%s],\n    build_system = %s,\n' % (json.dumps(pn), json.dumps(port.name if port.name != pn else pn), json.dumps(system))
    out += '    cmd = """\n%s\n""",\n' % port.recipe(system, dest, links).replace('\\', '\\\\')
    out += '    origin = %s,\n    owner = %s,\n    pname = %s,\n' % (json.dumps(port.origin), json.dumps(pn), json.dumps(pn))
    out += '    srcs = glob(["src/**"]) + ["//build/rules:dep_env.sh"],\n    stratum = "app",\n    version = %s,\n' % json.dumps(port.version)
    if deps:
        out += '    deps = [%s],\n' % ", ".join(json.dumps(d) for d in deps)
    out += ')\n'
    return out, deps, missing


def fetch(name, sha, url, distdir):
    os.makedirs(distdir, exist_ok=True)
    path = os.path.join(distdir, name)
    if not (os.path.exists(path) and hashlib.sha256(open(path, "rb").read()).hexdigest() == sha):
        last = None
        for u in ([url] if url else []) + [DISTCACHE + name]:
            try:
                with urllib.request.urlopen(u, timeout=120) as r, open(path, "wb") as f:
                    f.write(r.read())
                if hashlib.sha256(open(path, "rb").read()).hexdigest() == sha:
                    return path, u
                last = "sha256 mismatch from " + u
            except Exception as e:  # try the next source
                last = "%s: %s" % (u, e)
        raise RuntimeError("cannot fetch %s: %s" % (name, last))
    return path, url or DISTCACHE + name


def drop_git_metadata(src):
    """Upstream's .gitignore and .gitattributes files would hide files of the tree from this repository (a generated configure, a
    config/ directory) or change how git archive writes them; they mean nothing here.  Returns the paths relative to src."""
    out = []
    for dp, dns, fns in os.walk(src):
        for n in fns:
            if n in (".gitignore", ".gitattributes", ".gitmodules"):
                out.append(os.path.relpath(os.path.join(dp, n), src))
    for r in out:
        os.unlink(os.path.join(src, r))
    return sorted(out)


def ignored_files(tree, dest):
    """Files of dest that the repository's own ignore rules would leave out of a commit."""
    p = subprocess.run(["git", "-C", tree, "ls-files", "--others", "--ignored", "--exclude-standard", dest], capture_output=True, text=True)
    return [x for x in p.stdout.split("\n") if x]


def drop_odd_names(src):
    """Remove files whose names Bazel cannot take as inputs (non-ASCII, so often test fixtures); return their paths relative to src."""
    out = []
    for dp, dns, fns in os.walk(src):
        for n in fns:
            if not re.fullmatch(r"[\x20-\x7e]+", n) or n.endswith(" "):
                out.append(os.path.relpath(os.path.join(dp, n), src))
    for r in out:
        os.unlink(os.path.join(src, r))
    return sorted(out)


def drop_symlinks(src):
    """Remove the symlinks Bazel cannot glob over (to a directory, dangling or looping); return [(path, target)] relative to src."""
    out = []
    for dp, dns, fns in os.walk(src, followlinks=False):
        for n in list(dns) + list(fns):
            f = os.path.join(dp, n)
            if os.path.islink(f) and (os.path.isdir(f) or not os.path.exists(f) or os.path.realpath(f).startswith(os.path.realpath(dp) + os.sep + n)
                                      or os.path.commonpath([os.path.realpath(f), os.path.realpath(dp)]) == os.path.realpath(f)):
                out.append((os.path.relpath(f, src), os.readlink(f)))
    for path, _ in out:
        os.unlink(os.path.join(src, path))
    return sorted(out)


def convert(origin, args, manifest):
    port = Port(origin, args.ports)
    system, why = port.build_system()
    if system == "manual":
        return {"origin": origin, "status": "manual", "reason": why}
    custom = [h for h in port.mk.hooks if h in ("do-build", "do-install", "do-configure")]
    if custom or port.mk.get("NO_BUILD"):
        return {"origin": origin, "status": "manual", "reason": "custom " + ("/".join(custom) if custom else "NO_BUILD") + " in the port"}
    df = port.distfile()
    if not df:
        return {"origin": origin, "status": "skip", "reason": "no distinfo"}
    if port.mk.unresolved & {"DISTNAME", "WRKSRC", "DISTFILES"} or port.mk.get("WRKSRC_SUBDIR") or port.mk.get("DISTFILES"):
        return {"origin": origin, "status": "manual", "reason": "WRKSRC/DISTFILES customised"}
    if len(port.distinfo) > 1:
        return {"origin": origin, "status": "manual", "reason": "%d distfiles" % len(port.distinfo)}
    r = manifest.get(origin)
    dest = r["monorepo_pkg"] if r else "pkgs/" + origin
    text, deps, missing = build_text(port, system, dest, args.tree, manifest, df)
    res = {"origin": origin, "status": "ok", "hooks": len(port.mk.hooks), "system": system, "dest": dest, "deps": len(deps), "missing": len(missing), "patches": len(port.patches), "version": port.version}
    if args.dry_run:
        return res
    full = os.path.join(args.tree, dest)
    if os.path.exists(os.path.join(full, "src")):
        b = os.path.join(full, "BUILD.bazel")
        if args.force and os.path.exists(b) and "Generated by tools/portgen/portgen.py" in open(b).read():
            shutil.rmtree(os.path.join(full, "src"))
            shutil.rmtree(os.path.join(full, "patches"), ignore_errors=True)
            if os.path.exists(os.path.join(full, "SOURCE.json")):
                os.unlink(os.path.join(full, "SOURCE.json"))
        else:
            return {"origin": origin, "status": "skip", "reason": "src already exists"}
    path, url = fetch(df[0], df[1], df[2], args.distdir)
    oldb = os.path.join(full, "BUILD.bazel")
    if os.path.exists(oldb) and "port(" in open(oldb).read():   # an old wrapper: its leftovers (distinfo, pkg-plist, ...) go with it
        for leftover in ("distinfo", "pkg-descr", "pkg-plist", "pkg-message", "pkg-install", "pkg-deinstall"):
            if os.path.exists(os.path.join(full, leftover)):
                os.unlink(os.path.join(full, leftover))
        shutil.rmtree(os.path.join(full, "files"), ignore_errors=True)
    cmd = [sys.executable, os.path.join(args.tree, "build/fetch/unpack_upstream.py"), "--dest", dest, "--url", url, "--sha256", df[1], "--from-file", path,
           "--version", port.version, "--license", port.mk.get("LICENSE"), "--origin", origin]
    for p in port.patches:
        cmd += ["--patch", p]
    os.makedirs(full, exist_ok=True)
    p = subprocess.run(cmd, cwd=args.tree, capture_output=True, text=True)
    if p.returncode != 0:
        return {"origin": origin, "status": "failed", "reason": (p.stderr or p.stdout).strip()[-300:]}
    gitmeta = drop_git_metadata(os.path.join(full, "src"))
    odd = drop_odd_names(os.path.join(full, "src"))
    links = drop_symlinks(os.path.join(full, "src"))
    if gitmeta or odd or links:   # recorded in SOURCE.json (links are recreated by the recipe); the digest is refreshed for the tree without them
        meta = json.load(open(os.path.join(full, "SOURCE.json")))
        if odd or gitmeta:
            meta["dropped_files"] = sorted(odd + gitmeta)
        if links:
            meta["dropped_symlinks"] = [list(x) for x in links]
        json.dump(meta, open(os.path.join(full, "SOURCE.json"), "w"), indent=1)
        open(os.path.join(full, "SOURCE.json"), "a").write("\n")
        subprocess.run([sys.executable, os.path.join(args.tree, "build/fetch/unpack_upstream.py"), "--normalize", dest], cwd=args.tree, capture_output=True, check=True)
    if links:
        text, deps, missing = build_text(port, system, dest, args.tree, manifest, df, links)
        res["symlinks"] = len(links)
    open(os.path.join(full, "BUILD.bazel"), "w").write(text)
    ign = ignored_files(args.tree, dest)
    if ign:
        res["status"], res["reason"] = "ignored-files", "%d files a .gitignore rule would leave out of the commit, e.g. %s" % (len(ign), ign[0])
    return res


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("command", choices=["plan", "gen", "show"])
    ap.add_argument("origins", nargs="*")
    ap.add_argument("--ports", default=os.path.expanduser("~/Src/daemonarchy-ports"))
    ap.add_argument("--tree", default=ROOT)
    ap.add_argument("--manifest", default=None)
    ap.add_argument("--distdir", default=os.path.expanduser("~/.cache/portgen/distfiles"))
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--force", action="store_true", help="regenerate a package this tool generated before (its src, patches and SOURCE.json are removed first)")
    a = ap.parse_args(argv)
    manifest = load_manifest(a.manifest or os.path.join(a.tree, "docs/roadmap/monorepo-supersource-manifest.tsv"))
    if a.command == "show":
        p = Port(a.origins[0], a.ports)
        sysm, why = p.build_system()
        print(json.dumps({"name": p.name, "version": p.version, "uses": p.uses, "build_system": sysm, "why": why, "distfile": p.distfile(),
                          "patches": [os.path.basename(x) for x in p.patches], "unresolved": sorted(p.mk.unresolved), "conditional_blocks_skipped": p.mk.skipped, "hooks": p.mk.hooks,
                          "lib_depends": split_deps(p.mk, "LIB_DEPENDS"), "build_depends": split_deps(p.mk, "BUILD_DEPENDS")}, indent=1))
        return 0
    if a.command == "plan":
        w = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
        w.writerow(["origin", "status", "system", "reason", "deps", "missing_deps", "patches", "hooks"])
        for origin, r in sorted(manifest.items()):
            if r["disposition"] != "unpack_super_source":
                continue
            d = os.path.join(a.tree, r["monorepo_pkg"])
            b = os.path.join(d, "BUILD.bazel")
            if os.path.exists(b) and "upstream_build(" in open(b).read() and os.path.isdir(os.path.join(d, "src")):
                continue
            if not os.path.exists(os.path.join(a.ports, origin, "Makefile")):
                w.writerow([origin, "no-port", "", "no Makefile in the ports tree", "", "", ""])
                continue
            a2 = argparse.Namespace(**{**vars(a), "dry_run": True})
            try:
                res = convert(origin, a2, manifest)
            except Exception as e:
                res = {"origin": origin, "status": "error", "reason": str(e)[:80]}
            w.writerow([origin, res["status"], res.get("system", ""), res.get("reason", ""), res.get("deps", ""), res.get("missing", ""), res.get("patches", ""), res.get("hooks", "")])
        return 0
    rc = 0
    for origin in a.origins:
        try:
            res = convert(origin, a, manifest)
        except Exception as e:
            res = {"origin": origin, "status": "error", "reason": str(e)}
        print(json.dumps(res))
        rc |= res["status"] in ("failed", "error", "ignored-files")
    return rc


if __name__ == "__main__":
    sys.exit(main())
