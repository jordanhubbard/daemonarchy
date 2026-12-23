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
import stat
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "pkgs", "sysutils", "daemonarchy-install"))

from daemonarchy_install import distlib, ed25519 as ed, mkset, verify  # noqa: E402

ABI_TAG = "e2e"
MASTER = "etc/master.passwd"        # the account database file of the build host


def engine_argv(a, verb):
    """The installer engine's command line for ``verb``: the C++ binary given by --engine."""
    return [os.path.abspath(a.engine), verb]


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


def _master_from_passwd(passwd, keep):
    """The system accounts of the build host as an ``etc/master.passwd`` with locked passwords, made from the world-readable ``etc/passwd``:
    the build host's password database is never read, so no password hash of it goes into a test set."""
    out = []
    for line in passwd.splitlines():
        f = line.split(":")
        if len(f) == 7 and keep(f):
            out.append(":".join([f[0], "*", f[2], f[3], "", "0", "0", f[4], f[5], f[6]]) + "\n")
    return "".join(out)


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
         "overrides": {MASTER: _master_from_passwd(read("etc/passwd"), users).encode(),
                       "etc/group": _filter_lines(read("etc/group"), groups).encode()},
         "override_modes": {MASTER: 0o600},
         "dirs": skeleton},
    ]


def extra_packages(dirs):
    """The store directories of dist_set outputs (``//build/nix/world:cxx_set`` ``store/``): Bazel-built 1.7 packages laid over the host-made base."""
    out = []
    for d in dirs or []:
        for name in sorted(os.listdir(d)):
            p = os.path.join(d, name)
            if os.path.isfile(os.path.join(p, "nix-support", "install-manifest")):
                out.append(os.path.abspath(p))
    return out


def expected_files(extra):
    """[(dest, real mode)] of the regular files the extra packages install, from their install manifests."""
    rows = []
    for p in extra:
        with open(os.path.join(p, "nix-support", "install-manifest")) as f:
            for line in f:
                t = line.split()
                if len(t) == 4 and t[0] == "f":
                    rows.append((t[3], int(t[2], 8)))
    return sorted(rows)


