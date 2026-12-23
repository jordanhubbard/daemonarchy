#!/usr/bin/env python3
"""Generate build/fetch/freebsd-path-map.json from the member classification and the ports list (MONO-001).

    genpathmap.py --classification docs/roadmap/monorepo-world-member-classification.tsv \\
                  --ports-list PORTS_CHECKOUT/bazel/ports.list --out build/fetch/freebsd-path-map.json

The map is data; this script is how it is produced, so the table is reproducible and a change of policy is a change here.
Design: docs/roadmap/monorepo-import-mechanics.md.  Python 3 standard library only.
"""

import argparse
import csv
import fnmatch
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gentaxonomy  # noqa: E402

SRC, PORTS = "daemonarchy-src", "daemonarchy-ports"

# Source directories whose first path component is a legacy install location and carries no information.
STRIP_FIRST = ["bin", "sbin", "usr.bin", "usr.sbin", "libexec", "lib"]
STRIP_TWO = [
    "secure/lib", "secure/libexec", "secure/usr.bin", "secure/usr.sbin",
    "cddl/lib", "cddl/libexec", "cddl/usr.bin", "cddl/usr.sbin", "cddl/sbin",
]

# Obsolete components stay on the 1.6.x branches only (operator, 2026-12-20; analysis findings 5 to 7).
EXCLUDE_SRC = [
    ("stand", "replaced by intent: no i386/BIOS loaders, the daemonarchy boot path replaces the loader (BOOT-001)", ["stand/efi/include", "stand/efi/libefi"]),
    ("rescue", "replaced by ZFS boot environments"),
    ("release", "1.6 release set builds; 1.7 has //release and //images"),
    ("packages", "pkg(8) package build; 1.7 has no pkg"),
    ("targets", "legacy world target list"),
    ("share/sendmail", "sendmail configuration, left behind with sendmail"),
    ("etc/sendmail", "sendmail configuration, left behind with sendmail"),
    ("share/examples/ipfilter", "ipf family left behind"),
    ("usr.sbin/bsdinstall", "the daemonarchy installer replaces bsdinstall"),
    ("kerberos5", "Heimdal: MIT krb5 is the one Kerberos"),
    ("crypto/heimdal", "Heimdal sources"),
    ("secure/lib/libpkgecc", "libpkgecc is linked only by pkg(8) (usr.sbin/pkg), which 1.7 drops"),
    ("crypto/libecc", "libecc is built only into libpkgecc for pkg(8), which 1.7 drops"),
    ("contrib/sendmail", "sendmail left behind"),
    ("contrib/tcp_wrappers", "tcp_wrappers left behind"),
    ("contrib/telnet", "telnet left behind"),
    ("contrib/ipfilter", "ipf family left behind"),
    ("contrib/unbound", "no native Bazel build in src, the port is the only build (unbound)"),
    ("usr.sbin/unbound", "no native Bazel build in src, the port is the only build (unbound)"),
    ("usr.bin/ftp", "no native Bazel build in src, the port is the only build (tnftp)"),
    ("contrib/tnftp", "no native Bazel build in src, the port is the only build (tnftp)"),
    ("usr.bin/wg", "no native Bazel build in src, the port is the only build (wireguard-tools)"),
    ("usr.sbin/smart", "no native Bazel build in src, the port is the only build (smartmontools)"),
    ("contrib/smart", "no native Bazel build in src, the port is the only build (smartmontools)"),
    ("lib/libsm", "sendmail library, left behind with sendmail"),
    ("lib/libsmdb", "sendmail library, left behind with sendmail"),
    ("lib/libsmutil", "sendmail library, left behind with sendmail"),
    ("lib/libtelnet", "telnet library, left behind with telnet"),
    ("lib/libcom_err", "MIT krb5 provides libcom_err (krb5/util/et); the in-tree copy is left behind"),
    ("usr.bin/compile_et", "MIT krb5 provides compile_et and compile_et_static (krb5/util/et); the in-tree copy is left behind"),
    ("lib/libgssapi", "MIT krb5 provides libgssapi_krb5 (krb5/lib/gssapi); Heimdal is left behind, so the libgssapi shim has nothing to wrap"),
    ("lib/libunbound", "pkgs/dns/unbound (the port) provides libunbound; contrib/unbound is left behind"),
    ("usr.bin/tftp", "built from the tftpd sources; tftpd uses tcp_wrappers and is left behind"),
]
# Repository-root material the monorepo has its own version of (hand-written: AGENTS.md, MODULE.bazel, //:world, docs).
_OWN = "the monorepo has its own; the daemonarchy-src copy stays on main until cutover"
ROOT_NOT_IMPORTED = [(p, _OWN) for p in [
    ".arcconfig", ".arclint", ".bazelignore", ".bazelrc", ".bazelversion", ".clang-format", ".clean_build_epoch",
    ".editorconfig", ".git-blame-ignore-revs", ".gitattributes", ".github", ".gitignore", ".literate", ".mailmap",
    "AGENTS.md", "BUILD.bazel", "CHANGELOG.md", "CONTRIBUTING.md", "LICENSE.daemonarchy", "LOCKS", "MAINTAINERS",
    "MODULE.bazel", "MODULE.bazel.lock", "Makefile", "Makefile.inc1", "Makefile.libcompat", "Makefile.sys.inc",
    "ObsoleteFiles.inc", "PROJECT.md", "README.md", "RELNOTES", "SKILL.md", "UPDATING", "docs", "flavors", "skills",
    "verification", "literate.project.json", "literate.release.json"]]
