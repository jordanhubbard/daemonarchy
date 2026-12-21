#!/usr/bin/env python3
"""End-to-end test of the 1.7 installer on a virtual disk (INSTALL-001): make a signed set from an installed FreeBSD tree, install
it onto a blank disk image with the real disk commands, and boot the result in QEMU.

    installer-e2e.py mkset   --src / --out DIR           build and sign a set (no root needed)
    installer-e2e.py install --dist DIR --image IMG ...  install onto a blank image (root, FreeBSD: mdconfig, gpart, zpool)
    installer-e2e.py boot    --image IMG --arch A ...    boot the image in QEMU and look for the login banner

The set is built from the machine it runs on, so it is as big as that machine's base system and matches its kernel. The signing
key is a throwaway generated for the run: only the public half is written, and the secret is never stored. This is a bring-up and
test tool, not a release tool: real sets are signed at the release step (SIGN-001) and never by a script like this.
Standard library only."""
import argparse
import base64
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "system", "installer"))

from daemonarchy_install import distlib, ed25519 as ed, mkset, verify  # noqa: E402

ABI_TAG = "e2e"
MASTER = "etc/master.passwd"        # the account database file of the build host


def _unusable_hash():
    """A SHA-512 crypt hash of a random password that is thrown away: the test image has no usable root login."""
    import secrets
    r = subprocess.run(["openssl", "passwd", "-6", "-stdin"], input=secrets.token_hex(32).encode(), stdout=subprocess.PIPE, check=True)
    return r.stdout.decode().strip()



def sign(seed, msg):
    h = ed.H(seed)
    a = int.from_bytes(h[:32], "little") & ((1 << 254) - 8) | (1 << 254)
    pk = ed.encode_point(ed.scalar_base(a))
    r = int.from_bytes(ed.H(h[32:] + msg), "little") % ed.Q
    big_r = ed.encode_point(ed.scalar_base(r))
    k = int.from_bytes(ed.H(big_r + pk + msg), "little") % ed.Q
    return pk, big_r + ((r + k * a) % ed.Q).to_bytes(32, "little")


def _filter_lines(text, keep):
    return "".join(l for l in text.splitlines(True) if keep(l.split(":")))


def specs(src):
    def read(rel):
        with open(os.path.join(src, rel), "r") as f:
            return f.read()
    etc_excl = ["etc/ssh/ssh_host_*", "etc/rc.conf", "etc/rc.conf.local", "etc/fstab", "etc/hostid", "etc/machine-id", "etc/localtime",
                "etc/resolv.conf", "etc/passwd", "etc/pwd.db", "etc/spwd.db", "etc/master.passwd", "etc/group", "etc/nix*",
                "etc/ssl/private*", "etc/hosts.equiv"]
    users = lambda f: len(f) > 2 and (f[2].isdigit() and int(f[2]) < 1000 or f[2] == "65534")
    groups = lambda f: len(f) > 2 and (f[2].isdigit() and int(f[2]) < 1000 or f[2] == "65534")
    skeleton = [("dev", 0o755), ("tmp", 0o1777), ("mnt", 0o755), ("proc", 0o755), ("home", 0o755), ("media", 0o755), ("nix", 0o755),
                ("var", 0o755), ("var/db", 0o755), ("var/empty", 0o555), ("var/log", 0o755), ("var/run", 0o755), ("var/tmp", 0o1777),
                ("var/mail", 0o755), ("var/spool", 0o755), ("var/cron", 0o755), ("var/cron/tabs", 0o700), ("var/at", 0o755),
                ("var/crash", 0o755), ("var/cache", 0o755), ("var/audit", 0o700), ("var/heimdal", 0o700)]
    return [
        {"name": "kernel", "version": "1", "include": ["boot/kernel"], "exclude": ["boot/kernel/*.symbols", "boot/kernel/*.debug"]},
        {"name": "boot-files", "version": "1", "include": ["boot"],
         "exclude": ["boot/kernel*", "boot/modules*", "boot/efi*", "boot/zfs*", "boot/*.old", "boot/loader.conf.local", "boot/entropy"]},
        {"name": "base", "version": "1", "include": ["bin", "sbin", "lib", "libexec", "rescue", "root", "etc", "usr/bin", "usr/sbin",
                                                       "usr/lib", "usr/libexec", "usr/share"],
         "exclude": etc_excl + ["usr/share/man*", "usr/share/doc*", "usr/share/examples*", "usr/share/info*", "usr/share/i18n*",
                                "usr/lib/debug*", "usr/lib/*.a", "root/.ssh*", "root/.history", "root/.cache*", "root/*"],
         "overrides": {MASTER: _filter_lines(read(MASTER), users).encode(),
                       "etc/group": _filter_lines(read("etc/group"), groups).encode()},
         "override_modes": {MASTER: 0o600},
         "dirs": skeleton},
    ]


