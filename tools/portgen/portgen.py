#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Convert a FreeBSD port into a native super-source package of the monorepo (MONO-001, monorepo-supersource-architecture.md).

    portgen.py plan [--ports DIR] [--manifest FILE] [--tree .]        what is left to convert, by build system, as TSV
    portgen.py gen  ORIGIN... [--ports DIR] [--tree .] [--dry-run]    create pkgs/<category>/<name>/{BUILD.bazel,SOURCE.json,src,patches}
    portgen.py show ORIGIN [--ports DIR]                              what the generator read from the port, without writing anything

The port's Makefile is read, not run (no make): plain assignments only, `.if` and `.for` blocks are skipped and counted, the common
variable modifiers (:tl :tu :S/x/y/) are expanded, and what cannot be expanded is reported, never guessed.  The distfile comes from
the upstream URL when it can be derived (GitHub) or from the FreeBSD distfile cache by file name, and its SHA-256 must equal the
port's distinfo.  `srcref import` (build/fetch/srcref.cc) unpacks it, applies files/patch-* and records SOURCE.json.  The recipe is chosen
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
import shlex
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


# Packages that must stay old-style wrappers for now because the legacy port machinery depends on their :pkg target.
NOT_NATIVE = {"devel/gmake": "build/ports/toolchain.bzl names //pkgs/devel/gmake:pkg as the build tool of every make-based port wrapper"}


class Makefile:
    """The plain assignments of a port Makefile, in order, with conditional blocks left out."""

    ASSIGN = re.compile(r"^([A-Za-z0-9_.]+?)\s*([+?:!]?=)\s*(.*)$")

    def __init__(self, text):
        self.vars, self.skipped, self.unresolved = {}, 0, set()
        self.hooks = sorted(set(re.findall(r"^((?:pre|post|do)-(?:patch|configure|build|install|extract)(?:-[A-Za-z0-9_]+)*):", text, flags=re.M)))
        self.targets, current = {}, None
        text = text.replace("\\\n", " ")
        depth = 0
        for raw in text.splitlines():
            tm = re.match(r"^((?:pre|post|do)-[A-Za-z0-9_-]+):\s*$", raw)
            if tm:
                current = tm.group(1)
                self.targets[current] = []
                continue
            if current and (raw.startswith("\t") or not raw.strip()):
                if raw.strip():
                    self.targets[current].append(raw.strip())
                continue
            if current and re.match(r"^\.\s*(for|endfor|if|endif|else|elif)\b", raw):
                self.targets[current].append(raw.strip())   # kept so the translator can refuse it, not silently truncate the hook
                continue
            if current and not raw.startswith("\t"):
                current = None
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
                elif mod == "R":
                    v = v.rsplit(".", 1)[0] if "." in os.path.basename(v) else v
                elif mod == "E":
                    v = v.rsplit(".", 1)[1] if "." in os.path.basename(v) else ""
                elif mod == "H":
                    v = os.path.dirname(v)
                elif mod == "T":
                    v = os.path.basename(v)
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


TOOLS = {"INSTALL_PROGRAM": "install -s -m 0555", "INSTALL_SCRIPT": "install -m 0555", "INSTALL_DATA": "install -m 0444", "INSTALL_LIB": "install -m 0444",
         "INSTALL_MAN": "install -m 0444", "COPYTREE_SHARE": "cp -R", "COPYTREE_BIN": "cp -R", "MKDIR": "mkdir -p", "RM": "rm -f", "RMDIR": "rmdir",
         "LN": "ln -sf", "MV": "mv", "CP": "cp", "CHMOD": "chmod", "TOUCH": "touch", "ECHO_CMD": "echo", "ECHO_MSG": "echo", "SED": "sed", "SH": "sh",
         "FIND": "find", "AWK": "awk", "TR": "tr", "GREP": "grep", "CAT": "cat", "TEST": "test", "TAR": "tar", "TRUE": "true", "STRIP_CMD": "strip",
         "SETENV": "env", "SETENVI": "env", "WRK_ENV": "", "MAKE_ENV": "", "CONFIGURE_ENV": "", "GMAKE": '"$GM"', "MAKE_CMD": '"$GM"', "MAKE": '"$GM"',
         "REINPLACE_CMD": "sed -i ''", "CC": "cc", "CXX": "c++", "MAKE_JOBS_NUMBER": "${JOBS:-4}", "WRKSRC": ".", "WRKDIR": "$W", "STAGEDIR": "$OUT",
         "PREFIX": "/usr", "LOCALBASE": "/usr", "MANPREFIX": "/usr/share", "MAN1PREFIX": "/usr/share", "BINDIR": "/usr/bin"}