# Members classified drop-candidate / replace-by-intent by the analysis become exclusions per package.
ARCH_COMPONENTS = ["i386", "arm", "armv7", "powerpc", "powerpc64", "powerpc64le", "riscv"]
MAKE_GLOBS = ["Makefile", "Makefile.*", "*.mk", "Makefile.depend*", "Makefile.inc"]
LEGACY_FALLBACK_MOVED = ["lib/libcompiler_rt", "lib/clang", "lib/libclang_rt", "lib/liblua", "libexec/rtld-elf"]
THIRD_PARTY_ROOTS = ["contrib", "crypto", "sys/contrib", "cddl/contrib"]
# BSD make files that are installed data, not build files: share/examples installs its Makefiles as examples (its BUILD filegroup globs them);
# share/mk and etc/mail are optional components, not default (operator, 2026-12-21: Bazel replaces the bsd.*.mk files; no MTA by default).
MAKE_DATA_ROOTS = ["share/examples"]
# config(8) reads the architecture's Makefile template to make the kernel build directory: the one make file the kernel still needs
KERNEL_CONFIG_TEMPLATES = ["sys/conf/Makefile.amd64", "sys/conf/Makefile.arm64"]
# the arm64 kernel and its modules build the SoC drivers and the interrupt controller of sys/arm, scmi, mailbox and the arm bindings
ARM64_SHARED = ["sys/arm", "sys/dev/firmware/arm", "sys/dev/mailbox/arm", "sys/contrib/device-tree/Bindings/arm", "sys/contrib/device-tree/include/dt-bindings/arm"]

# Everything a classified package does not cover (headers, helper packages, sources).  Longest prefix wins.
SRC_DEFAULTS = [
    ("stand/efi/include", "pkgs/boot/efi/include"),
    ("stand/efi/libefi", "pkgs/boot/efi/libefi"),
    ("sys/compat/linux", "pkgs/kernel/linuxabi"),
    ("sys/compat/linuxkpi", "pkgs/kernel/linuxdrv"),
    ("sys/modules", "pkgs/drivers"),
    ("sys", "pkgs/kernel/core"),
    ("contrib", "third_party"),
    ("crypto", "third_party"),
    ("cddl/contrib", "pkgs/misc/opensolaris"),
    ("include", "pkgs/sysutils/include"),
    ("share", "pkgs/core/share"),
    ("etc", "pkgs/core/etc"),
    ("tools/tools/locale/etc", "pkgs/core/locale-maps"),  # charmaps and widths: build inputs of share/colldef and ctypedef, not tests
    ("tests", "tests/freebsd"),
    ("tools", "tests/freebsd-tools"),
    ("build", "build"),
    ("sysroot", "build/sysroot"),
    ("toolchain", "build/toolchain"),
    ("nix", "build/nix/world"),
    ("krb5", "pkgs/security/krb5"),
    ("secure", "pkgs/security"),
    ("cddl", "pkgs/filesystems"),
    ("config", "build/config"),
    ("licenses", "licenses/freebsd"),
    ("COPYRIGHT", "licenses/freebsd/COPYRIGHT"),
]

