#!/usr/bin/env python3
"""Writes the files list of a SOURCE.json (kind "files") for a Rocky Linux RPM set, from a 1.6 port's Makefile lists and distinfo.

    gen_rpm_set.py PORTDIR ARCH [--dist 9.8] > files.json

Reads BIN_DISTNAMES, LIB_DISTNAMES and SHARE_DISTNAMES of PORTDIR/Makefile (and ${x_ver} from Makefile.version), builds the file names as
Mk/Uses/linux.mk does for ARCH (amd64: x86_64 and, as WANT_LINUX32, i686 for the libraries; aarch64: aarch64; shared: noarch), takes each sha256
from PORTDIR/distinfo and finds the repository that holds the file (BaseOS, AppStream or CRB, current mirror or vault) with a HEAD request.
Build-time tool only; nothing it writes is trusted without the sha256.
"""
import json
import re
import sys
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor

ARCHSUF = {"amd64": "x86_64", "aarch64": "aarch64"}


def lists(portdir):
    """BIN_, LIB_ and SHARE_DISTNAMES of a port, with the make variables it uses expanded (and the defaults of Mk/Uses/linux.mk)."""
    v = {}
    for f in ("Makefile.version", "Makefile"):
        try:
            txt = open(portdir + "/" + f).read().replace("\\\n", " ")
        except OSError:
            continue
        for ln in txt.split("\n"):
            m = re.match(r"([A-Za-z0-9_.-]+)\s*([?+]?)=\s*(.*)$", ln)
            if m:
                k, op, val = m.groups()
                v[k] = (v.get(k, "") + " " + val) if op == "+" and k in v else (v.get(k, val) if op == "?" else val)

    def ex(t):
        for _ in range(10):
            n = re.sub(r"\$\{([A-Za-z0-9_.-]+)\}", lambda x: v[x.group(1)] if x.group(1) in v else special(x.group(1)), t)
            if n == t:
                return t
            t = n
        raise SystemExit("unexpanded: " + t)

    def special(k):
        if k == "DISTVERSION":
            return v.get("PORTVERSION", "")
        if k == "DISTVERSIONFULL":
            return v.get("DISTVERSIONPREFIX", "") + v.get("PORTVERSION", "") + v.get("DISTVERSIONSUFFIX", "")
        if k == "DISTNAME":
            return "${PORTNAME}-${DISTVERSIONFULL}"
        raise SystemExit("unknown variable " + k)

    out = {}
    mode = v.get("USE_LINUX_RPM", "yes").strip()
    for k in ("BIN_DISTNAMES", "LIB_DISTNAMES", "SHARE_DISTNAMES"):
        out[k] = ex(v[k]).split() if k in v else []
    if not any(out.values()):
        out[{"noarch": "SHARE_DISTNAMES", "nolib": "BIN_DISTNAMES"}.get(mode, "LIB_DISTNAMES")] = [ex("${DISTNAME}")]
    out["WANT_LINUX32"] = bool(v.get("WANT_LINUX32", "").strip())
    return out


def one(portdir, arch, dist):
    """The files of one architecture: [(name, urls, sha256)]."""
    L = lists(portdir)
    names = []
    if arch == "amd64" and L["WANT_LINUX32"]:
        names += [n + ".i686.rpm" for n in L["LIB_DISTNAMES"]]
    names += [n + "." + ARCHSUF[arch] + ".rpm" for n in L["LIB_DISTNAMES"] + L["BIN_DISTNAMES"]]
    names += [n + ".noarch.rpm" for n in L["SHARE_DISTNAMES"]]
    sums = {}
    for ln in open(portdir + "/distinfo"):
        m = re.match(r"SHA256 \(rocky/./(\S+)\) = (\w{64})", ln)
        if m:
            sums[m.group(1)] = m.group(2)
    base = ["https://dl.rockylinux.org/pub/rocky/%s", "https://dl.rockylinux.org/vault/rocky/%s"]
    return names, sums, base


def old_main():
    portdir, arch = sys.argv[1], sys.argv[2]
    dist = sys.argv[sys.argv.index("--dist") + 1] if "--dist" in sys.argv else "9.8"
    L = lists(portdir)
    names = []
    if arch == "amd64" and L["WANT_LINUX32"]:
        names += [n + ".i686.rpm" for n in L["LIB_DISTNAMES"]]
    names += [n + "." + ARCHSUF[arch] + ".rpm" for n in L["LIB_DISTNAMES"] + L["BIN_DISTNAMES"]]
    names += [n + ".noarch.rpm" for n in L["SHARE_DISTNAMES"]]
    sums = {}
    for ln in open(portdir + "/distinfo"):
        m = re.match(r"SHA256 \(rocky/./(\S+)\) = (\w{64})", ln)
        if m:
            sums[m.group(1)] = m.group(2)
    base = ["https://dl.rockylinux.org/pub/rocky/%s", "https://dl.rockylinux.org/vault/rocky/%s"]

    def find(n):
        sub = "i686" if ".i686." in n else ("x86_64" if arch == "amd64" else "aarch64")
        if ".noarch." in n:
            sub = ARCHSUF[arch]
        urls = []
        for repo in ("BaseOS", "AppStream", "CRB"):
            for b in base:
                u = (b % dist) + "/%s/%s/os/Packages/%s/%s" % (repo, "x86_64" if sub == "i686" else sub, n[0].lower(), n)
                urls.append(u)
        urls.append("https://dl.fedoraproject.org/pub/epel/9/Everything/%s/Packages/%s/%s" % ("x86_64" if sub == "i686" else sub, n[0].lower(), n))  # EPEL9, for ports with MASTER_SITES=EPEL9
        hit = []
        for u in urls:
            for _ in range(3):  # a transient error is not a 404
                try:
                    urllib.request.urlopen(urllib.request.Request(u, method="HEAD"), timeout=30)
                    hit.append(u)
                    break
                except urllib.error.HTTPError as e:
                    if e.code == 404:
                        break
                except OSError:
                    pass
        return n, hit

    with ThreadPoolExecutor(8) as ex:
        res = list(ex.map(find, names))
    files = []
    for n, hit in sorted(res):
        if n not in sums or not hit:
            print("missing", n, n in sums, file=sys.stderr)
            continue
        files.append({"name": "%s/%s" % (n[0].lower(), n), "urls": hit, "sha256": sums[n]})
    return files


def main():
    """gen_rpm_set.py PORTDIR amd64|aarch64|all: with "all" the architecture's files carry "arch" (noarch ones are shared, urls merged)."""
    arch = sys.argv[2]
    if arch != "all":
        json.dump(old_main(), sys.stdout, indent=1)
        return
    merged = {}
    for a in ("amd64", "aarch64"):
        sys.argv[2] = a
        for f in old_main():
            if ".noarch." in f["name"]:
                if f["name"] in merged:
                    merged[f["name"]]["urls"] += [u for u in f["urls"] if u not in merged[f["name"]]["urls"]]
                else:
                    merged[f["name"]] = f
            else:
                merged[f["name"]] = dict(f, arch=a)
    json.dump([merged[k] for k in sorted(merged)], sys.stdout, indent=1)


main()