def _load_mkdist():
    import importlib.util
    spec = importlib.util.spec_from_file_location("mkdist", os.path.join(ROOT, "build", "closure", "mkdist.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _sign_set(dist, dist_dir, digest, seed, keyname):
    """Sign every path of the set and the set itself with the throwaway key (what a release step would do with a real one)."""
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
    extra = extra_packages(a.extra_store)
    print("packages: %s (%.0fs)" % (", ".join(os.path.basename(p) for p in paths), time.time() - t0), file=sys.stderr)
    arch = {"x86_64": "amd64", "amd64": "amd64", "aarch64": "aarch64", "arm64": "aarch64"}[os.uname().machine]
    abi = "freebsd-%s-%s" % (os.uname().release.split("-")[0], ABI_TAG)
    refs = {p: "bazel://e2e/%s" % os.path.basename(p).split("-", 1)[1] for p in paths}
    refs.update({p: "bazel://extra/%s" % os.path.basename(p).split("-", 1)[1] for p in extra})     # packages built by Bazel (dist_set's store)
    index = {"format": mk.INDEX_FORMAT, "world": sorted(refs.values()),
             "packages": {ref: {"store": p, "requires": []} for p, ref in refs.items()}}
    finder = mk.mf.Finder([os.path.join(ROOT, "profiles")])
    res = mk.make_set(finder, "base", arch, index, dist_dir, abi, partial=True)
    digest = res["set"]
    print("mkdist: set %s manifest %s packages %d missing %d" % (digest, res["manifest"], res["packages"], len(res["missing"])), file=sys.stderr)
    seed = os.urandom(32)                      # throwaway; never written
    pk, _ = sign(seed, b"")
    keyname = "e2e-throwaway-1"
    _sign_set(dist, dist_dir, digest, seed, keyname)
    # a small monorepo as its own signed set: the real taxonomy map (the installer generates the compatibility links from it) and a README
    tree = os.path.join(out, "monotree")
    if a.monorepo:      # the real repository (checkout and .git) as the source set: a real-size set instead of the two small files
        shutil.copytree(a.monorepo, os.path.join(tree, "usr", "src"), symlinks=True)
    else:
        for rel in ("build/fetch/taxonomy-map.tsv",):
            os.makedirs(os.path.dirname(os.path.join(tree, "usr", "src", rel)), exist_ok=True)
            shutil.copy(os.path.join(ROOT, rel), os.path.join(tree, "usr", "src", rel))
        with open(os.path.join(tree, "usr", "src", "README"), "w") as f:
            f.write("end-to-end test monorepo\n")
    # the set carries a real .git with README and the map committed, so the installed tree is a checkout and `git status` can be checked
    gitenv = dict(os.environ, GIT_AUTHOR_NAME="e2e", GIT_AUTHOR_EMAIL="e2e@example.invalid", GIT_COMMITTER_NAME="e2e", GIT_COMMITTER_EMAIL="e2e@example.invalid",
                  GIT_CONFIG_GLOBAL="/dev/null", GIT_CONFIG_SYSTEM="/dev/null")
    srcdir = os.path.join(tree, "usr", "src")
    for argv in (() if a.monorepo else (["init", "-q"], ["add", "-A"], ["commit", "-q", "-m", "e2e monorepo"])):
        subprocess.run(["git", "-C", srcdir] + argv, env=gitenv, check=True)
    mono = mkset.make_package(tree, {"name": "monorepo-src", "version": "1", "include": ["usr"], "dirs": []}, store_dir)
    sdigest = dist.pack(dist.ChunkStore(dist_dir, dist.Zstd()), [mono], "monorepo-src", "1.7.0-test", abi=abi, stratum="source")
    _sign_set(dist, dist_dir, sdigest, seed, keyname)
    # the choice list, written by mkdist as the spec says; the manifest itself is already at dist/manifests/<digest>.json.
    # Nothing signs the manifest: the signed set that names its digest is what makes it trusted.
    with open(os.path.join(dist_dir, "catalog.json"), "w") as f:
        json.dump(mk.catalog(["base:%s:%s:%s" % (arch, digest, res["manifest"])], finder), f, indent=2, sort_keys=True)
    with open(os.path.join(out, "public-key"), "w") as f:
        f.write("%s:%s\n" % (keyname, base64.b64encode(pk).decode()))
    shutil.rmtree(store_dir)
    st = dist.stat_set(digest, [dist_dir])
    print("set %s: %d paths, %d bytes, %d chunks" % (digest, st["paths"], st["narBytes"], st["uniqueChunks"]))
    with open(os.path.join(out, "extra-files.json"), "w") as f:       # what the Bazel-built packages must put on the target (checked by install --check)
        json.dump(expected_files(extra), f)
    for name, value in (("set-digest", digest), ("manifest-digest", res["manifest"]), ("source-set-digest", sdigest)):
        with open(os.path.join(out, name), "w") as f:
            f.write(value + "\n")


def run(argv, **kw):
    print("+ " + " ".join(argv), file=sys.stderr)
    return subprocess.run(argv, check=True, **kw)


def count_steps(events):
    try:
        with open(events) as f:
            return sum(1 for line in f if line.startswith("@@step "))
    except OSError:
        return 0


def job_client(a, args, rollback=False):
    return [os.path.abspath(a.engine), "job", "install", "--job", a.job, "--endpoint", a.farmd] + (["--rollback"] if rollback else []) + ["--"] + args


def install_as_job(a, work, args):
    """The install as a farmd job (docs/roadmap/nix-installer.md, "Installs as farmd jobs"). With --cancel-after-steps N the job client
    is interrupted once N steps have started: that must cancel the job (exit 3, the journal kept); the same command then continues it
    (--resume) and must finish with exit 0. The journal lives in the work directory so that the job's own /tmp is not the only copy."""
    events = os.path.join(work, "events.log")
    args = args + ["--state", os.path.join(work, "state.json")]
    for stale in (events, os.path.join(work, "state.json")):
        if os.path.exists(stale):
            os.unlink(stale)
    if a.cancel_after_steps:
        p = subprocess.Popen(job_client(a, args))
        deadline = time.time() + 1800
        while p.poll() is None and count_steps(events) < a.cancel_after_steps and time.time() < deadline:
            time.sleep(0.2)
        if p.poll() is None:
            print("cancelling the job after %d steps (Ctrl-C to the client)" % count_steps(events), file=sys.stderr)
            p.send_signal(signal.SIGINT)
            rc = p.wait()
            print("the cancelled attempt exited with status %d (want 3)" % rc, file=sys.stderr)
            if rc != 3:
                return 1
        else:
            print("the job ended (status %s) before the cancel point: nothing was cancelled" % p.returncode, file=sys.stderr)
            return 1
        print("continuing the same job (resume)", file=sys.stderr)
    return subprocess.run(job_client(a, args)).returncode


def cmd_sign(a):
    """Make e2e media from a set that Bazel built (``//build/nix/world:base_set`` or ``desktop_set``: ``dist/`` and ``store/``): copy the
    dist, sign the set and its paths with a throwaway key (the real release step signs with the real key and never here), write the choice
    list and the files install --check looks for. The result has the layout install wants: OUT/dist, OUT/public-key, OUT/manifest-digest,
    OUT/extra-files.json. The set carries no source set: install it without --source."""
    dist = distlib.load()
    mk = _load_mkdist()
    out = os.path.abspath(a.out)
    dist_dir = os.path.join(out, "dist")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    shutil.copytree(a.dist, dist_dir, symlinks=True)
    os.chmod(dist_dir, 0o755)
    for root, dirs, files in os.walk(dist_dir):     # Bazel outputs are read-only
        for n in dirs + files:
            os.chmod(os.path.join(root, n), 0o755 if n in dirs else 0o644)
    sets = []
    for n in os.listdir(os.path.join(dist_dir, "sets")):
        with open(os.path.join(dist_dir, "sets", n)) as f:
            sm = json.load(f)
        if sm.get("manifest", {}).get("name") == a.manifest:
            sets.append((n[:-5], sm))
    if len(sets) != 1:
        sys.exit("expected one set made from the %s manifest in %s, found %d" % (a.manifest, a.dist, len(sets)))
    digest, sm = sets[0]
    mdigest = sm["manifest"]["digest"]
    seed = os.urandom(32)
    pk, _ = sign(seed, b"")
    keyname = "e2e-throwaway-1"
    _sign_set(dist, dist_dir, digest, seed, keyname)
    arch = {"x86_64": "amd64", "amd64": "amd64", "aarch64": "aarch64", "arm64": "aarch64"}.get(a.arch, a.arch)
    finder = mk.mf.Finder([os.path.join(ROOT, "profiles")])
    with open(os.path.join(dist_dir, "catalog.json"), "w") as f:
        json.dump(mk.catalog(["%s:%s:%s:%s" % (a.manifest, arch, digest, mdigest)], finder), f, indent=2, sort_keys=True)
    with open(os.path.join(out, "public-key"), "w") as f:
        f.write("%s:%s\n" % (keyname, base64.b64encode(pk).decode()))
    rows = expected_files(extra_packages([a.store])) if a.store else []
    with open(os.path.join(out, "extra-files.json"), "w") as f:
        json.dump(rows, f)
    for name, value in (("set-digest", digest), ("manifest-digest", mdigest)):
        with open(os.path.join(out, name), "w") as f:
            f.write(value + "\n")
    st = dist.stat_set(digest, [dist_dir])
    print("set %s (%s): %d paths, %d bytes, %d chunks; %d files to check" % (digest, sm["name"], st["paths"], st["narBytes"], st["uniqueChunks"], len(rows)))
    return 0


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
    if a.source == "set":              # the monorepo on its own dataset, from the signed source set made by mkset
        with open(os.path.join(a.dist, "..", "source-set-digest")) as f:
            cfgd["source"], cfgd["source_set"] = "set", f.read().strip()
    elif a.source == "git":            # a shallow clone over https; not signature-checked
        cfgd["source"], cfgd["source_git"] = "git", a.git_url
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
        args = ["--config", os.path.join(work, "config.json"),
                "--disks", os.path.join(work, "disks.json"), "--arch", a.arch, "--ram-mib", str(a.ram_mib),
                "--altroot", a.altroot, "--events", os.path.join(work, "events.log")] + (["--keep-on-failure"] if a.keep else [])
        if a.farmd:
            status = install_as_job(a, work, args)
        else:
            status = subprocess.run(engine_argv(a, "install") + args).returncode
        if status == 0 and a.check:
            status = check_install(a, md)
        if status == 0 and a.host_loader:
            status = place_host_loader(a)
        if status == 0 and a.firstboot_script:
            status = place_firstboot(a)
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


HOST_LOADER_FILES = ("boot/lua", "boot/defaults", "boot/device.hints")


def place_host_loader(a):
    """TEST IMAGE ONLY: copy the host's own loader support files (boot/lua, boot/defaults, boot/device.hints) into the installed system's /boot.

    //:world has no boot loader yet (BOOT-001). The installer already puts the host's /boot/loader.efi on the ESP as the interim loader
    (`INTERIM`), and that loader reads /boot/lua/loader.lua and /boot/defaults from the root dataset. A boot made this way proves the
    kernel and root of the installed set, NOT the product loader; the receipt says so."""
    import_pool(a)
    try:
        for rel in HOST_LOADER_FILES:
            src = os.path.join("/", rel)
            if not os.path.exists(src):
                print("host loader: %s is missing on this host" % src, file=sys.stderr)
                return 1
            dst = os.path.join(a.altroot, rel)
            if os.path.isdir(src):
                shutil.copytree(src, dst, dirs_exist_ok=True)
            else:
                shutil.copyfile(src, dst)
        print("HOST LOADER (test only): copied %s from this host into the test image; this is not the product loader" % ", ".join(HOST_LOADER_FILES))
        return 0
    finally:
        export_pool(a)


def place_firstboot(a):
    """Put an rc.d script on the target and enable it, so its first boot prints its results on the console (read by ``boot --expect``)."""
    import_pool(a)
    try:
        dest = os.path.join(a.altroot, "etc/rc.d/e2e_firstboot")
        shutil.copyfile(a.firstboot_script, dest)
        os.chmod(dest, 0o555)
        os.makedirs(os.path.join(a.altroot, "etc/rc.conf.d"), exist_ok=True)
        with open(os.path.join(a.altroot, "etc/rc.conf.d/e2e_firstboot"), "w") as f:
            f.write('e2e_firstboot_enable="YES"\n')
        print("first-boot script placed: %s" % dest)
        return 0
    finally:
        export_pool(a)


def sh(argv, check=True):
    print("+ " + " ".join(argv), file=sys.stderr)
    r = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if check and r.returncode:
        raise RuntimeError("%s: %s" % (" ".join(argv), r.stdout.strip()))
    return r.stdout


def import_pool(a):
    """Import the installed pool under the altroot without mounting anything, then mount the boot environment (never ``zfs mount -a``)."""
    sh(["zpool", "import", "-f", "-N", "-R", a.altroot, a.pool])
    sh(["zfs", "mount", "%s/ROOT/default" % a.pool])


def export_pool(a):
    for ds in sh(["zfs", "list", "-H", "-o", "name", "-r", a.pool]).split()[::-1]:
        sh(["zfs", "unmount", ds], check=False)
    sh(["zpool", "export", a.pool])


def git_clean(altroot):
    """The installed /usr/src is a checkout with old-path links inside it: `git status` must show nothing, and the exclude block must list them."""
    src = os.path.join(altroot, "usr/src")
    if not os.path.isdir(os.path.join(src, ".git")):
        print("MISSING usr/src/.git")
        return ["no .git in the installed tree"]
    st = subprocess.run(["git", "-c", "safe.directory=*", "-C", src, "status", "--porcelain", "--untracked-files=all"], stdout=subprocess.PIPE,
                        stderr=subprocess.STDOUT, text=True)
    ex = open(os.path.join(src, ".git/info/exclude")).read()
    print("git status --porcelain: %r (rc %d); exclude block %s" % (st.stdout, st.returncode, "present" if "BEGIN daemonarchy compat links" in ex else "MISSING"))
    bad = []
    if st.returncode or st.stdout.strip():
        bad.append("git status not clean")
    if "BEGIN daemonarchy compat links" not in ex:
        bad.append("exclude block missing")
    return bad


def check_install(a, md):
    """Look inside the installed pool: the monorepo dataset, its content, the generated links, the record. Prints what it saw; fails on a miss."""
    problems = []
    import_pool(a)
    try:
        if a.source != "none":
            sh(["zfs", "mount", "%s/monorepo" % a.pool])
        print(sh(["zfs", "list", "-o", "name,mountpoint,canmount,mounted", "-r", a.pool]))
        want = []
        if a.source != "none":
            want = ["usr/src/build/fetch/taxonomy-map.tsv"] + (["usr/src/README"] if a.source == "set" and not a.real else ["usr/src/README.md"])
            for link in ("usr/ports/security/opendoas", "usr/src/usr.bin/apply"):
                p = os.path.join(a.altroot, link)
                print("%s -> %s" % (link, os.readlink(p) if os.path.islink(p) else "MISSING"))
                if not os.path.islink(p):
                    problems.append(link)
            n = sum(len(f) for _r, _d, f in os.walk(os.path.join(a.altroot, "usr/ports")))
            print("links under usr/ports: %d" % n)
            problems += git_clean(a.altroot)
        problems += check_extra(a)
        for rel in want + ["var/db/daemonarchy/distribution.json"]:
            ok = os.path.isfile(os.path.join(a.altroot, rel))
            print("%s %s" % ("present" if ok else "MISSING", rel))
            if not ok:
                problems.append(rel)
        has = "%s/monorepo" % a.pool in sh(["zfs", "list", "-H", "-o", "name", "-r", a.pool]).split()
        if has != (a.source != "none"):
            problems.append("monorepo dataset presence is %s" % has)
    finally:
        export_pool(a)
    if problems:
        print("CHECK FAILED: %s" % ", ".join(problems), file=sys.stderr)
        return 1
    print("CHECK OK")
    return 0


def check_extra(a):
    """The files of the Bazel-built packages (mkset --extra-store) are on the target with their real modes, and the installed dnix, run
    against the target, finds the install whole. The installed programs are of the host's architecture only when the host is the target's."""
    path = os.path.join(a.dist, "..", "extra-files.json")
    if not os.path.exists(path):
        return []
    with open(path) as f:
        rows = json.load(f)
    problems, seen = [], 0
    for dest, mode in rows:
        p = os.path.join(a.altroot, dest)
        if not os.path.isfile(p) or stat.S_IMODE(os.stat(p).st_mode) != mode:
            problems.append("%s (want %04o)" % (dest, mode))
        else:
            seen += 1
    print("bazel-built files: %d of %d present with their modes" % (seen, len(rows)))
    dnix = os.path.join(a.altroot, "usr/bin/dnix_cli")
    host = {"x86_64": "amd64", "amd64": "amd64", "aarch64": "aarch64", "arm64": "aarch64"}.get(os.uname().machine)
    if os.path.isfile(dnix) and host == a.arch:
        sh(["zfs", "mount", "%s/nix" % a.pool], check=False)             # the store is a dataset of its own and is not mounted by the import
        r = subprocess.run([dnix, "check", "--root", a.altroot], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        print("installed dnix check: %s" % r.stdout.decode().strip())
        if r.returncode:
            problems.append("dnix check")
    return problems


def cmd_migrate(a):
    """Take an installed image (installed WITHOUT a source), give it the old layout (datasets usr/src and usr/ports with files), then migrate."""
    if os.geteuid() != 0:
        sys.exit("migrate-test needs root")
    with open(os.path.join(a.dist, "..", "public-key")) as f:
        key = f.read().strip()
    with open(os.path.join(a.dist, "..", "source-set-digest")) as f:
        sdigest = f.read().strip()
    md = sh(["mdconfig", "-a", "-t", "vnode", "-f", os.path.abspath(a.image)]).strip()
    status = 1
    try:
        import_pool(a)
        pool = a.pool
        def make(ds, *opts):                    # idempotent: an earlier run may have left the old layout in the image
            if subprocess.run(["zfs", "list", ds], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode:
                sh(["zfs", "create", "-u"] + list(opts) + [ds])
        make(pool + "/usr", "-o", "mountpoint=none", "-o", "canmount=off")
        for name, files in (("src", {"Makefile": "all:\n", "sys/kern.c": "int main;\n", "LOCAL-NOTES": "my own work\n"}),
                            ("ports", {"INDEX": "idx\n", "www/chromium/Makefile": "port\n"})):
            make("%s/usr/%s" % (pool, name), "-o", "mountpoint=/usr/" + name)
            sh(["zfs", "mount", "%s/usr/%s" % (pool, name)], check=False)
            for rel, data in files.items():
                p = os.path.join(a.altroot, "usr", name, rel)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                with open(p, "w") as f:
                    f.write(data)
        work = os.path.join(os.path.dirname(os.path.abspath(a.image)), "e2e-work")
        os.makedirs(work, exist_ok=True)
        cfgp = os.path.join(work, "migrate.json")
        with open(cfgp, "w") as f:
            json.dump({"pool": pool, "source": "set", "source_set": sdigest, "sources": [os.path.abspath(a.dist)], "trusted_keys": [key]}, f)
        base = engine_argv(a, "migrate-source") + ["--config", cfgp, "--root", a.altroot, "--arch", a.arch,
                "--events", os.path.join(work, "migrate-events.log")]
        print("---- dry run")
        subprocess.run(base + ["--dry-run"], check=True)
        print("---- migration")
        r = subprocess.run(base)
        if r.returncode:
            return r.returncode
        print("---- after")
        print(sh(["zfs", "list", "-o", "name,mountpoint,canmount,mounted,readonly", "-r", pool]))
        print(sh(["zfs", "list", "-t", "snapshot", "-H", "-o", "name", "-r", pool]))
        problems = []
        for rel, want in (("usr/old/src/LOCAL-NOTES", "my own work\n"), ("usr/old/src/sys/kern.c", "int main;\n"), ("usr/old/ports/www/chromium/Makefile", "port\n"),
                          ("usr/src/README", "end-to-end test monorepo\n")):
            try:
                got = open(os.path.join(a.altroot, rel)).read()
            except OSError as e:
                got = "MISSING %s" % e
            print("%s %s" % ("ok     " if got == want else "BAD    ", rel))
            if got != want:
                problems.append(rel)
        if os.path.exists(os.path.join(a.altroot, "usr/src/LOCAL-NOTES")):
            problems.append("old content visible in the new /usr/src")
        ro = sh(["zfs", "get", "-H", "-o", "value", "readonly", pool + "/usr-src.pre-mono"]).strip()
        if ro != "on":
            problems.append("old src not read-only")
        if os.readlink(os.path.join(a.altroot, "usr/ports/security/opendoas")) != "/usr/src/pkgs/security/opendoas":
            problems.append("compat link")
        if not os.path.islink(os.path.join(a.altroot, "usr/src/usr.bin/apply")):
            problems.append("in-tree compat link")
        problems += git_clean(a.altroot)
        print("MIGRATION CHECK FAILED: %s" % problems if problems else "MIGRATION CHECK OK")
        status = 1 if problems else 0
    finally:
        try:
            export_pool(a)
        except Exception as e:                  # the pool may not be imported: report and go on to detach
            print("export: %s" % e, file=sys.stderr)
        sh(["mdconfig", "-d", "-u", md.replace("md", "")], check=False)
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
            if banner.search(text) and "login:" in text and (not a.expect or re.search(a.expect, text)):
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
    if a.expect:
        print("---- first-boot lines ----\n" + "\n".join(l for l in text.splitlines() if l.startswith("E2E")) + "\n---- end ----")
        if ok and re.search(r"E2E: FAIL|failures=[1-9]", text):
            ok = False
    print("BOOT %s" % ("OK: login banner for %s seen" % a.hostname if ok else "FAILED: banner not seen within %ds" % a.timeout))
    return 0 if ok else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="verb", required=True)
    m = sub.add_parser("mkset")
    m.add_argument("--src", default="/")
    m.add_argument("--out", required=True)
    m.add_argument("--extra-store", action="append", default=[], help="a dist_set store directory whose packages join the set (repeatable)")
    m.add_argument("--monorepo", help="a checkout of the repository (with its .git) to pack as the source set, instead of two small files")
    g0 = sub.add_parser("sign", help="make e2e media from a Bazel-built dist_set")
    g0.add_argument("--dist", required=True, help="the dist_set's dist/ directory")
    g0.add_argument("--store", help="the dist_set's store/ directory (for install --check)")
    g0.add_argument("--out", required=True)
    g0.add_argument("--manifest", default="base")
    g0.add_argument("--arch", default=os.uname().machine)
    i = sub.add_parser("install")
    i.add_argument("--dist", required=True, help="the dist directory made by mkset")
    i.add_argument("--image", required=True)
    i.add_argument("--size-gib", type=int, default=12)
    i.add_argument("--pool", default="e2epool")
    i.add_argument("--hostname", default="e2e-test")
    i.add_argument("--altroot", default="/mnt/e2e")
    i.add_argument("--arch", required=True, choices=["amd64", "aarch64"])
    i.add_argument("--ram-mib", type=int, default=4096)
    i.add_argument("--source", choices=["none", "set", "git"], default="none", help="also install the monorepo: from the signed source set, or a git clone")
    i.add_argument("--git-url", default="https://github.com/jordanhubbard/daemonarchy.git", help="with --source git")
    i.add_argument("--real", action="store_true", help="the source set was made with mkset --monorepo (a real repository: README.md, not the two-file tree)")
    i.add_argument("--check", action="store_true", help="after installing, import the pool and look inside (the monorepo dataset, its content, the links)")
    i.add_argument("--tamper", action="store_true", help="change the manifest served under its digest: the install must be refused")
    i.add_argument("--keep", action="store_true", help="keep the target mounted and the state on failure, to look at it")
    i.add_argument("--engine", required=True, help="the installer engine: the path of the daemonarchy-install binary")
    i.add_argument("--host-loader", action="store_true", help="TEST IMAGE ONLY: copy the host's boot/lua, boot/defaults and boot/device.hints into the installed /boot, so the interim host loader can boot it (//:world has no loader yet)")
    i.add_argument("--firstboot-script", help="an rc.d script copied to the target as e2e_firstboot and enabled: it runs at first boot and prints to the console")
    i.add_argument("--farmd", help="run the install as a farmd job on this endpoint (unix:/path or http://host:port) instead of in this process")
    i.add_argument("--job", default="e2e-install", help="with --farmd: the job key")
    i.add_argument("--cancel-after-steps", type=int, default=0, help="with --farmd: cancel the job once N steps have started, then resume it")
    g = sub.add_parser("migrate-test")
    g.add_argument("--dist", required=True)
    g.add_argument("--image", required=True)
    g.add_argument("--pool", default="e2epool")
    g.add_argument("--altroot", default="/mnt/e2e")
    g.add_argument("--arch", required=True, choices=["amd64", "aarch64"])
    g.add_argument("--engine", required=True, help="the installer engine: the path of the daemonarchy-install binary")
    b = sub.add_parser("boot")
    b.add_argument("--image", required=True)
    b.add_argument("--arch", required=True, choices=["amd64", "aarch64"])
    b.add_argument("--hostname", default="e2e-test")
    b.add_argument("--log", required=True)
    b.add_argument("--timeout", type=int, default=300)
    b.add_argument("--expect", help="also wait for this regular expression on the console (e.g. E2E-DONE) and fail if the text matches FAIL lines of a first-boot script")
    b.add_argument("--qemu")
    b.add_argument("--fw-code", required=True)
    b.add_argument("--fw-vars", required=True, help="a writable copy of the firmware variable store")
    b.add_argument("--accel")
    b.add_argument("--cpu", default="max")
    b.add_argument("--mem", type=int, default=2048)
    a = ap.parse_args(argv)
    return {"mkset": lambda x: cmd_mkset(x) or 0, "sign": cmd_sign, "install": cmd_install, "boot": cmd_boot, "migrate-test": cmd_migrate}[a.verb](a)


if __name__ == "__main__":
    sys.exit(main())
