"""Front ends: the unattended install, driven by a configuration file, and the interactive console interview that builds the
same configuration. Both end in ``plan.build_plan`` and ``apply.Runner``, so what runs is exactly what the dry run showed.

The interview asks through a ``Prompter``: ``PlainPrompter`` (standard input and output) or ``DialogPrompter`` (the optional
``bsddialog`` UI library). Passwords are read without echo, hashed with ``openssl passwd -6`` (the plain text goes to its standard
input, never to an argument) and only the hash is kept. Nothing is filed anywhere: the two CRASH-001 questions only set options.
"""
import getpass
import dataclasses
import json
import re
import subprocess
import sys

from . import apply as applymod, catalog, config as cfg, distlib, inventory, manifests, plan as planner, verify
from .model import GIB, SetInfo

PRIVACY = """\
Daemonarchy can help improve the system by filing a GitHub issue when something goes wrong, or when a hardware platform installs
well. Nothing is ever sent without your confirmation of each report, and reports are filed with YOUR GitHub account: until you
sign in to GitHub they wait in a review queue on this computer. Every report is stripped of personal information first (your
name, host name, user names, paths, addresses, serial numbers and the like) and shows only hardware and software identifiers, versions and
error details; you can read it before it is sent. You can change these choices at any time."""


class Cancelled(Exception):
    pass


# ------------------------------------------------------------------ gathering what a plan needs

def load_catalog(sources, dist, path=None):
    """The choice list: from ``path``, or ``catalog.json`` (else ``profiles.json``) at the first source that has it."""
    if path:
        with open(path, "r", encoding="utf-8") as f:
            return catalog.parse_catalog(json.load(f))
    return manifests.fetch_catalog(sources, dist)


def set_info_for(profile, config, dist, arch):
    """Summarise the profile's set from the sources: manifests only, no chunk. The signature is checked, not assumed."""
    src = applymod._sources(None, dist, config.sources)
    sm = src.manifest("sets", profile.set_digest)
    pms = {d: src.manifest("paths", d) for d in sm["paths"]}
    status = verify.set_signature_status(sm, profile.set_digest, config.trusted_keys, config.allow_unsigned_dev)
    return catalog.set_info(profile.set_digest, sm, pms, arch, status)


def source_info_for(config, profile, dist, arch):
    """The monorepo source set (``config.source == "set"``): its digest from the configuration or the profile, summarised like a set
    with its signature checked. None for other source choices."""
    if config.source != "set":
        return None
    digest = config.source_set or profile.source_set
    if not digest:
        raise catalog.CatalogError("source set requested: set source_set in the configuration (the profile %s names none)" % profile.id)
    src = applymod._sources(None, dist, config.sources)
    sm = src.manifest("sets", digest)
    pms = {d: src.manifest("paths", d) for d in sm["paths"]}
    status = verify.set_signature_status(sm, digest, config.trusted_keys, config.allow_unsigned_dev)
    return catalog.set_info(digest, sm, pms, arch, status)


def machine_ram():
    """Physical memory in bytes (FreeBSD ``hw.physmem``)."""
    out = subprocess.run(["sysctl", "-n", "hw.physmem"], stdout=subprocess.PIPE, text=True).stdout.strip()
    return int(out)