def translate_hook(port, lines, system="make"):
    """Shell for the lines of a port hook, or (None, reason) when one of them is beyond the small set of idioms understood."""
    out = []
    mk = port.mk
    names = {"DATADIR": "/usr/share/" + port.name, "DOCSDIR": "/usr/share/doc/" + port.name, "EXAMPLESDIR": "/usr/share/examples/" + port.name,
             "ETCDIR": "/usr/etc/" + port.name, "WWWDIR": "/usr/share/" + port.name, "MAKE_ARGS": " ".join(port.args("MAKE_ARGS")),
             "BUILD_WRKSRC": '"$W/b"' if system in ("cmake", "meson") else ".", "CONFIGURE_WRKSRC": '"$W/b"' if system in ("cmake", "meson") else ".",
             "INSTALL_WRKSRC": '"$W/b"' if system in ("cmake", "meson") else ".", "BUILD_WRKDIR": '"$W/b"',
             "FONTSDIR": "/usr/share/fonts/" + (mk.get("FONTNAME") or port.name), "FONTNAME": mk.get("FONTNAME") or port.name,
             "CFLAGS": "${CFLAGS:-}", "CXXFLAGS": "${CXXFLAGS:-}", "LDFLAGS": "${LDFLAGS:-}", "CPPFLAGS": "${CPPFLAGS:-}"}
    # a simple (not nested) ".for x in LIST ... .endfor" is unrolled over the words of LIST
    flat, i = [], 0
    while i < len(lines):
        fm = re.match(r"^\.for\s+(\w+)\s+in\s+(.*)$", lines[i])
        if fm:
            j = i + 1
            while j < len(lines) and not lines[j].startswith(".endfor"):
                j += 1
            body = lines[i + 1:j]
            if j >= len(lines) or any(re.match(r"^\.(for|if)", b) for b in body):
                return None, "control flow in a hook"
            items = mk.expand(fm.group(2)).split()
            for it in items:
                flat += [re.sub(r"\$\{%s\}" % fm.group(1), it, b) for b in body]
            i = j + 1
            continue
        flat.append(lines[i])
        i += 1
    lines = flat
    for line in lines:
        if re.match(r"^\.(for|if|endfor|endif|else|include)", line):
            return None, "control flow in a hook"
        line = re.sub(r"^[@+-]+\s*", "", line)
        def sub(m):
            n = m.group(1)
            if n in names:
                return names[n]
            if n in TOOLS:
                return TOOLS[n]
            v = mk.vars.get(n)
            if v is not None and "${" not in v:
                return v
            raise KeyError(n)
        line = re.sub(r"\$\{([A-Za-z0-9_]+):([^}]*)\}", lambda m: mk.expand(m.group(0)) if m.group(1) in mk.vars or m.group(1) == "PORTVERSION" else m.group(0), line)
        try:
            line = re.sub(r"\$\{([A-Za-z0-9_]+)\}", sub, line)
        except KeyError as e:
            return None, "unknown ${%s} in a hook" % e.args[0]
        if re.search(r"\b(python|python3|perl|ruby|gem|pip)\b", line):
            return None, "an interpreter other than sh in a hook"
        line = line.replace("$(DESTDIR)", "$OUT")
        out.append("( %s\n)" % line)   # a make recipe line is its own shell: a cd must not leak into the next line
    return "\n".join(out), ""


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
    for opt in dict.fromkeys(mk.words("OPTIONS_DEFINE") + mk.words("OPTIONS_DEFAULT")):   # each option once, in order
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
        elif kind == "configure":
            out += [("--enable-%s" if state else "--disable-%s") % x for x in mk.words(opt + "_CONFIGURE_ENABLE")]
            out += [("--with-%s" if state else "--without-%s") % x for x in mk.words(opt + "_CONFIGURE_WITH")]
            out += mk.words(opt + ("_CONFIGURE_ON" if state else "_CONFIGURE_OFF"))
        if kind == "make":
            out += mk.words(opt + ("_MAKE_ARGS" if state else "_MAKE_ARGS_OFF"))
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
        text = self.clean(self.mk.get(var))
        try:
            return shlex.split(text)   # quoted values stay one word
        except ValueError:
            return text.split()

    def clean(self, a):
        return a.replace("${PREFIX}", "/usr").replace("${LOCALBASE}", "/usr").replace("/usr/local", "/usr")

    # -- hooks ---------------------------------------------------------------------------------------------------------------------
    def hook_shell(self, system=None):
        """({phase: shell}, [problems]): the port's pre-/post-/do- hooks translated, with the hooks of options that are on by default
        (post-install-DOCS-on) appended to their phase and those of options that are off (or arch-specific ones) left out."""
        system = system or self.build_system()[0]
        if getattr(self, "_hooks", None) is not None and self._hooks_system == system:
            return self._hooks
        out, problems = {}, []
        on = set(self.on)
        for name, lines in self.mk.targets.items():
            m = re.match(r"^((?:pre|post|do)-[a-z]+)(?:-([A-Z0-9_]+)-(on|off))?$", name)
            if not m:
                continue   # an arch- or OS-specific hook
            phase, opt, state = m.groups()
            if opt and ((opt in on) != (state == "on")):
                continue
            if phase.endswith("-test"):
                continue   # the ports' own test suites are not run here
            if phase not in ("pre-patch", "post-patch", "pre-configure", "do-configure", "post-configure", "pre-build", "do-build", "post-build",
                             "pre-install", "do-install", "post-install", "do-extract", "post-extract", "pre-extract"):
                problems.append("unknown hook " + name)
                continue
            if phase in ("do-extract", "pre-extract", "post-extract", "pre-patch"):
                problems.append("hook " + name + " changes the source before the tree is unpacked")
                continue
            sh, why = translate_hook(self, lines, system)
            if sh is None:
                problems.append("%s: %s" % (name, why))
            elif sh:
                out[phase] = (out.get(phase, "") + "\n" + sh).strip()
        self._hooks, self._hooks_system = (out, problems), system
        return self._hooks

    # -- the recipe --------------------------------------------------------------------------------------------------------------
    def recipe(self, system, dest, links=()):
        mk = self.mk
        hooks, _ = self.hook_shell(system)
        W = ['set -eu', 'PATH="$PATH:/usr/local/bin"; export PATH', 'OUT="$(cd "$STAGE_OUT" && pwd)"',
             'W="$(mktemp -d "${TMPDIR:-/tmp}/%s-build.XXXXXX")"' % self.name, 'trap \'rm -rf "$W"\' EXIT', 'export TMPDIR="$W"',
             '. build/rules/dep_env.sh', 'cp -RL %s/src "$W/src"' % dest, 'chmod -R u+w "$W/src"', 'cd "$W/src"',
             'GM=gmake', 'command -v "$GM" >/dev/null 2>&1 || GM=/usr/local/bin/gmake']
        W.append('mkdir -p "$W/pc"')   # base libraries have no .pc in the private pkg-config directory; describe them
        W.append("printf 'Name: zlib\\nDescription: zlib in base\\nVersion: 1.3.1\\nLibs: -lz\\n' > \"$W/pc/zlib.pc\"")
        for n, lib in (("libzstd", "zstd"), ("liblzma", "lzma"), ("libusb-1.0", "usb")):
            W.append("printf 'Name: %s\\nDescription: in base\\nVersion: 1.0\\nLibs: -l%s\\n' > \"$W/pc/%s.pc\"" % (n, lib, n))
        if "ssl" in self.uses:
            for n in ("openssl", "libssl", "libcrypto"):
                W.append("printf 'Name: %s\\nDescription: OpenSSL in base\\nVersion: 3.0.0\\nLibs: -lssl -lcrypto\\n' > \"$W/pc/%s.pc\"" % (n, n))
        W.append('PKG_CONFIG_PATH="$W/pc${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"; export PKG_CONFIG_PATH')
        aliases = [a.split("=", 1) for a in mk.words("BINARY_ALIAS") if "=" in a]
        if aliases:   # the port wants a command by another name (gcc=${CC}): a private bin directory with the aliases
            W.append('mkdir -p "$W/alias"')
            for name, target in aliases:
                W.append('ln -s "$(command -v %s)" "$W/alias/%s"' % ({"${CC}": "cc", "${CXX}": "c++"}.get(target, target), name))
            W.append('PATH="$W/alias:$PATH"; export PATH')
        for path, target in links:   # symlinks that loop or point at directories were dropped from the tree (Bazel's glob cannot follow them)
            W.append("mkdir -p %s && ln -s %s %s" % (shq(os.path.dirname(path) or "."), shq(target), shq(path)))
        for name in mk.words("SUB_FILES"):
            if name.startswith("pkg-"):
                continue
            src = os.path.join(self.dir, "files", name + ".in")
            if not os.path.exists(src):
                continue
            subs = {"PREFIX": "/usr", "LOCALBASE": "/usr", "DATADIR": "/usr/share/" + self.name, "DOCSDIR": "/usr/share/doc/" + self.name,
                    "EXAMPLESDIR": "/usr/share/examples/" + self.name, "ETCDIR": "/usr/etc/" + self.name, "PORTNAME": self.name,
                    "PORTVERSION": mk.get("PORTVERSION") or mk.get("DISTVERSION"), "WWWDIR": "/usr/share/" + self.name}
            for kv in self.args("SUB_LIST"):
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    subs[k] = self.clean(v)
            body = open(src).read()
            for k, v in subs.items():
                body = body.replace("%%" + k + "%%", v)
            W.append("cat > \"$W/%s\" <<'PORTGEN_EOF'\n%sPORTGEN_EOF" % (name, body if body.endswith("\n") else body + "\n"))
        env = []
        for w in self.args("CONFIGURE_ENV") + self.args("MAKE_ENV"):
            if "=" in w and "$" not in w:
                k, v = w.split("=", 1)
                env.append("%s=%s" % (k, shq(v)))
        for k in ("CFLAGS", "CXXFLAGS", "LDFLAGS", "CPPFLAGS"):
            v = self.clean(mk.get(k))
            if v and "$" not in v:
                W.append('export %s="${%s:-} %s"' % (k, k, v))
        if True:
            W.append('mkdir -p "$OUT/usr/bin" "$OUT/usr/sbin" "$OUT/usr/lib" "$OUT/usr/libexec" "$OUT/usr/include" "$OUT/usr/share/man/man1" "$OUT/usr/share/man/man3" "$OUT/usr/share/man/man5" "$OUT/usr/share/man/man8" "$OUT/usr/libdata/pkgconfig"')
            W.append('for l in ja ru de fr it; do mkdir -p "$OUT/usr/share/man/$l/man1"; done')
        margs = " ".join(shq(x) for x in self.args("MAKE_ARGS") + [self.clean(a) for a in option_flags(mk, "make")])
        install_target = mk.get("INSTALL_TARGET") or "install"
        no_build = bool(mk.get("NO_BUILD"))

        def step(name, default):
            return [hooks[name]] if name in hooks else default
        W += [hooks[n] for n in ("post-patch", "pre-configure") if n in hooks]
        if system == "cmake":
            extra = (["-DOPENSSL_ROOT_DIR=/usr"] if "ssl" in self.uses else []) + self.args("CMAKE_ARGS") + ["-D%s=ON" % x for x in mk.words("CMAKE_ON")] + ["-D%s=OFF" % x for x in mk.words("CMAKE_OFF")] + option_flags(mk, "cmake")
            W += step("do-configure", ['mkdir "$W/b"', 'cmake -S . -B "$W/b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib %s >cmake.log 2>&1 || { tail -40 cmake.log; exit 1; }' % " ".join(shq(x) for x in extra)])
            W += [hooks[n] for n in ("post-configure", "pre-build") if n in hooks]
            W += step("do-build", [] if no_build else ['cmake --build "$W/b" -j"${JOBS:-4}" >build.log 2>&1 || { tail -40 build.log; exit 1; }'])
            W += [hooks[n] for n in ("post-build", "pre-install") if n in hooks]
            W += step("do-install", ['DESTDIR="$OUT" cmake --install "$W/b" >install.log 2>&1 || { tail -40 install.log; exit 1; }'])
        elif system == "meson":
            extra = self.args("MESON_ARGS") + ["-D%s=true" % x for x in mk.words("MESON_TRUE")] + ["-D%s=false" % x for x in mk.words("MESON_FALSE")] + option_flags(mk, "meson")
            W += step("do-configure", ['meson setup "$W/b" . --prefix=/usr --libdir=lib --buildtype=release --wrap-mode=nodownload %s >meson.log 2>&1 || { tail -40 meson.log; exit 1; }' % " ".join(shq(x) for x in extra)])
            W += [hooks[n] for n in ("post-configure", "pre-build") if n in hooks]
            W += step("do-build", [] if no_build else ['ninja -C "$W/b" -j "${JOBS:-4}" >build.log 2>&1 || { tail -40 build.log; exit 1; }'])
            W += [hooks[n] for n in ("post-build", "pre-install") if n in hooks]
            W += step("do-install", ['DESTDIR="$OUT" meson install -C "$W/b" --no-rebuild >install.log 2>&1 || { tail -40 install.log; exit 1; }'])
        elif system == "gnu_configure":
            extra = self.args("CONFIGURE_ARGS") + [self.clean(a) for a in option_flags(mk, "configure")]
            pre = ["autoreconf -fi >autoreconf.log 2>&1 || { tail -40 autoreconf.log; exit 1; }"] if "autoreconf" in self.uses else \
                ['find . -name aclocal.m4 -exec touch {} +; sleep 1; find . -name configure -exec touch {} +; sleep 1; find . \\( -name Makefile.in -o -name config.h.in -o -name stamp-h.in \\) -exec touch {} +; sleep 1; find . -type f \\( -name "*.[1-8]" -o -name "*.info" \\) -exec touch {} +']
            W.append("export MAKEINFO=true TEXI2DVI=true TEXI2PDF=true")   # documentation tools are not part of the build environment
            W.append('export CFLAGS="${CFLAGS:-} -std=gnu17"')   # old C (K&R declarations, hidden BSD functions) breaks under the default C23 of a current clang
            W += step("do-configure", pre + ['%s./configure --prefix=/usr --mandir=/usr/share/man --infodir=/usr/share/info --disable-static --enable-shared %s >configure.log 2>&1 || { tail -40 configure.log; exit 1; }' % (" ".join(env) + " " if env else "", " ".join(shq(x) for x in extra))])
            W += [hooks[n] for n in ("post-configure", "pre-build") if n in hooks]
            W += step("do-build", [] if no_build else ['"$GM" -j"${JOBS:-4}" MAKEINFO=true TEXI2DVI=true TEXI2PDF=true A2X=true %s %s >make.log 2>&1 || { tail -40 make.log; exit 1; }' % (mk.get("ALL_TARGET"), margs)])
            W += [hooks[n] for n in ("post-build", "pre-install") if n in hooks]
            W += step("do-install", ['"$GM" %s DESTDIR="$OUT" MAKEINFO=true TEXI2DVI=true TEXI2PDF=true A2X=true %s >install.log 2>&1 || { tail -40 install.log; exit 1; }' % (install_target, margs)])
            W.append("find \"$OUT\" -name '*.la' -delete")
        else:  # plain make
            W.append('export CFLAGS="${CFLAGS:-} -std=gnu17"')
            W += step("do-configure", [])
            W += [hooks[n] for n in ("post-configure", "pre-build") if n in hooks]
            W += step("do-build", [] if no_build else ['"$GM" -j"${JOBS:-4}" %s PREFIX=/usr %s >make.log 2>&1 || { tail -40 make.log; exit 1; }' % (mk.get("ALL_TARGET"), margs)])
            W += [hooks[n] for n in ("post-build", "pre-install") if n in hooks]
            W += step("do-install", ['"$GM" %s PREFIX=/usr DESTDIR="$OUT" %s >install.log 2>&1 || { tail -40 install.log; exit 1; }' % (install_target, margs)])
        W += [hooks["post-install"]] if "post-install" in hooks else []
        # a library or program linked against a dependency's stage directory carries that build-tree path in its RUNPATH, which the Nix packager rejects
        # (build/nix/stage.py check_runpaths): remove those entries, keep the others
        W += ['if command -v patchelf >/dev/null 2>&1; then',
              '  find "$OUT" -type f \\( -perm -u+x -o -name "*.so*" \\) | while read -r f; do',
              '    rp="$(patchelf --print-rpath "$f" 2>/dev/null || true)"',
              '    case "$rp" in *bazel-out/*) new="$(printf "%s" "$rp" | tr ":" "\\n" | grep -v "bazel-out/" | paste -sd: - || true)"; chmod u+w "$f"; if [ -n "$new" ]; then patchelf --set-rpath "$new" "$f"; else patchelf --remove-rpath "$f"; fi ;; esac',
              '  done',
              'fi']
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
            if re.search(r"\bport\(\s*name\s*=\s*\"pkg\"", text):   # a not yet converted port: a native package can depend on it (PkgOutputInfo adapter)
                return "//" + c + ":pkg"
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
    # dep_env.sh reads only the roots named in deps, so a dependency's own dependencies (curl's nghttp2) are named here too
    def own_deps(label, depth=0):
        pkg = label[2:].split(":")[0]
        try:
            text = open(os.path.join(tree, pkg, "BUILD.bazel")).read()
        except OSError:
            return []
        m = re.search(r"\n    deps = \[(.*?)\],\n", text, flags=re.S)
        res = re.findall(r'"(//pkgs/[^"]+)"', m.group(1)) if m else []
        return res + ([x for r in res for x in own_deps(r, depth + 1)] if depth < 3 else [])
    def norm(l):   # //pkgs/a/b:b is //pkgs/a/b
        pkg, _, tgt = l.partition(":")
        return pkg if tgt in ("", os.path.basename(pkg)) else l
    deps = [norm(d) for d in deps]
    for d in list(deps):
        for t in own_deps(d):
            if norm(t) not in deps:
                deps.append(norm(t))
    lic = port.mk.get("LICENSE")
    head = "# %s %s, unpacked in src/ (SOURCE.json), built with the recipe below against the dependency roots, staged under /usr.\n" % (port.name, port.version)
    head += "# Generated by tools/portgen/portgen.py from the port %s (%s); a first draft that the farm build confirms or fixes.\n" % (port.origin, system)
    hs, _ = port.hook_shell()
    if hs:
        head += "# Port hooks carried into the recipe: %s\n" % " ".join(sorted(hs))
    if missing:
        head += "# Dependencies not in the monorepo yet (the host provides them for now): %s\n" % " ".join(missing)
    pn = os.path.basename(dest)   # the label is //pkgs/<category>/<dir>, so the target is named after the directory
    out = head + 'load("//build/nix:defs.bzl", "nix_pkg")\nload("//build/rules:pkg.bzl", "upstream_build")\n\npackage(default_visibility = ["//visibility:public"])\n\nupstream_build(\n'
    out += '    name = %s,\n    aliases = [%s],\n    build_system = %s,\n' % (json.dumps(pn), json.dumps(port.name if port.name != pn else pn), json.dumps(system))
    out += '    cmd = """\n%s\n""",\n' % port.recipe(system, dest, links).replace('\\', '\\\\')
    out += '    origin = %s,\n    owner = %s,\n    pname = %s,\n' % (json.dumps(port.origin), json.dumps(pn), json.dumps(pn))
    out += '    srcs = glob(["src/**"]) + ["//build/rules:dep_env.sh"],\n    stratum = "app",\n    version = %s,\n' % json.dumps(port.version)
    if deps:
        out += '    deps = [%s],\n' % ", ".join(json.dumps(d) for d in deps)
    out += ')\n'
    # The Nix package of this component: Bazel emits it from the staged tree (build/nix/defs.bzl).
    out += '\nnix_pkg(\n    name = %s,\n    pkg = ":%s",\n)\n' % (json.dumps(pn + "_nix"), pn)
    return out, deps, missing


