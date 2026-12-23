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
    ver = {}
    for ln in open(portdir + "/Makefile.version"):
        m = re.match(r"(\S+)_ver=\s*(\S+)", ln)
        if m:
            ver[m.group(1)] = m.group(2)
    txt = open(portdir + "/Makefile").read().replace("\\\n", " ")
    out = {}
    for k in ("BIN_DISTNAMES", "LIB_DISTNAMES", "SHARE_DISTNAMES"):
        m = re.search(r"^%s=\s*(.*)$" % k, txt, re.M)
        out[k] = [re.sub(r"\$\{([^}]+)_ver\}", lambda x: ver[x.group(1)], t) for t in m.group(1).split()]
    return out


def main():
    portdir, arch = sys.argv[1], sys.argv[2]
    dist = sys.argv[sys.argv.index("--dist") + 1] if "--dist" in sys.argv else "9.8"
    L = lists(portdir)
    names = []
    if arch == "amd64":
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
    json.dump(files, sys.stdout, indent=1)


main()
