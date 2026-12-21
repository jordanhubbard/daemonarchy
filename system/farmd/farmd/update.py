# SPDX-License-Identifier: BSD-2-Clause
"""Verified, atomic, rollback-able self-update. Verification only: no key is held or read here except PUBLIC material.

Verification is applied whenever update.allowed_signers (an ssh-keygen allowed-signers file with the pinned public key)
or update.pinned_digests (an operator-maintained list of "SHA256-HEX VERSION") is configured. Without either the farm is
assumed to be a trusted LAN under one administrator and a plain version check suffices (never downgrade, self-test,
atomic switch and rollback still apply). Pull needs update.url; push (POST /v1/update/push) needs an admin caller.
"""
import hashlib, json, os, shutil, subprocess, sys, tarfile, tempfile, threading, time, urllib.parse, urllib.request

from . import UPDATE_NAMESPACE, __version__

MAX_BUNDLE = 64 << 20
MAX_MEMBERS = 2000
RESTART_STATUS = 75



def _jload(path):
    with open(path) as f:
        return json.load(f)


class UpdateError(Exception):
    pass


def parse_version(v):
    try:
        return tuple(int(x) for x in v.split("."))
    except (ValueError, AttributeError):
        raise UpdateError("bad version %r" % (v,))


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def load_pins(path):
    pins = {}
    with open(path) as f:
        lines = f.read().splitlines()
    for line in lines:
        line = line.split("#")[0].split()
        if len(line) == 2 and len(line[0]) == 64:
            pins.setdefault(line[1], set()).add(line[0].lower())
    return pins


def verify_bundle(bundle, version, sig=None, allowed_signers=None, identity="farmd-release", pinned_digests=None):
    """Raise UpdateError unless every configured check passes. Returns "verified" or "unverified" (nothing configured)."""
    if not allowed_signers and not pinned_digests:
        return "unverified"
    if allowed_signers:
        if not sig or not os.path.exists(sig):
            raise UpdateError("signature missing")
        with open(bundle, "rb") as f:
            r = subprocess.run(["ssh-keygen", "-Y", "verify", "-f", allowed_signers, "-I", identity, "-n", UPDATE_NAMESPACE,
                                "-s", sig], stdin=f, capture_output=True, timeout=60)
        if r.returncode != 0:
            raise UpdateError("signature verification failed")
    if pinned_digests:
        if sha256_file(bundle) not in load_pins(pinned_digests).get(version, ()):
            raise UpdateError("digest is not pinned for version %s" % version)
    return "verified"


def safe_extract(tar_path, dest):
    """Extract only regular files and directories under dest; reject links, devices and escapes."""
    os.makedirs(dest)
    with tarfile.open(tar_path) as tf:
        members = tf.getmembers()
        if len(members) > MAX_MEMBERS:
            raise UpdateError("too many members")
        total = 0
        for m in members:
            n = m.name
            if n.startswith("/") or ".." in n.split("/") or not (m.isfile() or m.isdir()):
                raise UpdateError("unsafe member %r" % n)
            total += m.size
        if total > 4 * MAX_BUNDLE:
            raise UpdateError("bundle too large")
        for m in members:
            m.mode = 0o755 if m.isdir() else 0o644
            m.uid = m.gid = 0
            m.uname = m.gname = ""
        tf.extractall(dest, members=members)
    if not os.path.isfile(os.path.join(dest, "farmd", "__main__.py")):
        raise UpdateError("bundle has no farmd package")


def selftest(tree, timeout=60):
    """Run the candidate's own self-test in a clean interpreter and state directory."""
    main = os.path.join(tree, "farmd", "__main__.py")
    with tempfile.TemporaryDirectory() as td:
        r = subprocess.run([sys.executable, "-I", main, "selftest", "--state-dir", td], capture_output=True, text=True,
                           timeout=timeout, env={"PATH": os.environ.get("PATH", "/usr/bin:/bin")})
    if r.returncode != 0:
        raise UpdateError("self-test failed: %s" % r.stderr.strip()[-200:])


def _write_json(path, obj):
    tmp = path + ".tmp"
    with open(tmp, "w") as f:
        json.dump(obj, f)
        f.flush()
        os.fsync(f.fileno())
    os.rename(tmp, path)


def read_state(root):
    try:
        return _jload(os.path.join(root, "update-state.json"))
    except (OSError, ValueError):
        return {}