def hash_password(password, run=None):
    """crypt(3) SHA-512 hash of ``password`` from ``openssl passwd -6 -stdin``; the password is only on its standard input."""
    if run is None:
        def run(argv, data):
            r = subprocess.run(argv, input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            if r.returncode:
                raise RuntimeError("openssl passwd failed")
            return r.stdout.decode()
    h = run(["openssl", "passwd", "-6", "-stdin"], (password + "\n").encode()).strip()
    if not cfg.HASH.match(h):
        raise RuntimeError("openssl returned something that is not a crypt hash")
    return h


# ------------------------------------------------------------------ prompters

class PlainPrompter:
    def __init__(self, inp=None, out=None, secret=None):
        self.inp, self.out = inp or sys.stdin, out or sys.stdout
        self.secret = secret or getpass.getpass

    def say(self, text):
        print(text, file=self.out)

    def ask(self, prompt, default=""):
        self.out.write("%s%s: " % (prompt, " [%s]" % default if default else ""))
        self.out.flush()
        line = self.inp.readline()
        if line == "":
            raise Cancelled("end of input")
        return line.strip() or default

    def password(self, prompt):
        return self.secret("%s: " % prompt)

    def yesno(self, prompt, default=False):
        a = self.ask("%s (%s)" % (prompt, "Y/n" if default else "y/N")).lower()
        return default if not a else a.startswith("y")

    def choose(self, prompt, items):
        """``items``: ``[(key, text)]``; returns the chosen key."""
        for n, (_k, t) in enumerate(items, 1):
            self.say("  %d. %s" % (n, t))
        while True:
            a = self.ask(prompt, "1")
            if a.isdigit() and 1 <= int(a) <= len(items):
                return items[int(a) - 1][0]
            self.say("Choose a number from 1 to %d." % len(items))


class DialogPrompter(PlainPrompter):
    """The same questions through ``bsddialog``, which draws on the terminal and answers on its standard output."""

    def __init__(self, binary="bsddialog", run=None):
        super().__init__()
        self.binary, self.run = binary, run or self._run

    def _run(self, argv):
        r = subprocess.run(argv, stdout=subprocess.PIPE)        # stderr stays on the terminal: that is where it draws
        return r.returncode, r.stdout.decode()

    def _dialog(self, *args):
        rc, out = self.run([self.binary, "--stdout"] + list(args))
        if rc != 0:
            raise Cancelled("cancelled")
        return out.strip()

    def say(self, text):
        self._dialog("--msgbox", text, "0", "0")

    def ask(self, prompt, default=""):
        return self._dialog("--inputbox", prompt, "0", "0", default) or default

    def password(self, prompt):
        return self._dialog("--insecure", "--passwordbox", prompt, "0", "0")

    def yesno(self, prompt, default=False):
        args = ["--yesno", prompt, "0", "0"] if default else ["--default-no", "--yesno", prompt, "0", "0"]
        rc, _ = self.run([self.binary] + args)
        return rc == 0

    def choose(self, prompt, items):
        args = ["--menu", prompt, "0", "0", str(len(items))]
        for k, t in items:
            args += [str(k), t]
        return self._dialog(*args)


def _confirmed_password(p, who):
    for _ in range(3):
        a, b = p.password("Password for %s" % who), p.password("Again")
        if a and a == b:
            return hash_password(a)
        p.say("The passwords were empty or did not match.")
    raise Cancelled("no password was set")


def interview(p, disks, profiles, arch, sources=(), trusted_keys=(), chosen=None):
    """Ask what the install needs and return a configuration dict (validated by ``config.parse``). Asks for the disk to be
    erased by name, as the configuration requires."""
    mine = [pr for pr in profiles if pr.arch == arch]
    if not mine:
        raise Cancelled("the catalog has no profile for %s" % arch)
    pid = chosen.id if chosen else p.choose("Profile", [(pr.id, "%s: %s" % (pr.title, pr.description or pr.id)) for pr in mine])
    free = [d for d in disks if not d.in_use and not d.is_install_medium]
    if not free:
        raise Cancelled("no disk is free to install on (every disk is mounted, in a pool, or the install medium)")
    disk = p.choose("Install on which disk? It will be ERASED", [(d.name, "%s  %.0f GiB  %s" % (d.name, d.size / GIB, d.model)) for d in free])
    typed = p.ask("Type the disk name (%s) to confirm that everything on it will be erased" % disk)
    host = p.ask("Host name", "daemonarchy")
    user = p.ask("Your account name")
    out = {"disk": disk, "profile": pid, "confirm_erase": typed, "hostname": host, "sources": list(sources),
           "trusted_keys": list(trusted_keys), "timezone": p.ask("Time zone", "UTC")}
    out["root_password_hash"] = _confirmed_password(p, "root")
    if user:
        out["accounts"] = [{"name": user, "password_hash": _confirmed_password(p, user), "groups": ["wheel"]}]
    if p.yesno("Use DHCP for the network", True) is False:
        out["network"] = {"mode": "static", "interface": p.ask("Interface"), "address": p.ask("Address (e.g. 192.0.2.10/24)"),
                          "gateway": p.ask("Gateway"), "dns": [x for x in p.ask("DNS servers (space separated)").split() if x]}
    if p.yesno("Install the Daemonarchy source tree (the monorepo) in /usr/src", False):
        how = p.choose("Where does the source come from", [("set", "a signed set from the install sources (recommended)"),
                                                            ("git", "a git clone over the network (not signature-checked)")])
        out["source"] = how
        if how == "git":
            out["source_git"] = p.ask("Repository URL (https)")
        elif not (chosen and chosen.source_set):
            out["source_set"] = p.ask("Digest of the source set")
    p.say(PRIVACY)
    out["crash_reporting"] = {"install_failures": p.yesno("Offer to file an issue if the installation fails"),
                              "platform_success": p.yesno("Also offer to file an issue when this hardware installs successfully")}
    return out


def migrate_interview(p, sources=(), trusted_keys=()):
    """Ask where the new /usr/src comes from for a machine that has the old /usr/src and /usr/ports. Returns the migration
    configuration dict (``migrate.migrate_config`` validates it). Nothing is changed by asking."""
    how = p.choose("Where does the monorepo come from", [("set", "a signed set from the sources (recommended)"),
                                                         ("git", "a git clone over the network (not signature-checked)")])
    out = {"source": how, "sources": list(sources), "trusted_keys": list(trusted_keys)}
    if how == "git":
        out["source_git"] = p.ask("Repository URL (https)")
    else:
        out["source_set"] = p.ask("Digest of the source set")
    return out


# ------------------------------------------------------------------ the installs

def run_plan(plan, config, ctx_kwargs, events):
    ctx = applymod.Context(config, events=events, **ctx_kwargs)
    return applymod.Runner(ctx).run(plan)


def prepare(config, disks, arch, ram, catalog_path=None, dist=None, altroot=None, manifest=None, profiles=None, medium="/",
            get=manifests.http_get, prompter=None):
    """Everything an install needs, resolved and checked: the Plan. Raises PlanError, CatalogError, ManifestError, DistError.

    The choice list is ``profiles`` (the interactive choice), else ``catalog_path``, else the medium's ``catalog.json``, else the
    sources'. The manifest is ``manifest`` (an object), else the configuration's ``manifest`` (digest, name, path or URL), else the one the
    profile's catalog entry names (fetched by digest). A manifest is trusted through the verified set that names its digest; an
    unverified one needs ``config.confirm_unverified_manifest`` (or ``prompter``'s yes)."""
    dist = dist or distlib.load()
    media = manifests.Media(medium, config.trusted_keys)
    if profiles is None:
        profiles = load_catalog(config.sources, dist, catalog_path) if catalog_path or not media.profiles else media.profiles
    m = manifest
    if m is None and config.manifest:
        m = manifests.manifest_from_spec(config.manifest, media, config.sources, dist, config.trusted_keys, get)
    if not config.profile:
        if m is not None:
            pid = manifests.profile_for(profiles, arch, m).id
        else:
            d = manifests.default_profile(profiles, arch)
            if d is None:
                raise catalog.CatalogError("the configuration names no profile and the catalog has no single or default one for %s" % arch)
            pid = d.id
        config = dataclasses.replace(config, profile=pid)
    profile = catalog.select_profile(profiles, config.profile, arch)
    if m is None and profile.manifest:
        m = manifests.fetch_manifest(profile.manifest, media, config.sources, dist, config.trusted_keys)
    if m is not None and m.digest != profile.manifest:
        raise manifests.ManifestError("the manifest %s is not the one the catalog names for %s (%s)" % (
            m.digest[:12], profile.id, profile.manifest[:12] or "none"))
    info = set_info_for(profile, config, dist, arch)
    if m is not None:
        manifests.bind(m, info)
        manifests.confirm(m, prompter, config.confirm_unverified_manifest)
    by_name = {d.name: d for d in disks}
    if config.disk not in by_name:
        raise planner.PlanError("no disk %s; found: %s" % (config.disk, ", ".join(sorted(by_name)) or "none"))
    kw = {"altroot": altroot} if altroot else {}
    plan = planner.build_plan(config, by_name[config.disk], profiles, info, arch, ram,
                              source_info=source_info_for(config, profile, dist, arch), **kw)
    if m is not None:
        plan.summary["manifest"] = "%s %s (%s, %s)" % (m.name, m.digest[:12], m.origin, m.trust)
        if m.needs_confirmation:
            plan.warnings.append(m.warning())
    return plan
