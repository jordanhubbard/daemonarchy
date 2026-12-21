#!/usr/bin/env python3
"""Every default entry of the base and desktop manifests must have a build target (DIST-002).

    check_targets.py --tree DIR [--manifests DIR] [--pending FILE] [--write-pending]

The default set of a distribution is what its manifest lists in ``roots`` (required and enabled by default) plus the roots
of components that are ``default: true``, for each architecture, for ``base`` and ``desktop``. Optional entries (``optional``,
components that are not default) are installed later by the app installation workflow and are not checked here.

Two operator decisions (2026-12-21) are checked the same way: no local MTA (sendmail, dma, mailwrapper, postfix and the like) is in
a default set, and share/mk (bsd.*.mk) is optional, not default. A default ref that names one fails; so does a //:world member that
is one (the base manifest's ``world:members`` is a default root). Such members are listed in ``pending-targets.txt`` as
``world-member:LABEL`` until the world stops building them into the default image.

A default ref has a target when the closure tool says ``imported`` (the BUILD file with the target is in the tree) or
``src-wins`` (a source component provides it). ``world:members`` needs build/world_members.bzl to list members.
Gaps that exist today are listed, with a reason, in ``pending-targets.txt``; the check fails when

  * a default ref has no target and is not in that list (a new default entry needs its target first),
  * a ref in that list now has a target, or is no longer a default entry (delete the line: the list only shrinks).

It also fails when any manifest ref, or any default configuration under overlay*, profiles or release, expects tcp_wrappers
(libwrap, tcpd, hosts.allow): tcp_wrappers is not part of 1.7.  Standard library only.
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import closure as cl  # noqa: E402
import manifest as mf  # noqa: E402

DISTRIBUTIONS = ("base", "desktop")
HAS_TARGET = (cl.IMPORTED, cl.SRC_WINS)
WRAPPERS = re.compile(r"tcp_wrappers|libwrap|\btcpd\b|hosts[._]allow|hosts_access", re.I)
MTA = re.compile(r"sendmail|postfix|exim|opensmtpd|smtpd|msmtp|ssmtp|nullmailer|mailwrapper|(?:^|[/:_-])dma(?:$|[/:_-])", re.I)
SHARE_MK = re.compile(r"share/mk|/mk:|bsd\.[a-z.]*\.mk")
CONFIG_DIRS = ("overlay", "overlay-1.7", "profiles", "release")
# Default configuration files of the base system (in the packages): no MTA service or mail-dependent job may be enabled
# in them, and nothing may ask for tcp_wrappers.
DEFAULT_CONFIGS = ("pkgs/sysutils/rc/rc.conf", "pkgs/sysutils/periodic/periodic.conf", "pkgs/sysutils/rc/rc.d/inetd")
MAIL_ENABLED = re.compile(r'^\s*(sendmail_\w*enable|daily_(?:clean_hoststat|backup_aliases|status_mailq|status_mail_rejects|queuerun)_enable)="?YES', re.I)
MAIL_OUTPUT = re.compile(r'^\s*(?:daily|weekly|monthly)(?:_status_security)?_output="?(?!/)\w', re.I)
INETD_WRAP = re.compile(r'^\s*inetd_flags="[^"]*-\w*[wW]')
SKIP_SUFFIX = (".md", ".png", ".jpg", ".gz", ".xz", ".iso")


def default_entries(manifest_dir):
    """{ref: sorted list of 'dist/arch'} for every default ref of the required distributions."""
    finder = mf.Finder([manifest_dir])
    out = {}
    for name in DISTRIBUTIONS:
        for arch in mf.ARCHES:
            res = mf.resolve(finder, name, arch)
            for root in res["roots"]:
                out.setdefault(root["ref"], set()).add("%s/%s" % (name, arch))
    return {k: sorted(v) for k, v in out.items()}


def all_manifest_refs(manifest_dir):
    """Every ref a manifest names anywhere, including optional, components, exclude and build dependencies."""
    refs = set()
    for fn in sorted(os.listdir(manifest_dir)):
        if not fn.endswith(mf.SUFFIX):
            continue
        m = mf.load(os.path.join(manifest_dir, fn))
        for key in ("roots", "optional", "build_dependencies"):
            refs.update(r["ref"] for r in m.get(key, []))
        for c in m.get("components", []):
            refs.update(r["ref"] for r in c.get("roots", []))
        refs.update(m.get("exclude", []))
    return refs


def target_state(inp, ref):
    if ref == "world:members":
        path = os.path.join(inp.tree, "build/world_members.bzl")
        try:
            with open(path, encoding="utf-8") as f:
                n = len(re.findall(r'^\s*"//', f.read(), re.M))
        except OSError:
            return cl.MISSING, "build/world_members.bzl is not in the tree"
        return (cl.IMPORTED, "%d members" % n) if n else (cl.MISSING, "build/world_members.bzl lists no member")
    return cl.eval_ref(inp, ref)


def world_mta_members(tree):
    """//:world labels that are a local MTA (mailwrapper dispatches to one, so it counts)."""
    try:
        with open(os.path.join(tree, "build/world_members.bzl"), encoding="utf-8") as f:
            labels = re.findall(r'^\s*"(//[^"]+)"', f.read(), re.M)
    except OSError:
        return []
    return sorted({l for l in labels if MTA.search(l) and "/tests" not in l})


def read_pending(path):
    out = {}
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for n, line in enumerate(f, 1):
                line = line.rstrip("\n")
                if not line.strip() or line.startswith("#"):
                    continue
                ref, _, why = line.partition("\t")
                if not why.strip():
                    raise SystemExit("%s:%d: a pending entry needs a reason" % (path, n))
                out[ref.strip()] = why.strip()
    return out