def _load_mkdist():
    import importlib.util
    spec = importlib.util.spec_from_file_location("mkdist", os.path.join(ROOT, "build", "closure", "mkdist.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def cmd_mkset(a):
    """Build the set of ``profiles/base.manifest.json`` with the manifest-to-set tool (build/closure/mkdist.py).

    Only ``world:members`` can be filled here: three packages made from this machine (kernel, boot files, base) stand for the
    world's members. Every other root of the manifest (Nix, the installer, ports) is not built, so the set is made with
    ``--partial``: mkdist names it ``base-partial`` and reports what is missing. The installer calls it out as PARTIAL."""
    dist = distlib.load()
    mk = _load_mkdist()
    out = os.path.abspath(a.out)
    store_dir = os.path.join(out, "store")
    dist_dir = os.path.join(out, "dist")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    t0 = time.time()
    paths = mkset.make_packages(a.src, specs(a.src), store_dir)
    print("packages: %s (%.0fs)" % (", ".join(os.path.basename(p) for p in paths), time.time() - t0), file=sys.stderr)
    arch = {"x86_64": "amd64", "amd64": "amd64", "aarch64": "aarch64", "arm64": "aarch64"}[os.uname().machine]
    abi = "freebsd-%s-%s" % (os.uname().release.split("-")[0], ABI_TAG)
    refs = {p: "bazel://e2e/%s" % os.path.basename(p).split("-", 1)[1] for p in paths}
    index = {"format": mk.INDEX_FORMAT, "world": sorted(refs.values()),
             "packages": {ref: {"store": p, "requires": []} for p, ref in refs.items()}}
    finder = mk.mf.Finder([os.path.join(ROOT, "profiles")])
    res = mk.make_set(finder, "base", arch, index, dist_dir, abi, partial=True)
    digest = res["set"]
    print("mkdist: set %s manifest %s packages %d missing %d" % (digest, res["manifest"], res["packages"], len(res["missing"])), file=sys.stderr)
    seed = os.urandom(32)                      # throwaway; never written
    pk, _ = sign(seed, b"")
    keyname = "e2e-throwaway-1"
    sm_path = os.path.join(dist_dir, "sets", digest + ".json")
    with open(sm_path) as f:
        sm = json.load(f)
    for d in sm["paths"]:
        mp = os.path.join(dist_dir, "paths", d + ".json")
        with open(mp) as f:
            m = json.load(f)
        fp = dist.fingerprint(m["storePath"], m["narHash"], m["narSize"], m["references"])
        m["signatures"] = ["%s:%s" % (keyname, base64.b64encode(sign(seed, fp.encode())[1]).decode())]
        with open(mp, "wb") as f:
            f.write(dist.canonical(m))
    sm["signatures"] = ["%s:%s" % (keyname, base64.b64encode(sign(seed, (verify.SET_MESSAGE % digest).encode())[1]).decode())]
    with open(sm_path, "wb") as f:
        f.write(dist.canonical(sm))
    # the choice list, written by mkdist as the spec says; the manifest itself is already at dist/manifests/<digest>.json.
    # Nothing signs the manifest: the signed set that names its digest is what makes it trusted.
    with open(os.path.join(dist_dir, "catalog.json"), "w") as f:
        json.dump(mk.catalog(["base:%s:%s:%s" % (arch, digest, res["manifest"])], finder), f, indent=2, sort_keys=True)
    with open(os.path.join(out, "public-key"), "w") as f:
        f.write("%s:%s\n" % (keyname, base64.b64encode(pk).decode()))
    shutil.rmtree(store_dir)
    st = dist.stat_set(digest, [dist_dir])
    print("set %s: %d paths, %d bytes, %d chunks" % (digest, st["paths"], st["narBytes"], st["uniqueChunks"]))
    for name, value in (("set-digest", digest), ("manifest-digest", res["manifest"])):
        with open(os.path.join(out, name), "w") as f:
            f.write(value + "\n")


def run(argv, **kw):
    print("+ " + " ".join(argv), file=sys.stderr)
    return subprocess.run(argv, check=True, **kw)


def cmd_install(a):
    if os.geteuid() != 0:
        sys.exit("install needs root (mdconfig, gpart, zpool)")
    with open(os.path.join(a.dist, "..", "public-key")) as f:
        key = f.read().strip()
    with open(os.path.join(a.dist, "..", "manifest-digest")) as f:
        mdigest = f.read().strip()
    # no profile id: the installer finds the catalog's profile for the manifest (by digest) and fetches the manifest from the source
    cfgd = {"disk": None, "profile": "", "manifest": mdigest, "confirm_erase": None, "hostname": a.hostname, "timezone": "UTC",
            "pool": a.pool, "esp_mib": 512, "swap_mib": 0, "root_password_hash": _unusable_hash(),
            "sources": [os.path.abspath(a.dist)], "trusted_keys": [key], "crash_reporting": {"install_failures": True}}
    mpath = os.path.join(os.path.abspath(a.dist), "manifests", mdigest + ".json")
    with open(mpath, "rb") as f:
        original = f.read()
    if a.tamper:                        # other bytes under the manifest's digest name: the installer must refuse
        with open(mpath, "wb") as f:
            f.write(original.replace(b'"title":"Daemonarchy Base"', b'"title":"Daemonarchy Evil"'))
    image = os.path.abspath(a.image)
    with open(image, "wb") as f:
        f.truncate(a.size_gib << 30)
    md = run(["mdconfig", "-a", "-t", "vnode", "-f", image], stdout=subprocess.PIPE).stdout.decode().strip()
    status = 1
    try:
        cfgd["disk"], cfgd["confirm_erase"] = md, md
        work = os.path.join(os.path.dirname(image), "e2e-work")
        os.makedirs(work, exist_ok=True)
        with open(os.path.join(work, "config.json"), "w") as f:
            json.dump(cfgd, f)
        with open(os.path.join(work, "disks.json"), "w") as f:
            json.dump({"disks": [{"name": md, "size": a.size_gib << 30}]}, f)
        os.makedirs(a.altroot, exist_ok=True)
        env = dict(os.environ, PYTHONPATH=os.path.join(ROOT, "system", "installer"))
        r = subprocess.run([sys.executable, "-m", "daemonarchy_install", "install", "--config", os.path.join(work, "config.json"),
                            "--disks", os.path.join(work, "disks.json"), "--arch", a.arch, "--ram-mib", str(a.ram_mib),
                            "--altroot", a.altroot, "--events", os.path.join(work, "events.log")] + (["--keep-on-failure"] if a.keep else []), env=env)
        status = r.returncode
    finally:
        with open(mpath, "wb") as f:
            f.write(original)
        if status and a.keep:
            print("kept: %s is attached as %s; the target is mounted under %s" % (image, md, a.altroot))
        else:
            if status:                  # a failed install should have undone itself; make sure the md device does not leak
                subprocess.run(["zpool", "export", "-f", a.pool], stderr=subprocess.DEVNULL)
            run(["mdconfig", "-d", "-u", md.replace("md", "")])
    print("install exit status %d; image %s" % (status, image))
    return status


FW = {"amd64": {"bin": "qemu-system-x86_64"}, "aarch64": {"bin": "qemu-system-aarch64"}}


def cmd_boot(a):
    log = os.path.abspath(a.log)
    if os.path.exists(log):
        os.unlink(log)
    if a.arch == "amd64":
        argv = [a.qemu or "qemu-system-x86_64", "-machine", "q35", "-m", str(a.mem), "-smp", "2", "-display", "none", "-monitor", "none",
                "-serial", "file:" + log, "-drive", "if=pflash,format=raw,readonly=on,file=" + a.fw_code,
                "-drive", "if=pflash,format=raw,file=" + a.fw_vars, "-drive", "file=%s,if=virtio,format=raw" % a.image,
                "-netdev", "user,id=n0", "-device", "virtio-net-pci,netdev=n0"]
        argv += ["-accel", a.accel] if a.accel else []
    else:
        argv = [a.qemu or "qemu-system-aarch64", "-machine", "virt,gic-version=3", "-cpu", a.cpu, "-m", str(a.mem), "-smp", "2", "-display", "none",
                "-monitor", "none", "-serial", "file:" + log, "-drive", "if=pflash,format=raw,readonly=on,file=" + a.fw_code,
                "-drive", "if=pflash,format=raw,file=" + a.fw_vars, "-drive", "file=%s,if=virtio,format=raw" % a.image,
                "-netdev", "user,id=n0", "-device", "virtio-net-pci,netdev=n0"]
        argv += ["-accel", a.accel] if a.accel else []
    print("+ " + " ".join(argv), file=sys.stderr)
    p = subprocess.Popen(argv)
    banner = re.compile(r"FreeBSD/%s \(%s\) \(ttyu0\)" % ({"aarch64": "arm64"}.get(a.arch, a.arch), re.escape(a.hostname)))
    ok, text, end = False, "", time.time() + a.timeout
    try:
        while time.time() < end and p.poll() is None:
            time.sleep(2)
            try:
                with open(log, "r", errors="replace") as f:
                    text = f.read()
            except OSError:
                continue
            if banner.search(text) and "login:" in text:
                ok = True
                break
    finally:
        if p.poll() is None:
            p.send_signal(signal.SIGTERM)       # the QEMU this function started, by its pid
            try:
                p.wait(10)
            except subprocess.TimeoutExpired:
                p.kill()
    print("---- serial log tail ----\n" + text[-1500:] + "\n---- end ----")
    print("BOOT %s" % ("OK: login banner for %s seen" % a.hostname if ok else "FAILED: banner not seen within %ds" % a.timeout))
    return 0 if ok else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="verb", required=True)
    m = sub.add_parser("mkset")
    m.add_argument("--src", default="/")
    m.add_argument("--out", required=True)
    i = sub.add_parser("install")
    i.add_argument("--dist", required=True, help="the dist directory made by mkset")
    i.add_argument("--image", required=True)
    i.add_argument("--size-gib", type=int, default=12)
    i.add_argument("--pool", default="e2epool")
    i.add_argument("--hostname", default="e2e-test")
    i.add_argument("--altroot", default="/mnt/e2e")
    i.add_argument("--arch", required=True, choices=["amd64", "aarch64"])
    i.add_argument("--ram-mib", type=int, default=4096)
    i.add_argument("--tamper", action="store_true", help="change the manifest served under its digest: the install must be refused")
    i.add_argument("--keep", action="store_true", help="keep the target mounted and the state on failure, to look at it")
    b = sub.add_parser("boot")
    b.add_argument("--image", required=True)
    b.add_argument("--arch", required=True, choices=["amd64", "aarch64"])
    b.add_argument("--hostname", default="e2e-test")
    b.add_argument("--log", required=True)
    b.add_argument("--timeout", type=int, default=300)
    b.add_argument("--qemu")
    b.add_argument("--fw-code", required=True)
    b.add_argument("--fw-vars", required=True, help="a writable copy of the firmware variable store")
    b.add_argument("--accel")
    b.add_argument("--cpu", default="max")
    b.add_argument("--mem", type=int, default=2048)
    a = ap.parse_args(argv)
    return {"mkset": lambda x: cmd_mkset(x) or 0, "install": cmd_install, "boot": cmd_boot}[a.verb](a)


if __name__ == "__main__":
    sys.exit(main())