# Per-origin overrides: out-of-tree kernel modules are drivers, not packages; Linux base images are Linux compat.
# Ports whose in-tree (src) counterpart wins (monorepo-dedupe-decisions.md): core libraries and tools that core code links.
PORT_IN_TREE = {
    "archivers/libarchive": "in-tree libarchive (core)",
    "archivers/zstd": "in-tree zstd (core compression library)",
    "archivers/liblz4": "in-tree lz4 (core compression library)",
    "archivers/zlib-ng": "in-tree zlib (core compression library)",
    "devel/googletest": "in-tree googletest (test framework)",
    "dns/ldns": "in-tree libldns (libssh links it)",
    # operator 2026-12-20: source wins over ports on conflict (initial 1.7 pass). Ports with a src counterpart already in the monorepo:
    "net/libpcap": "src pkgs/net/libpcap-src and pkgs/net/libpcap",
    "net/hostapd": "src pkgs/net/wpa (hostapd, wpa_supplicant)",
    "archivers/gzip": "src pkgs/archivers/gzip",
    "devel/patch": "src pkgs/devel/patch",
    "devel/libcbor": "src pkgs/security/libcbor",
    "textproc/libyaml": "src pkgs/textproc/libyaml",
    "converters/libiconv": "src pkgs/textproc/iconv",
}
# Nix table rows (nix/tables) that name an origin with no port in ports.list: explicit, so the Nix glue can fail on any other missing origin.
PORT_NOT_IN_LIST = {"sysutils/bhyve-firmware": "table row without a port in ports.list", "x11-fonts/noto-basic": "table row without a port in ports.list"}
# Out-of-tree kernel modules (graphics/*-kmod are GPU drivers: drivers-gpu) when the taxonomy map has no row for them.
PORT_OVERRIDES = [("graphics/*-kmod", "pkgs/drivers-gpu")]
TAXONOMY_MAP = "build/fetch/taxonomy-map.tsv"


class Taxonomy:
    """build/fetch/taxonomy-map.tsv (monorepo-taxonomy.md): where a component of the old layout, and a port, lives as pkgs/<category>/<name>."""

    def __init__(self, path):
        self.comp, self.port, self.base_new = {}, {}, set()
        base = os.path.join(os.path.dirname(os.path.abspath(path)), "taxonomy-base.tsv")
        self.exact, self.globs, self.defaults = gentaxonomy.load_overrides(base) if os.path.exists(base) else ({}, [], {})
        with open(path, encoding="utf-8") as f:
            for r in csv.DictReader(f, delimiter="\t"):
                if not r["new"] or r["kind"] in ("file",):
                    continue
                self.comp[r["current"]] = r["new"]
                if r["kind"] == "base":
                    self.base_new.add(r["new"])
                if r["kind"] in ("port", "port-pending") and r["origin"]:
                    self.port[r["origin"]] = r["new"]

    def place(self, path):
        """A path of the old pkgs/<domain>/<name>[/...] layout at its taxonomy path; any other path unchanged."""
        parts = path.split("/")
        if parts[0] == "pkgs" and len(parts) >= 3 and "/".join(parts[:3]) in self.comp:
            return "/".join([self.comp["/".join(parts[:3])]] + parts[3:])
        if parts[0] == "pkgs" and len(parts) >= 3:  # not in the map (a component not imported yet): the same rules gentaxonomy.py applies
            dom, name = parts[1], parts[2]
            ov = self.exact.get((dom, name)) or self.exact.get(("*", name))
            if ov is None:
                ov = next(((c, w, nn) for sc, g, c, w, nn in self.globs if sc in (dom, "*") and fnmatch.fnmatchcase(name, g)), None)
            if ov is None and dom in self.defaults:
                ov = (self.defaults[dom][0], "", None)
            if ov:
                return "/".join(["pkgs", ov[0], ov[2] or name] + parts[3:])
        return path

    def port_path(self, origin):
        """pkgs/<category>/<port> for a ports origin; a base component that owns the name wins and the port is qualified <port>-<category>."""
        if origin in self.port:
            return self.port[origin]
        cat, _, port = origin.partition("/")
        new = "pkgs/%s/%s" % (cat, port)
        for g, d in PORT_OVERRIDES:
            if fnmatch.fnmatchcase(origin, g):
                new = "%s/%s" % (d, port)
        return "%s-%s" % (new, cat) if new in self.base_new else new