def wrapper_problems(tree, manifest_dir):
    problems = []
    for ref in sorted(all_manifest_refs(manifest_dir)):
        if WRAPPERS.search(ref):
            problems.append("manifest ref %s: tcp_wrappers is not part of 1.7" % ref)
    for d in CONFIG_DIRS:
        for base, _, files in os.walk(os.path.join(tree, d)):
            for fn in files:
                if fn.endswith(SKIP_SUFFIX):
                    continue
                p = os.path.join(base, fn)
                if WRAPPERS.search(fn):
                    problems.append("%s is a tcp_wrappers file (not part of 1.7)" % os.path.relpath(p, tree))
                    continue
                try:
                    with open(p, encoding="utf-8") as f:
                        for i, line in enumerate(f, 1):
                            if WRAPPERS.search(line):
                                problems.append("%s:%d expects tcp_wrappers (not part of 1.7): %s" % (os.path.relpath(p, tree), i, line.strip()[:80]))
                                break
                except (UnicodeDecodeError, OSError):
                    continue
    return problems


def default_config_problems(tree):
    """Default rc.conf and periodic.conf must not start or call an MTA, mail reports, or ask for libwrap."""
    problems = []
    for rel in DEFAULT_CONFIGS:
        try:
            with open(os.path.join(tree, rel), encoding="utf-8") as f:
                lines = list(f)
        except OSError:
            continue  # not a full checkout
        for i, line in enumerate(lines, 1):
            what = None
            if MAIL_ENABLED.search(line):
                what = "enables a sendmail or mail-queue job by default (no MTA in 1.7 base)"
            elif MAIL_OUTPUT.search(line):
                what = "mails periodic output by default (use a /var/log file)"
            elif INETD_WRAP.search(line):
                what = "passes -w/-W (tcp_wrappers) to inetd (not part of 1.7)"
            elif WRAPPERS.search(line) and not line.lstrip().startswith("#"):
                what = "expects tcp_wrappers (not part of 1.7)"
            if what:
                problems.append("%s:%d %s: %s" % (rel, i, what, line.strip()[:80]))
    return problems


def check(tree, manifest_dir, pending_path):
    """Return (problems, states) where states maps each default ref to (state, detail, pending reason or None)."""
    inp = cl.Inputs(tree)
    entries = default_entries(manifest_dir)
    pending = read_pending(pending_path)
    problems, states = [], {}
    for ref, where in sorted(entries.items()):
        st, detail = target_state(inp, ref)
        has = st in HAS_TARGET
        if MTA.search(ref.split(":", 1)[-1]) or SHARE_MK.search(ref):
            problems.append("default entry %s is a local MTA or share/mk: optional only (operator decision)" % ref)
        states[ref] = (st, detail, pending.get(ref))
        if has and ref in pending:
            problems.append("%s now has a target (%s): remove it from %s" % (ref, detail, os.path.basename(pending_path)))
        elif not has and ref not in pending:
            problems.append("default entry %s (%s) has no target: %s - %s" % (ref, ", ".join(where), st, detail))
    members = {"world-member:" + l: l for l in world_mta_members(tree)} if "world:members" in entries else {}
    for key, label in sorted(members.items()):
        states[key] = ("local-mta", label, pending.get(key))
        if key not in pending:
            problems.append("//:world member %s is a local MTA in the default set (operator decision: optional)" % label)
    for ref in sorted(set(pending) - set(entries) - set(members)):
        problems.append("%s is in %s but is not a default entry of base or desktop: remove it" % (ref, os.path.basename(pending_path)))
    problems.extend(wrapper_problems(tree, manifest_dir))
    problems.extend(default_config_problems(tree))
    return problems, states


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--tree", default=".")
    ap.add_argument("--manifests", default=None)
    ap.add_argument("--pending", default=None)
    ap.add_argument("--write-pending", action="store_true", help="rewrite the pending list from the current state (review the diff)")
    a = ap.parse_args(argv)
    mdir = a.manifests or os.path.join(a.tree, "profiles")
    pend = a.pending or os.path.join(a.tree, "build/closure/pending-targets.txt")
    if a.write_pending:
        inp = cl.Inputs(a.tree)
        old = read_pending(pend)
        lines = ["# Default manifest entries that have no build target yet (DIST-002). One per line: ref<TAB>reason.",
                 "# The list only shrinks: check_targets.py fails when an entry gains a target or stops being a default entry.", ""]
        for label in world_mta_members(a.tree):
            lines.append("world-member:%s\t%s" % (label, old.get("world-member:" + label) or "local MTA built into //:world; must become optional"))
        for ref in sorted(default_entries(mdir)):
            st, detail = target_state(inp, ref)
            if st not in HAS_TARGET:
                lines.append("%s\t%s" % (ref, old.get(ref) or "no package in the tree yet (%s)%s" % (st, "; belongs under //drivers" if ref.startswith("port:") and cl.is_kmod(ref[5:]) else "")))
        with open(pend, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
        print("wrote %s" % pend)
        return 0
    problems, states = check(a.tree, mdir, pend)
    have = sum(1 for s in states.values() if s[0] in HAS_TARGET)
    states = {k: v for k, v in states.items() if not k.startswith("world-member:")}
    print("%d default entries: %d with a target, %d pending (listed), %d problems" % (
        len(states), have, sum(1 for s in states.values() if s[2]), len(problems)))
    for p in problems:
        print("  " + p)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
