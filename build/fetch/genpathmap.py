#!/usr/bin/env python3
"""Generate build/fetch/freebsd-path-map.json from the member classification and the ports list (MONO-001).

    genpathmap.py --classification docs/roadmap/monorepo-world-member-classification.tsv \\
                  --ports-list PORTS_CHECKOUT/bazel/ports.list --out build/fetch/freebsd-path-map.json

The map is data; this script is how it is produced, so the table is reproducible and a change of policy is a change here.
Design: docs/roadmap/monorepo-import-mechanics.md.  Python 3 standard library only.
"""

import argparse
import csv
import json
import os
import sys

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
    ("usr.sbin/bsdinstall", "the daemonarchy installer replaces bsdinstall"),
    ("kerberos5", "Heimdal: MIT krb5 is the one Kerberos"),
    ("crypto/heimdal", "Heimdal sources"),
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
THIRD_PARTY_ROOTS = ["contrib", "crypto", "sys/contrib", "cddl/contrib"]
# config(8) reads the architecture's Makefile template to make the kernel build directory: the one make file the kernel still needs
KERNEL_CONFIG_TEMPLATES = ["sys/conf/Makefile.amd64", "sys/conf/Makefile.arm64"]
# the arm64 kernel and its modules build the SoC drivers and the interrupt controller of sys/arm, scmi, mailbox and the arm bindings
ARM64_SHARED = ["sys/arm", "sys/dev/firmware/arm", "sys/dev/mailbox/arm", "sys/contrib/device-tree/Bindings/arm", "sys/contrib/device-tree/include/dt-bindings/arm"]

# Everything a classified package does not cover (headers, helper packages, sources).  Longest prefix wins.
SRC_DEFAULTS = [
    ("stand/efi/include", "pkgs/sys/efi/include"),
    ("stand/efi/libefi", "pkgs/sys/efi/libefi"),
    ("sys/compat/linux", "kernel/linuxabi"),
    ("sys/compat/linuxkpi", "kernel/linuxdrv"),
    ("sys/modules", "drivers/native"),
    ("sys", "kernel/core"),
    ("contrib", "third_party"),
    ("crypto", "third_party"),
    ("cddl/contrib", "third_party/opensolaris"),
    ("include", "pkgs/core/include"),
    ("share", "system/share"),
    ("etc", "system/overlay/etc"),
    ("tests", "tests/freebsd"),
    ("tools", "tests/freebsd-tools"),
    ("build", "build"),
    ("sysroot", "build/sysroot"),
    ("toolchain", "build/toolchain"),
    ("nix", "build/nix/world"),
    ("krb5", "pkgs/security/krb5"),
    ("secure", "pkgs/security"),
    ("cddl", "pkgs/storage"),
    ("config", "build/config"),
    ("licenses", "licenses/freebsd"),
    ("COPYRIGHT", "licenses/freebsd/COPYRIGHT"),
]