def srcref_cmd():
    """The srcref tool (build/fetch/srcref.cc, C++): $SRCREF, a built binary, or `bazel run` of the target."""
    return [os.environ["SRCREF"]] if os.environ.get("SRCREF") else ["bazel", "run", "//build/fetch:srcref", "--"]


def fetch(name, sha, url, distdir):
    path = os.path.join(distdir, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)   # a DIST_SUBDIR makes the name "subdir/file"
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
    if origin in NOT_NATIVE:
        return {"origin": origin, "status": "manual", "reason": NOT_NATIVE[origin]}
    port = Port(origin, args.ports)
    system, why = port.build_system()
    if getattr(args, "system", None):
        system = args.system
    if system == "manual":
        return {"origin": origin, "status": "manual", "reason": why}
    _, problems = port.hook_shell()
    if problems:
        return {"origin": origin, "status": "manual", "reason": problems[0][:120]}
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
    if getattr(args, "deps", False) and missing and not args.dry_run:
        seen = getattr(args, "_seen", set())
        args._seen = seen | {origin}
        for m in missing:
            if m in manifest and m not in args._seen and manifest[m]["disposition"] == "unpack_super_source":
                sub = convert(m, args, manifest)
                print(json.dumps(sub))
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
    cmd = srcref_cmd() + ["import", "--dest", dest, "--url", url, "--sha256", df[1], "--from-file", path,
           "--version", port.version, "--license", port.mk.get("LICENSE"), "--origin", origin]
    for p in port.patches:
        cmd += ["--patch", p]
    os.makedirs(full, exist_ok=True)
    p = subprocess.run(cmd, cwd=args.tree, capture_output=True, text=True)
    if p.returncode != 0:
        return {"origin": origin, "status": "failed", "reason": (p.stderr or p.stdout).strip()[-300:]}
    oldb = os.path.join(full, "BUILD.bazel")
    if os.path.exists(oldb) and "port(" in open(oldb).read():   # an old wrapper: its leftovers (distinfo, pkg-plist, ...) go with it
        for leftover in ("distinfo", "pkg-descr", "pkg-plist", "pkg-message", "pkg-install", "pkg-deinstall"):
            if os.path.exists(os.path.join(full, leftover)):
                os.unlink(os.path.join(full, leftover))
        shutil.rmtree(os.path.join(full, "files"), ignore_errors=True)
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
        subprocess.run(srcref_cmd() + ["import", "--normalize", dest], cwd=args.tree, capture_output=True, check=True)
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
    ap.add_argument("--system", choices=["cmake", "meson", "gnu_configure", "make"], help="for gen of one origin: use this build system whatever USES says")
    ap.add_argument("--deps", action="store_true", help="convert the dependencies that are not in the monorepo yet first (those the generator can convert)")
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
