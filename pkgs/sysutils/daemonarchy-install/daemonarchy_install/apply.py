"""Run a plan.

``Runner.run(plan)`` executes the steps in order. ``exec`` steps go through ``Context.run`` (``subprocess`` by default,
a recorder in tests); ``action`` steps are the handlers below. Each completed step is recorded; if a step fails, the undo
commands of the completed steps run in reverse (the pool is destroyed, the partition table removed) and ``InstallFailed``
says which step failed, why, and whether the target was cleaned. With ``keep_on_failure`` nothing is undone, and the
completed steps are kept in a state file so that ``run(plan, resume=True)`` continues after the last good step (the
fetch of a set resumes by itself: ``dist.unpack`` skips every path already verified into the store).

Secrets stay out of the plan: the handlers read account hashes and keys from ``Context.config``.
Progress: ``@@phase`` and ``@@step`` lines, the markers ``progress-model.py`` follows, go to ``Context.events``.
"""
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import time

from . import bootentry, capacity, distlib, pkglayout, verify

STORE = "nix/store"
PROFILES = "nix/var/nix/profiles"
SETS = "nix/var/daemonarchy/sets"
MACHINES = {"x86_64": "amd64", "amd64": "amd64", "aarch64": "aarch64", "arm64": "aarch64"}
KERNEL_MODULES = ("opensolaris.ko", "zfs.ko")      # BOOT-001 open decision 5: preloaded or built in


class InstallFailed(Exception):
    def __init__(self, step, reason, rolled_back, undo_errors=()):
        super().__init__("step %s failed: %s%s" % (step, reason, "" if rolled_back else " (target left as it is)"))
        self.step, self.reason, self.rolled_back, self.undo_errors = step, reason, rolled_back, list(undo_errors)


class StepError(Exception):
    pass