def switch_current(root, target_name):
    """Atomically point root/current at releases/target_name."""
    tmp = os.path.join(root, ".current.new")
    if os.path.lexists(tmp):
        os.unlink(tmp)
    os.symlink(os.path.join("releases", target_name), tmp)
    os.rename(tmp, os.path.join(root, "current"))


def install(root, bundle, version, keep=3):
    """Extract, self-test, switch atomically, record state for rollback. Returns the previous version or None."""
    rel = os.path.join(root, "releases")
    os.makedirs(rel, exist_ok=True)
    final, tmp = os.path.join(rel, version), os.path.join(rel, version + ".new")
    for p in (tmp,):
        if os.path.exists(p):
            shutil.rmtree(p)
    try:
        safe_extract(bundle, tmp)
        with open(os.path.join(tmp, "farmd", "VERSION")) as f:
            inner = f.read().strip()
        if inner != version:
            raise UpdateError("bundle VERSION %s does not match announced %s" % (inner, version))
        selftest(tmp)
    except Exception:
        shutil.rmtree(tmp, ignore_errors=True)
        raise
    if os.path.exists(final):
        shutil.rmtree(final)
    os.rename(tmp, final)
    prev = None
    cur = os.path.join(root, "current")
    if os.path.islink(cur):
        prev = os.path.basename(os.readlink(cur))
    st = read_state(root)
    _write_json(os.path.join(root, "update-state.json"),
                {"pending": version, "previous": prev, "attempts": 0, "failed": st.get("failed", [])})
    switch_current(root, version)
    names = sorted((n for n in os.listdir(rel) if not n.endswith(".new")), key=parse_version, reverse=True)
    for n in names[keep:]:
        if n not in (version, prev):
            shutil.rmtree(os.path.join(rel, n), ignore_errors=True)
    return prev


def mark_healthy(root):
    """Called by the new version once it is serving and its boot self-test passed."""
    st = read_state(root)
    if st.get("pending"):
        st["pending"], st["attempts"] = None, 0
        _write_json(os.path.join(root, "update-state.json"), st)


def launcher_prepare(root, max_attempts=2):
    """Run by the fixed launcher before each start. Counts attempts; rolls back a version that never became healthy.
    Returns the version name that will run."""
    st = read_state(root)
    if st.get("pending"):
        if st.get("attempts", 0) >= max_attempts and st.get("previous"):
            bad = st["pending"]
            switch_current(root, st["previous"])
            st = {"pending": None, "previous": None, "attempts": 0, "failed": sorted(set(st.get("failed", []) + [bad])),
                  "rolled_back": bad}
        else:
            st["attempts"] = st.get("attempts", 0) + 1
        _write_json(os.path.join(root, "update-state.json"), st)
    cur = os.path.join(root, "current")
    return os.path.basename(os.readlink(cur)) if os.path.islink(cur) else None