PORT_DOMAIN = {
    "accessibility": "desktop", "archivers": "libs", "astro": "apps", "audio": "desktop", "benchmarks": "dev",
    "biology": "apps", "cad": "apps", "comms": "net", "converters": "libs", "databases": "storage", "deskutils": "desktop",
    "devel": "dev", "dns": "net", "docs": "apps", "editors": "apps", "emulators": "linux-compat", "filesystems": "storage",
    "finance": "apps", "ftp": "net", "games": "apps", "graphics": "desktop", "irc": "net", "java": "dev", "lang": "dev",
    "mail": "net", "math": "libs", "misc": "apps", "multimedia": "desktop", "net": "net", "net-im": "apps",
    "net-mgmt": "net", "net-p2p": "net", "news": "net", "print": "desktop", "science": "apps", "security": "security",
    "shells": "sys", "sysutils": "sys", "textproc": "libs", "www": "apps", "x11": "desktop", "x11-clocks": "desktop",
    "x11-drivers": "desktop", "x11-fm": "desktop", "x11-fonts": "desktop", "x11-servers": "desktop", "x11-themes": "desktop",
    "x11-toolkits": "desktop", "x11-wm": "desktop", "virtualization": "containers",
    "arabic": "apps", "chinese": "apps", "french": "apps", "german": "apps", "hebrew": "apps", "hungarian": "apps",
    "japanese": "apps", "korean": "apps", "polish": "apps", "portuguese": "apps", "russian": "apps", "ukrainian": "apps",
}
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
    "net/libpcap": "src third_party/libpcap and pkgs/libs/libpcap",
    "net/hostapd": "src pkgs/net/wpa (hostapd, wpa_supplicant)",
    "archivers/gzip": "src pkgs/core/gzip",
    "devel/patch": "src pkgs/core/patch",
    "devel/libcbor": "src third_party/libcbor",
    "textproc/libyaml": "src third_party/libyaml",
    "converters/libiconv": "src pkgs/core/iconv",
}
# Nix table rows (nix/tables) that name an origin with no port in ports.list: explicit, so the Nix glue can fail on any other missing origin.
PORT_NOT_IN_LIST = {"sysutils/bhyve-firmware": "table row without a port in ports.list", "x11-fonts/noto-basic": "table row without a port in ports.list"}
PORT_OVERRIDES = [("graphics/*-kmod", "drivers/linux"), ("*/linux_base-*", "pkgs/linux-compat"), ("*/linux-*", "pkgs/linux-compat")]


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
    a = ap.parse_args(argv)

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
        if new in newpaths and newpaths[new] != pkg:
            sys.exit("collision: %s and %s both map to %s" % (newpaths[new], pkg, new))
        newpaths[new] = pkg
        rules.append({"from_repo": SRC, "from_prefix": pkg + "/", "to_prefix": new + "/"})

    # top-level defaults: strip a legacy install directory from everything a classified package does not cover
    for top in STRIP_FIRST:
        rules.append({"from_repo": SRC, "from_prefix": top + "/", "to_prefix": "pkgs/core/"})
    for pre in STRIP_TWO:
        tgt = "pkgs/security/" if pre.startswith(("secure", "krb5")) else "pkgs/storage/"
        rules.append({"from_repo": SRC, "from_prefix": pre + "/", "to_prefix": tgt})
    # the tests/ directory of each legacy install directory holds that directory's cross-package tests; stripping the
    # directory would make them all land on <domain>/tests, so they keep it in their name
    for d in STRIP_FIRST + STRIP_TWO + ["secure", "cddl"]:
        rules.append({"from_repo": SRC, "from_prefix": d + "/tests/", "to_prefix": "tests/freebsd/legacy/" + d.replace("/", "-") + "/"})
    for frm, to in SRC_DEFAULTS:
        rules.append({"from_repo": SRC, "from_prefix": frm + "/", "to_prefix": to + "/"})
    # keep the source-only generated per-package rules ahead of defaults by length: PathMap sorts by prefix length.

    file_excl = []
    for g in MAKE_GLOBS:
        file_excl.append({"from_repo": SRC, "glob": g, "unless_prefix": THIRD_PARTY_ROOTS + KERNEL_CONFIG_TEMPLATES,
                          "reason": "BSD make files: 1.7 has no make; Bazel BUILD files are the build"})
        file_excl.append({"from_repo": PORTS, "glob": g,
                          "reason": "port Makefiles: the generated BUILD.bazel carries the recipe; 1.7 has no make"})
    for c in ARCH_COMPONENTS:
        # compiler-rt keeps its x86 sources (shared by amd64) in lib/builtins/i386
        # lib/libkvm reads every architecture's minidump format: sys/<arch>/include stays importable for all of them
        keep = ["sys/%s/include" % c] + (["contrib/llvm-project/compiler-rt/lib/builtins/i386"] if c == "i386" else []) + (["lib/libpmc/pmu-events/arch/arm64/arm"] + ARM64_SHARED if c == "arm" else [])  # arm64/arm is a vendor directory
        e = {"from_repo": SRC, "glob": "*/%s/*" % c, "reason": "1.7 targets amd64 and aarch64 only"}
        if keep:
            e["unless_prefix"] = keep
        file_excl.append(e)
        file_excl.append({"from_repo": SRC, "glob": "%s/*" % c, "reason": "1.7 targets amd64 and aarch64 only"})

    # ports: origin category/port -> pkgs/<domain>/<port>; names that collide across categories get the category appended
    origins = []
    with open(a.ports_list, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            origins.append(line.split()[0])
    import fnmatch
    taken, prules = {}, []
    for o in sorted(set(origins)):
        cat, _, port = o.partition("/")
        if cat == "ports-mgmt":
            continue
        if o in PORT_IN_TREE:
            excl.append({"from_repo": PORTS, "prefix": o, "reason": "port not carried: " + PORT_IN_TREE[o]})
            continue
        dom = None
        for g, d in PORT_OVERRIDES:
            if fnmatch.fnmatchcase(o, g):
                dom = d if "/" in d else "pkgs/" + d
        if dom is None:
            if cat not in PORT_DOMAIN:
                sys.exit("no domain for category %s" % cat)
            dom = "pkgs/" + PORT_DOMAIN[cat]
        new = "%s/%s" % (dom, port)
        if new in taken:
            new = "%s/%s-%s" % (dom, port, cat)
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