class Context:
    def __init__(self, config=None, exec_fn=None, events=None, dev_root="/dev", medium_root="/", machine=None,
                 state_path=None, keep_on_failure=False, log=None):
        self.config, self.events, self.dev_root, self.medium_root = config, events, dev_root, medium_root
        self.machine = machine or MACHINES.get(platform.machine(), platform.machine())
        self.state_path, self.keep_on_failure = state_path, keep_on_failure
        self.exec_fn, self.log_fn, self.facts = exec_fn or self._exec, log or (lambda m: None), {}

    @staticmethod
    def _exec(argv, input=None):
        r = subprocess.run(argv, input=input, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if r.returncode:
            raise StepError("%s exited %d: %s" % (" ".join(argv[:3]), r.returncode, r.stdout.decode(errors="replace")[-400:].strip()))
        return r.stdout

    def run(self, argv, input=None):
        return self.exec_fn(list(argv), input) if input is not None else self.exec_fn(list(argv))

    def log(self, msg):
        self.log_fn(msg)

    def event(self, line):
        """One progress line (``@@...``) for the install screen."""
        if self.events:
            self.events.write(line + "\n")
            self.events.flush()


def _host(path, *parts):
    """A path inside the target root: ``path`` is the root, ``parts`` are relative."""
    return os.path.join(path, *parts)


def _atomic_write(path, data, mode=0o644):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = "%s.new-%d" % (path, os.getpid())
    try:
        with open(tmp, "wb") as f:
            f.write(data if isinstance(data, bytes) else data.encode())
        os.chmod(tmp, mode)
        os.replace(tmp, path)
    finally:
        if os.path.lexists(tmp):
            os.unlink(tmp)


def _sources(ctx, dist, specs):
    out = []
    for s in specs:
        if s == "discover":
            out += dist.discover_peers("daemonarchy")
        else:
            out.append(s)
    if not out:
        raise StepError("no source for the set: the configuration lists none and discovery found no peer")
    return dist.Sources(out)


def _set_dir(target, digest):
    return _host(target, SETS, digest)


# ------------------------------------------------------------------ handlers

def h_preflight(ctx, p):
    if ctx.machine != p["arch"]:
        raise StepError("this machine is %s but the plan is for %s" % (ctx.machine, p["arch"]))
    if not os.path.exists(os.path.join(ctx.dev_root, p["disk"])):
        raise StepError("the disk %s is not present" % p["disk"])


def h_capacity(ctx, p):
    try:
        capacity.check(os.path.join(ctx.dev_root, p["disk"]), p["size"])
    except (capacity.CapacityError, OSError) as e:
        raise StepError(str(e))


def h_fetch(ctx, p):
    dist, cfg = distlib.load(), ctx.config
    sources = _sources(ctx, dist, p["sources"])
    try:
        sm = sources.manifest("sets", p["set"])
        status = verify.set_signature_status(sm, p["set"], p["trusted_keys"], p["allow_unsigned_dev"])
        if status == "unverified":
            raise StepError("the set manifest carries no valid signature from a trusted key")
        hook = None if status == "unsigned-dev" else verify.path_signature_hook(p["trusted_keys"])
        manifests = {}
        for d in sm["paths"]:
            m = sources.manifest("paths", d)
            dist.check_path_manifest(m, hook)       # signature of every path, before any chunk is fetched
            manifests[d] = m
    except (dist.DistError, verify.KeyError_) as e:
        raise StepError(str(e))
    total = sum(int(m["narSize"]) for m in manifests.values())
    ctx.event("@@plan " + json.dumps({"schema": "daemonarchy/install-plan@1", "packages": len(manifests), "archives": len(manifests),
                                      "download_bytes": total, "installed_bytes": total}, sort_keys=True))
    out = _set_dir(p["target"], p["set"])
    _atomic_write(os.path.join(out, "set.json"), json.dumps(sm, sort_keys=True))
    _atomic_write(os.path.join(out, "paths.json"), json.dumps(manifests, sort_keys=True))
    ctx.facts["signature"] = status
    ctx.log("set %s: %d paths, signature %s" % (sm["name"], len(manifests), status))


def h_unpack(ctx, p):
    dist = distlib.load()
    sources = _sources(ctx, dist, p["sources"])
    store = _host(p["target"], STORE)
    for leftover in (os.listdir(store) if os.path.isdir(store) else []):
        if leftover.startswith(".dist-"):          # a half-written path of an interrupted install
            dist.force_remove(os.path.join(store, leftover))
    hook = None if ctx.facts.get("signature") == "unsigned-dev" else verify.path_signature_hook(
        list(ctx.config.trusted_keys) if ctx.config else [])
    sizes = {os.path.basename(m["storePath"]): int(m["narSize"]) for m in json.loads(_read(
        os.path.join(_set_dir(p["target"], p["set"]), "paths.json"))).values()}
    total, done = sum(sizes.values()), [0]

    def log(text):
        ctx.log(text)
        words = text.split()
        if len(words) >= 2 and words[0] in ("unpack", "skip") and words[1] in sizes:    # a path finished: a measured counter
            done[0] += sizes[words[1]]
            ctx.event("@@progress " + json.dumps({"schema": "daemonarchy/installer-progress@1", "phase": "install",
                                                  "label": "Unpacking", "current": done[0], "total": total, "unit": "B"}, sort_keys=True))
    try:
        res = dist.unpack(p["set"], sources, store, signature_hook=hook, log=log)
    except (dist.DistError, OSError) as e:
        raise StepError(str(e))
    ctx.log("unpacked %d paths, %d already present" % (res["paths"], res["skipped"]))


def _paths(target, digest):
    manifests = json.loads(_read(os.path.join(_set_dir(target, digest), "paths.json")))
    return sorted(os.path.basename(m["storePath"]) for m in manifests.values())


def h_layout(ctx, p):
    store = _host(p["target"], STORE)
    try:
        records = pkglayout.lay_out(store, _paths(p["target"], p["set"]), p["target"])
    except (pkglayout.LayoutError, OSError) as e:
        raise StepError(str(e))
    pkglayout.write_records(p["target"], p["set"], _paths(p["target"], p["set"]), records)


def _generation_path(set_digest, profile):
    dist = distlib.load()
    h = hashlib.sha256(("%s:%s" % (set_digest, profile)).encode()).digest()[:20]
    return "%s-daemonarchy-system-%s" % (dist.nix32(h), profile)


def h_generation(ctx, p):
    target, name = p["target"], _generation_path(p["set"], p["profile"])
    store, prof = _host(target, STORE), _host(target, PROFILES)
    gdir = os.path.join(store, name)
    if not os.path.isdir(gdir):
        os.makedirs(os.path.join(gdir, "nix-support"))
        _atomic_write(os.path.join(gdir, "nix-support", "set-digest"), p["set"] + "\n", 0o444)
        _atomic_write(os.path.join(gdir, "nix-support", "profile"), p["profile"] + "\n", 0o444)
        _atomic_write(os.path.join(gdir, "nix-support", "paths"), "".join("/nix/store/%s\n" % b for b in _paths(target, p["set"])), 0o444)
        for root, dirs, files in os.walk(gdir):
            for n in dirs:
                os.chmod(os.path.join(root, n), 0o555)
        os.chmod(gdir, 0o555)
    os.makedirs(prof, exist_ok=True)
    gens = {}
    for n in os.listdir(prof):
        if n.startswith("system-") and n.endswith("-link") and n[7:-5].isdigit():
            gens[int(n[7:-5])] = os.readlink(os.path.join(prof, n))
    want = "/nix/store/" + name
    number = next((g for g, t in gens.items() if t == want), max(gens, default=0) + 1)
    if number != p["generation"]:
        raise StepError("this install expected generation %d but the target has generation %d" % (p["generation"], number))
    link = os.path.join(prof, "system-%d-link" % number)
    if not os.path.islink(link):
        os.symlink(want, link)
    cur = os.path.join(prof, "system")
    if os.path.lexists(cur):
        os.unlink(cur)
    os.symlink("system-%d-link" % number, cur)
    ctx.facts["generation"] = number


def h_boot_entry(ctx, p):
    esp, target = p["esp"], p["target"]
    entry = bootentry.parse(p["entry"])
    kdir = os.path.join(target, "boot", "kernel")
    kernel = os.path.join(kdir, "kernel")
    if not os.path.isfile(kernel):
        if p.get("kernel_required", True):
            raise StepError("the set has no kernel (boot/kernel/kernel); a system without one cannot boot")
        ctx.log("no kernel in the set; entry written without one (test set)")
    gdir = os.path.dirname(os.path.join(esp, entry.kernel))
    os.makedirs(gdir, exist_ok=True)
    modules = []
    if os.path.isfile(kernel):
        shutil.copyfile(kernel, os.path.join(esp, entry.kernel))
        for m in KERNEL_MODULES:
            if os.path.isfile(os.path.join(kdir, m)):
                shutil.copyfile(os.path.join(kdir, m), os.path.join(gdir, m))
                modules.append(os.path.relpath(os.path.join(gdir, m), esp))
    entry.modules = modules
    bootentry.BootEntry(**{k: getattr(entry, k) for k in entry.__dataclass_fields__})      # validate what is written
    _atomic_write(os.path.join(esp, p["entry_path"]), entry.render())
    _atomic_write(os.path.join(esp, p["default_file"]), p["default"] + "\n")


def h_interim_loader(ctx, p):
    src = p["source"]
    if not src.startswith("medium:"):
        raise StepError("unknown loader source %r" % src)
    path = os.path.join(ctx.medium_root, src[len("medium:"):].lstrip("/"))
    if not os.path.isfile(path):
        raise StepError("the installer medium has no %s to use as the interim loader" % src[len("medium:"):])
    os.makedirs(os.path.dirname(p["dest"]), exist_ok=True)
    shutil.copyfile(path, p["dest"])
    ctx.log("INTERIM: the 1.6 loader is on the ESP until the BOOT-001 loader exists")


def h_config(ctx, p):
    cfg, t = ctx.config, p["target"]
    rc = ['hostname="%s"' % p["hostname"], 'zfs_enable="YES"']
    if cfg.network.mode == "dhcp":
        rc.append('ifconfig_DEFAULT="SYNCDHCP"')
    else:
        rc += ['ifconfig_%s="inet %s"' % (cfg.network.interface, cfg.network.address), 'defaultrouter="%s"' % cfg.network.gateway]
    _atomic_write(_host(t, "etc/rc.conf.local"), "# Written by the Daemonarchy installer.\n" + "\n".join(rc) + "\n")
    _atomic_write(_host(t, "boot/loader.conf.local"),
                  '# Written by the Daemonarchy installer. INTERIM: read by the 1.6 loader.\nzfs_load="YES"\n'
                  'vfs.root.mountfrom="zfs:%s/ROOT/%s"\n' % (cfg.pool, cfg.boot_environment))
    fstab = ["# Device\tMountpoint\tFStype\tOptions\tDump\tPass#",
             "/dev/gpt/%s\t/boot/efi\tmsdosfs\trw,noatime\t2\t2" % p["esp"]]
    if p["swap"]:
        fstab.append("/dev/gpt/%s\tnone\tswap\tsw\t0\t0" % p["swap"])
    _atomic_write(_host(t, "etc/fstab"), "\n".join(fstab) + "\n")
    if cfg.network.dns:
        _atomic_write(_host(t, "etc/resolv.conf"), "".join("nameserver %s\n" % d for d in cfg.network.dns))
    zone = _host(t, "usr/share/zoneinfo", p["timezone"])
    if os.path.isfile(zone):
        shutil.copyfile(zone, _host(t, "etc/localtime"))
    else:
        ctx.log("zone %s is not in the set; /etc/localtime left unset" % p["timezone"])
    if p.get("record"):      # which distribution is installed: a support report or an upgrade starts from this
        _atomic_write(_host(t, "var/db/daemonarchy/distribution.json"), json.dumps(p["record"], sort_keys=True) + "\n")
    if cfg.trusted_keys:
        _atomic_write(_host(t, "etc/nix/nix.conf"), "trusted-public-keys = %s\n" % " ".join(cfg.trusted_keys))


def h_crash(ctx, p):
    d = _host(p["target"], "var/db/daemonarchy")
    settings = {"format": "daemonarchy-crash-reporting/1", "install_failures": p["install_failures"],
                "platform_success": p["platform_success"]}
    _atomic_write(os.path.join(d, "crash-reporting.json"), json.dumps(settings, sort_keys=True) + "\n", 0o644)
    q = os.path.join(d, "crash-queue")
    os.makedirs(q, exist_ok=True)
    os.chmod(q, 0o700)          # CRASH-001: reports wait here, scrubbed, until the user reviews them; nothing is filed


def _read(path):
    with open(path) as f:
        return f.read()


def _uid(target, name):
    try:
        for line in _read(_host(target, "etc/master.passwd")).splitlines():
            f = line.split(":")
            if f[0] == name:
                return int(f[2]), int(f[3])
    except OSError:
        pass
    raise StepError("account %s was not created" % name)


def h_accounts(ctx, p):
    cfg, t = ctx.config, p["target"]
    # pw(8) updates the databases with `pwd_mkdb -u`, which needs them to exist: build them from master.passwd first
    ctx.run(["pwd_mkdb", "-d", t + "/etc", "-p", t + "/etc/master.passwd"])
    if cfg.root_password_hash:
        ctx.run(["pw", "-R", t, "usermod", "root", "-H", "0"], input=cfg.root_password_hash.encode())
    for a in cfg.accounts:
        argv = ["pw", "-R", t, "useradd", "-n", a.name, "-m", "-s", a.shell, "-G", ",".join(a.groups)]
        if a.uid:
            argv += ["-u", str(a.uid)]
        if a.full_name:
            argv += ["-c", a.full_name]
        if a.password_hash:
            ctx.run(argv + ["-H", "0"], input=a.password_hash.encode())
        else:
            ctx.run(argv + ["-h", "-"])
        if a.ssh_keys:
            uid, gid = _uid(t, a.name)
            ssh = _host(t, "home", a.name, ".ssh")
            os.makedirs(ssh, exist_ok=True)
            os.chmod(ssh, 0o700)
            _atomic_write(os.path.join(ssh, "authorized_keys"), "".join(k + "\n" for k in a.ssh_keys), 0o600)
            for path in (ssh, os.path.join(ssh, "authorized_keys")):
                os.chown(path, uid, gid)


def h_verify(ctx, p):
    t = p["target"]
    problems = pkglayout.verify_records(t, _host(t, STORE))
    link = _host(t, PROFILES, "system")
    if not os.path.islink(link):
        problems.append("no system profile")
    esp = os.path.join(t, "boot", "efi")
    try:
        name = _read(os.path.join(esp, bootentry.DEFAULT_FILE)).strip()
        entry = bootentry.parse(_read(os.path.join(esp, bootentry.ENTRY_DIR, name)))
        if entry.set_digest != p["set"]:
            problems.append("the boot entry names another set")
        for f in [entry.kernel] + entry.modules:
            if not os.path.isfile(os.path.join(esp, f)):
                problems.append("boot entry file missing on the ESP: %s" % f)
    except (OSError, bootentry.EntryError) as e:
        problems.append("boot entry: %s" % e)
    if problems:
        raise StepError("; ".join(problems[:10]) + (" (and %d more)" % (len(problems) - 10) if len(problems) > 10 else ""))


def h_compat_links(ctx, p):
    """The old ports and src path view, generated from the installed monorepo's taxonomy map (never from a layout written here)."""
    from . import source
    path = _host(p["target"], "usr/src", p["map"])
    try:
        rows = source.parse_map(_read(path))
    except OSError:
        ctx.log("no taxonomy map at /usr/src/%s: no compatibility links" % p["map"])
        return
    except source.MapError as e:
        raise StepError(str(e))
    try:
        rep = source.regenerate(p["target"], rows)
    except (source.MapError, OSError) as e:
        raise StepError(str(e))
    ctx.log("%d compatibility links (skipped: %s)" % (len(rep["made"]), ", ".join("%s %d" % kv for kv in sorted(rep["skipped"].items())) or "none"))
    for c in rep["conflicts"]:
        ctx.log("compatibility link NOT made, %s: %s" % (c["why"], c["link"]))
    if rep["exclude"]:
        ctx.log("the links are listed in .git/info/exclude")


def h_migration_report(ctx, p):
    d = _host(p["target"], "var/db/daemonarchy/migration")
    _atomic_write(os.path.join(d, "source-report.txt"), p["text"])
    _atomic_write(os.path.join(d, "source-report.json"), json.dumps(p["survey"], sort_keys=True, indent=1) + "\n")
    ctx.log("survey written to %s" % d)


def h_verify_migration(ctx, p):
    t, problems = p["target"], []
    if not os.path.isfile(_host(t, "usr/src", p["map"])):
        problems.append("the new /usr/src has no %s" % p["map"])
    for old in p["kept"]:
        if not os.path.isdir(_host(t, old.lstrip("/"))) or not os.listdir(_host(t, old.lstrip("/"))):
            problems.append("the kept tree %s is missing or empty" % old)
    if problems:
        raise StepError("; ".join(problems))


HANDLERS = {"preflight": h_preflight, "capacity-check": h_capacity, "fetch-set": h_fetch, "unpack-set": h_unpack,
            "layout-files": h_layout, "create-generation": h_generation, "write-boot-entry": h_boot_entry,
            "install-interim-loader": h_interim_loader, "write-config": h_config, "write-crash-settings": h_crash,
            "create-accounts": h_accounts, "verify-install": h_verify, "compat-links": h_compat_links,
            "write-migration-report": h_migration_report, "verify-migration": h_verify_migration}


# ------------------------------------------------------------------ runner

def plan_digest(plan):
    from .render import plan_json
    return hashlib.sha256(plan_json(plan).encode()).hexdigest()


class Runner:
    def __init__(self, ctx):
        self.ctx = ctx

    def _emit(self, line):
        if self.ctx.events:
            self.ctx.events.write(line + "\n")
            self.ctx.events.flush()

    def _save(self, digest, done):
        if self.ctx.state_path:
            _atomic_write(self.ctx.state_path, json.dumps({"plan": digest, "done": done}))

    def _load(self, digest):
        try:
            st = json.loads(_read(self.ctx.state_path))
        except (OSError, ValueError, TypeError):
            return []
        return st["done"] if st.get("plan") == digest else []

    def run(self, plan, resume=False):
        ctx, digest = self.ctx, plan_digest(plan)
        done = self._load(digest) if resume and ctx.state_path else []
        phase = stage = None
        self._emit("@@target disk %s" % plan.disk)
        self._emit("@@target pool %s" % plan.summary["pool"])
        for step in plan.steps:
            if step.id in done:
                continue
            if step.phase != phase:
                phase = step.phase
                self._emit("@@phase %s" % phase)
            if step.stage != stage:
                stage = step.stage
                self._emit("@@step %s %d" % (stage, time.time()))
            ctx.log(step.title)
            try:
                if step.kind == "exec":
                    ctx.run(step.argv)
                else:
                    HANDLERS[step.name](ctx, step.params)
            except Exception as e:        # a failed step of any kind ends the install; the cause is reported as it is
                self._emit("@@failed %s" % step.id)
                raise self._fail(plan, done, step, e)
            done.append(step.id)
            self._save(digest, done)
        if ctx.state_path and os.path.exists(ctx.state_path):
            os.unlink(ctx.state_path)
        return {"steps": len(done), "facts": dict(ctx.facts)}

    def _fail(self, plan, done, step, error):
        ctx = self.ctx
        reason = str(error) or type(error).__name__
        if ctx.keep_on_failure:
            return InstallFailed(step.id, reason, False)
        errors = []
        by_id = {s.id: s for s in plan.steps}
        for sid in reversed(done):
            for argv in reversed(by_id[sid].undo):
                try:
                    ctx.run(argv)
                except Exception as e:     # keep undoing: one command that fails must not leave the rest in place
                    errors.append("%s: %s" % (" ".join(argv[:3]), e))
        if ctx.state_path and os.path.exists(ctx.state_path):
            os.unlink(ctx.state_path)
        return InstallFailed(step.id, reason, not errors, errors)