class Updater:
    def __init__(self, ucfg, farm, fetch=None, version=__version__):
        self.cfg, self.farm, self.version = ucfg, farm, version
        self.root = ucfg["install_root"]
        self.fetch = fetch or self._fetch
        self.pending = None
        self.last = {"checked": None, "result": "not checked"}
        self.restart = threading.Event()
        self._next = 0.0
        self.lock = threading.Lock()

    def enabled(self):
        return bool(self.root)

    def verification(self):
        return "signature" if self.cfg["allowed_signers"] else "digest" if self.cfg["pinned_digests"] else "none"

    def state(self):
        return {"enabled": self.enabled(), "pull": bool(self.cfg["url"]), "push": self.enabled(), "verification": self.verification(), "mode": "drain" if self.cfg["drain"] else "idle", "version": self.version,
                "pending": self.pending and self.pending["version"], "last": self.last,
                "failed_versions": read_state(self.root).get("failed", []) if self.root else []}

    def _fetch(self, name, dest):
        url = self.cfg["url"]
        if not url:
            raise UpdateError("update.url not set")
        if os.path.isabs(url):
            src = os.path.join(url, name)
            if os.path.dirname(os.path.realpath(src)) != os.path.realpath(url):
                raise UpdateError("bad name")
            shutil.copyfile(src, dest)
            return
        u = urllib.parse.urlsplit(url)
        if u.scheme != "https" and not (u.scheme == "http" and u.hostname in ("127.0.0.1", "::1", "localhost")):
            raise UpdateError("update.url must be https or a local directory")
        with urllib.request.urlopen(url.rstrip("/") + "/" + name, timeout=60) as r, open(dest, "wb") as f:
            n = 0
            for b in iter(lambda: r.read(1 << 20), b""):
                n += len(b)
                if n > MAX_BUNDLE:
                    raise UpdateError("bundle too large")
                f.write(b)

    def check_now(self):
        with self.lock:
            return self._check()

    def _check(self):
        res = {"checked": time.time()}
        try:
            if not self.cfg["url"]:
                raise UpdateError("disabled: update.url not set")
            stage = os.path.join(self.root, "staging")
            shutil.rmtree(stage, ignore_errors=True)
            os.makedirs(stage)
            meta = os.path.join(stage, "latest.json")
            self.fetch("latest.json", meta)
            info = _jload(meta)
            ver = info["version"]
            if parse_version(ver) <= parse_version(self.version):
                self.last = dict(res, result="up to date", latest=ver)
                return self.last
            if ver in read_state(self.root).get("failed", []):
                self.last = dict(res, result="version previously failed", latest=ver)
                return self.last
            name = "farmd-%s.tar" % ver
            bundle = os.path.join(stage, name)
            self.fetch(name, bundle)
            sig = None
            if self.cfg["allowed_signers"]:
                sig = bundle + ".sig"
                self.fetch(name + ".sig", sig)
            how = verify_bundle(bundle, ver, sig, self.cfg["allowed_signers"], self.cfg["signer_identity"], self.cfg["pinned_digests"])
            self.pending = {"version": ver, "bundle": bundle}
            res.update(result=how, latest=ver)
            self.last = res
            return self._maybe_install(res)
        except (UpdateError, OSError, ValueError, KeyError, subprocess.SubprocessError) as e:
            self.pending = None
            self.last = dict(res, result="error", error=str(e)[:200])
            return self.last

    def push(self, data, version, sig_b64=None):
        """Admin push: the bundle arrives in the request. Verified like a pulled one; version must be newer."""
        import base64
        with self.lock:
            res = {"checked": time.time()}
            try:
                if not self.enabled():
                    raise UpdateError("updates are not enabled")
                if parse_version(version) <= parse_version(self.version):
                    raise UpdateError("not newer than %s" % self.version)
                stage = os.path.join(self.root, "staging")
                shutil.rmtree(stage, ignore_errors=True)
                os.makedirs(stage)
                bundle = os.path.join(stage, "farmd-%s.tar" % version)
                with open(bundle, "wb") as f:
                    f.write(data)
                sig = None
                if self.cfg["allowed_signers"]:
                    if not sig_b64:
                        raise UpdateError("signature missing")
                    sig = bundle + ".sig"
                    with open(sig, "wb") as f:
                        f.write(base64.b64decode(sig_b64))
                how = verify_bundle(bundle, version, sig, self.cfg["allowed_signers"], self.cfg["signer_identity"],
                                    self.cfg["pinned_digests"])
                self.pending = {"version": version, "bundle": bundle}
                return self._maybe_install(dict(res, result=how, latest=version))
            except (UpdateError, OSError, ValueError) as e:
                self.pending = None
                self.last = dict(res, result="error", error=str(e)[:200])
                return self.last

    def _maybe_install(self, res):
        if not self.pending:
            return self.last
        if self.farm.sched.running:
            if self.cfg["drain"]:
                self.farm.sched.draining = True
                self.last = dict(res, result="draining", latest=self.pending["version"])
            else:
                self.last = dict(res, result="waiting for idle", latest=self.pending["version"])
            return self.last
        ver = self.pending["version"]
        try:
            install(self.root, self.pending["bundle"], ver, self.cfg["keep"])
        except (UpdateError, OSError) as e:
            st = read_state(self.root)
            st["failed"] = sorted(set(st.get("failed", []) + [ver]))
            _write_json(os.path.join(self.root, "update-state.json"), st)
            self.pending = None
            self.farm.sched.draining = False
            self.last = dict(res, result="install failed", error=str(e)[:200], latest=ver)
            return self.last
        self.pending = None
        self.last = dict(res, result="installed; restarting", latest=ver)
        self.restart.set()
        return self.last

    def nudge(self):
        """A task finished: install a pending update if idle now."""
        with self.lock:
            if self.pending:
                self._maybe_install({"checked": time.time()})

    def tick(self):
        if not self.enabled() or not self.cfg["url"]:
            return
        if self.pending:
            self.nudge()
        elif time.time() >= self._next:
            self._next = time.time() + self.cfg["interval"]
            self.check_now()