def package_rule(pkg, target):
    """Directory of the new package, from its source directory and the analysis target (pkgs/core, kernel/core...)."""
    for pre in sorted(STRIP_TWO, key=len, reverse=True):
        if pkg == pre:
            return target
        if pkg.startswith(pre + "/"):
            return target + "/" + pkg[len(pre) + 1:]
    top, _, rest = pkg.partition("/")
    if top in STRIP_FIRST:
        return target + ("/" + rest if rest else "")
    if top == "sys":
        return None  # the sys/ prefix rules above already place kernel and module packages
    if top in ("tests", "tools"):
        return None
    return target + "/" + pkg


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--classification", required=True)
    ap.add_argument("--ports-list", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--taxonomy", default=None, help="taxonomy map (default: build/fetch/taxonomy-map.tsv next to this script's repository root)")
    a = ap.parse_args(argv)

    tax = Taxonomy(a.taxonomy or os.path.join(os.path.dirname(os.path.abspath(__file__)), "taxonomy-map.tsv"))
    rules, excl = [], []
    for ent in EXCLUDE_SRC:
        e = {"from_repo": SRC, "prefix": ent[0], "reason": ent[1]}
        if len(ent) > 2:
            e["except"] = ent[2]
        excl.append(e)
    for pre, why in ROOT_NOT_IMPORTED:
        excl.append({"from_repo": SRC, "prefix": pre, "reason": why})
    for o, why in sorted(PORT_NOT_IN_LIST.items()):
        excl.append({"from_repo": PORTS, "prefix": o, "reason": why})
    excl.append({"from_repo": PORTS, "prefix": "ports-mgmt", "reason": "1.7 drops pkg(8) and ports management"})

    with open(a.classification, encoding="utf-8") as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
    pkg_target, dropped = {}, {}
    for r in rows:
        pkg = r["label"][2:].split(":")[0]
        if r["disposition"] in ("drop-candidate", "replace-by-intent"):
            dropped.setdefault(pkg, r["disposition"])
        else:
            pkg_target[pkg] = r["target"].split(" ")[0]
    for pkg in sorted(dropped):
        if pkg not in pkg_target and not any(pkg.startswith(e["prefix"] + "/") or pkg == e["prefix"] for e in excl):
            excl.append({"from_repo": SRC, "prefix": pkg, "reason": "analysis: %s; stays on the 1.6.x branches" % dropped[pkg]})

    newpaths = {}
    for pkg, target in sorted(pkg_target.items()):
        new = package_rule(pkg, target)
        if new is None:
            continue
        new = tax.place(new)  # package_rule spells the old layout (pkgs/<domain>/<name>); the map says where it lives now
        if new in newpaths and newpaths[new] != pkg:
            sys.exit("collision: %s and %s both map to %s" % (newpaths[new], pkg, new))
        newpaths[new] = pkg
        rules.append({"from_repo": SRC, "from_prefix": pkg + "/", "to_prefix": new + "/"})

    # top-level defaults: strip a legacy install directory from everything a classified package does not cover
    for top in STRIP_FIRST:
        rules.append({"from_repo": SRC, "from_prefix": top + "/", "to_prefix": "pkgs/core/"})
    for pre in STRIP_TWO:
        tgt = "pkgs/security/" if pre.startswith(("secure", "krb5")) else "pkgs/filesystems/"
        rules.append({"from_repo": SRC, "from_prefix": pre + "/", "to_prefix": tgt})
    # the tests/ directory of each legacy install directory holds that directory's cross-package tests; stripping the
    # directory would make them all land on <domain>/tests, so they keep it in their name
    for d in STRIP_FIRST + STRIP_TWO + ["secure", "cddl"]:
        rules.append({"from_repo": SRC, "from_prefix": d + "/tests/", "to_prefix": "tests/freebsd/legacy/" + d.replace("/", "-") + "/"})
    for frm, to in SRC_DEFAULTS:
        rules.append({"from_repo": SRC, "from_prefix": frm + "/", "to_prefix": to + "/"})
    # lib/ packages the member classification does not list keep the legacy default (pkgs/core/); the taxonomy moved some of them
    for old in LEGACY_FALLBACK_MOVED:
        rules.append({"from_repo": SRC, "from_prefix": old + "/", "to_prefix": tax.place("pkgs/core/" + old.split("/")[-1]) + "/"})
    # usr.bin/clang/<tool> packages are classified one by one; what is not (usr.bin/clang/toolchain) lands beside them
    rules.append({"from_repo": SRC, "from_prefix": "usr.bin/clang/", "to_prefix": "pkgs/toolchain/clang-dev/"})
    # contrib/<name> and crypto/<name> land where the taxonomy put the vendored snapshot (third_party/<name> before the rename)
    for cur, new in sorted(tax.comp.items()):
        if cur.startswith("third_party/"):
            for root in ("contrib", "crypto"):
                rules.append({"from_repo": SRC, "from_prefix": "%s/%s/" % (root, cur[len("third_party/"):]), "to_prefix": new + "/"})

    file_excl = []
    for g in MAKE_GLOBS:
        file_excl.append({"from_repo": SRC, "glob": g, "unless_prefix": THIRD_PARTY_ROOTS + KERNEL_CONFIG_TEMPLATES + MAKE_DATA_ROOTS,
                          "reason": "BSD make files: 1.7 has no make; Bazel BUILD files are the build"})
        file_excl.append({"from_repo": PORTS, "glob": g,
                          "reason": "port Makefiles: the generated BUILD.bazel carries the recipe; 1.7 has no make"})
    for c in ARCH_COMPONENTS:
        # compiler-rt keeps its x86 sources (shared by amd64) in lib/builtins/i386
        # lib/libkvm reads every architecture's minidump format: sys/<arch>/include stays importable for all of them
        keep = ["sys/%s/include" % c] + (["contrib/llvm-project/compiler-rt/lib/builtins/i386", "cddl/contrib/opensolaris/lib/libdtrace/i386"] if c == "i386" else []) + (["lib/libpmc/pmu-events/arch/arm64/arm"] + ARM64_SHARED if c == "arm" else [])  # arm64/arm is a vendor directory
        e = {"from_repo": SRC, "glob": "*/%s/*" % c, "reason": "1.7 targets amd64 and aarch64 only"}
        if keep:
            e["unless_prefix"] = keep
        file_excl.append(e)
        file_excl.append({"from_repo": SRC, "glob": "%s/*" % c, "reason": "1.7 targets amd64 and aarch64 only"})

    # ports: origin category/port -> pkgs/<category>/<port> (the taxonomy map decides); names that collide get the category appended
    origins = []
    with open(a.ports_list, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            origins.append(line.split()[0])
    taken, prules = {}, []
    for o in sorted(set(origins)):
        cat, _, port = o.partition("/")
        if cat == "ports-mgmt":
            continue
        if o in PORT_IN_TREE:
            excl.append({"from_repo": PORTS, "prefix": o, "reason": "port not carried: " + PORT_IN_TREE[o]})
            continue
        new = tax.port_path(o)
        if new in taken:
            new = "%s-%s" % (new, cat)
        taken[new] = o
        prules.append({"from_repo": PORTS, "from_prefix": o + "/", "to_prefix": new + "/"})
    prules.append({"from_repo": PORTS, "from_prefix": "bazel/", "to_prefix": "build/ports/"})
    prules.append({"from_repo": PORTS, "from_prefix": "nix/", "to_prefix": "build/nix/ports/"})
    prules.append({"from_repo": PORTS, "from_prefix": "tests/", "to_prefix": "tests/ports/"})

    out = {
        "schema": "daemonarchy/upstream-path-map@2",
        "purpose": "Maps historical daemonarchy-src and daemonarchy-ports paths to unified 1.7 monorepo paths for import, provenance and selective upstream security patch translation. Generated by genpathmap.py; longest from_prefix wins; exclusions win over rules.",
        "imports": [],
        "exclude": excl,
        "file_excludes": file_excl,
        "prefix_rules": rules + prules,
    }
    prev = {}
    if os.path.exists(a.out):
        with open(a.out, encoding="utf-8") as f:
            prev = json.load(f)
        out["imports"] = prev.get("imports", [])
    with open(a.out, "w", encoding="utf-8") as f:
        json.dump(out, f, indent=1)
        f.write("\n")
    print("src rules %d, port rules %d, exclusions %d, file excludes %d" % (len(rules), len(prules), len(excl), len(file_excl)))


if __name__ == "__main__":
    main()
