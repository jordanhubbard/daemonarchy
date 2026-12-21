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
sys.path.insert(0, os.path.join(HERE, "..", "deps"))
import closure as cl  # noqa: E402
import manifest as mf  # noqa: E402
import measure_wrappers as mw  # noqa: E402

DISTRIBUTIONS = ("base", "desktop")
HAS_TARGET = (cl.IMPORTED, cl.SRC_WINS)
WRAPPERS = re.compile(r"tcp_wrappers|libwrap|\btcpd\b|hosts[._]allow|hosts_access", re.I)
MTA = re.compile(r"sendmail|postfix|exim|opensmtpd|smtpd|msmtp|ssmtp|nullmailer|mailwrapper|(?:^|[/:_-])dma(?:$|[/:_-])", re.I)
# Kerberos (MIT krb5, Heimdal, GSSAPI, pam_krb5, kgssapi) is optional, not default (operator decision 2026-12-21).
KRB5 = re.compile(r"krb5|kerberos|heimdal|gssapi|kgss|gssd|rpcsec_gss|pam_ksu|libcom_err|libkadm5|libk5crypto|libgssrpc|kdc\b|kadmin", re.I)
KRB5_ENABLED = re.compile(r'^\s*(?:kdc|kadmind|kpasswdd|kfd|ipropd_master|ipropd_slave|gssd)_enable="?YES', re.I)
PAM_KRB5 = re.compile(r"^\s*[^#\s].*pam_krb5")
# Python is optional (operator decision 2026-12-21): no default entry is a Python port or needs one at run time.
PYTHON_ORIGIN = re.compile(r"^(?:lang/python\d*|[a-z0-9-]+/py-[^/]+)$")
PYTHON_USES = re.compile(r"^USES[+:]?=.*?\bpython(?::([^\s]*))?(?=\s|$)", re.M)


def uses_python_at_run_time(text):
    """Unconditional USES=python (outside .if blocks, as the dependency scan does) without an argument, or with run or both;
    python:build, :test and :env do not count."""
    depth = 0
    for line in text.split("\n"):
        if re.match(r"^\.\s*(if|for|ifdef|ifndef|ifmake)\b", line):
            depth += 1
        elif re.match(r"^\.\s*(endif|endfor)\b", line):
            depth = max(0, depth - 1)
        elif not depth:
            m = PYTHON_USES.match(line)
            if m:
                kinds = set(m.group(1).split(",")) if m.group(1) else set()
                if not kinds & {"build", "test", "env"} or kinds & {"run", "both"}:
                    return True
    return False
SHARE_MK = re.compile(r"share/mk|/mk:|bsd\.[a-z.]*\.mk")
CONFIG_DIRS = ("overlay", "overlay-1.7", "profiles", "release")
# Default configuration files of the base system (in the packages): no MTA service or mail-dependent job may be enabled
# in them, and nothing may ask for tcp_wrappers.
DEFAULT_CONFIGS = ("pkgs/sysutils/rc/rc.conf", "pkgs/sysutils/periodic/periodic.conf", "pkgs/sysutils/rc/rc.d/inetd")
MAIL_ENABLED = re.compile(r'^\s*(sendmail_\w*enable|daily_(?:clean_hoststat|backup_aliases|status_mailq|status_mail_rejects|queuerun)_enable)="?YES', re.I)
MAIL_OUTPUT = re.compile(r'^\s*(?:daily|weekly|monthly)(?:_status_security)?_output="?(?!/)\w', re.I)
INETD_WRAP = re.compile(r'^\s*inetd_flags="[^"]*-\w*[wW]')
# Default accounts and mtree specs must not create MTA users or directories (the optional MTA component adds them).
ACCOUNT_FILES = ("pkgs/core/etc/master.passwd", "pkgs/core/etc/group")
MTREE_FILES = ("pkgs/core/etc/mtree/BSD.root.dist", "pkgs/core/etc/mtree/BSD.var.dist")
MTA_ACCOUNT = re.compile(r"^\s*(?:smmsp|mailnull)[:\s]")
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


def world_krb5_members(tree):
    """//:world labels that are Kerberos or GSSAPI (the krb5 tree, pam_krb5, kgssapi)."""
    try:
        with open(os.path.join(tree, "build/world_members.bzl"), encoding="utf-8") as f:
            labels = re.findall(r'^\s*"(//[^"]+)"', f.read(), re.M)
    except OSError:
        return []
    return sorted({l for l in labels if KRB5.search(l) and "/tests" not in l})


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


def python_runtime(ports_tree, origin, memo):
    """The Python origin that `origin` needs at run time (RUN_DEPENDS, LIB_DEPENDS or USES=python), through its run dependencies, or None."""
    seen, todo = {origin}, [origin]
    while todo:
        o = todo.pop()
        if PYTHON_ORIGIN.match(o):
            return o
        if o in memo:
            if memo[o]:
                return memo[o]
            continue
        mk = os.path.join(ports_tree, o, "Makefile")
        d = mw.makefile_deps(mk, True, False)
        if not d:
            continue
        try:
            with open(mk, encoding="utf-8", errors="replace") as f:
                if uses_python_at_run_time(f.read()):
                    return o + " (USES=python)"
        except OSError:
            pass
        for dep in sorted(d[0] - seen):
            seen.add(dep)
            todo.append(dep)
    memo[origin] = None
    return None


def read_python_allowlist(path):
    """ref -> reason. One `ref<TAB>why` per line: a default desktop component that needs Python, as a reviewable exception."""
    out = {}
    if path and os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for n, line in enumerate(f, 1):
                if not line.strip() or line.startswith("#"):
                    continue
                ref, _, why = line.partition("\t")
                if not why.strip():
                    raise SystemExit("%s:%d: an allowlist entry needs a reason" % (path, n))
                out[ref.strip()] = why.strip()
    return out


def python_problems(entries, ports_tree, allow):
    """Base (and anything in it) may have no Python. A desktop-only default may need Python only through the allowlist, and
    Python itself (python3, py-*) is a desktop root only while the allowlist is not empty."""
    problems, memo, uses = [], {}, set()
    for ref in sorted(entries):
        name = ref.split(":", 1)[-1]
        in_base = any(w.startswith("base/") for w in entries[ref])
        if ref.startswith("port:") and PYTHON_ORIGIN.match(name):
            if in_base:
                problems.append("default entry %s is Python in the base set: base has no Python (operator decision)" % ref)
            elif not allow:
                problems.append("default entry %s is Python but the desktop Python allowlist is empty: remove it or allow a component" % ref)
        elif ref.startswith("port:") and ports_tree:
            hit = python_runtime(ports_tree, name, memo)
            if hit and in_base:
                problems.append("default base entry %s needs Python at run time through %s (base has no Python)" % (ref, hit))
            elif hit and ref not in allow:
                problems.append("default desktop entry %s needs Python at run time through %s: add it to the Python allowlist with a reason, or drop the need" % (ref, hit))
            elif hit:
                uses.add(ref)
    for ref in sorted(set(allow) - set(entries)):
        problems.append("%s is in the Python allowlist but is not a default entry: remove it" % ref)
    for ref in sorted(set(allow) & {r for r in entries if any(w.startswith("base/") for w in entries[r])}):
        problems.append("%s is in the Python allowlist but is in the base set (no Python allowed there)" % ref)
    if ports_tree:
        for ref in sorted(set(allow) & set(entries) - uses):
            problems.append("%s is in the Python allowlist but no run-time Python need was found: remove it" % ref)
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
            elif KRB5_ENABLED.search(line):
                what = "starts a Kerberos or GSSAPI daemon by default (Kerberos is optional)"
            elif INETD_WRAP.search(line):
                what = "passes -w/-W (tcp_wrappers) to inetd (not part of 1.7)"
            elif WRAPPERS.search(line) and not line.lstrip().startswith("#"):
                what = "expects tcp_wrappers (not part of 1.7)"
            if what:
                problems.append("%s:%d %s: %s" % (rel, i, what, line.strip()[:80]))
    for rel in ACCOUNT_FILES + MTREE_FILES:
        try:
            with open(os.path.join(tree, rel), encoding="utf-8") as f:
                for i, line in enumerate(f, 1):
                    first = line.split()[0] if line.split() else ""
                    if MTA_ACCOUNT.search(line):
                        problems.append("%s:%d defines an MTA account by default (smmsp, mailnull are optional): %s" % (rel, i, line.strip()[:60]))
                    elif rel in MTREE_FILES and (first == "dma" or (first == "mail" and rel.endswith("BSD.root.dist"))):
                        problems.append("%s:%d creates an MTA directory by default (/etc/mail, /etc/dma, /var/spool/dma are optional): %s" % (rel, i, line.strip()[:60]))
        except OSError:
            continue
    pamd = os.path.join(tree, "pkgs/devel/libpam/pam.d")
    for fn in sorted(os.listdir(pamd)) if os.path.isdir(pamd) else []:
        try:
            with open(os.path.join(pamd, fn), encoding="utf-8") as f:
                for i, line in enumerate(f, 1):
                    if PAM_KRB5.search(line):
                        problems.append("pkgs/devel/libpam/pam.d/%s:%d enables pam_krb5 by default (Kerberos is optional)" % (fn, i))
        except (UnicodeDecodeError, OSError):
            continue
    return problems


def check(tree, manifest_dir, pending_path, ports_tree=None, allow_path=None):
    """Return (problems, states) where states maps each default ref to (state, detail, pending reason or None)."""
    inp = cl.Inputs(tree)
    entries = default_entries(manifest_dir)
    pending = read_pending(pending_path)
    problems, states = [], {}
    for ref, where in sorted(entries.items()):
        st, detail = target_state(inp, ref)
        has = st in HAS_TARGET
        if KRB5.search(ref.split(":", 1)[-1]):
            problems.append("default entry %s is Kerberos or GSSAPI: optional only (operator decision)" % ref)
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
    for label in world_krb5_members(tree):
        problems.append("//:world member %s is Kerberos or GSSAPI in the default set (operator decision: optional); add it to build/world_exclusions.txt" % label)
    for ref in sorted(set(pending) - set(entries) - set(members)):
        problems.append("%s is in %s but is not a default entry of base or desktop: remove it" % (ref, os.path.basename(pending_path)))
    problems.extend(wrapper_problems(tree, manifest_dir))
    problems.extend(default_config_problems(tree))
    problems.extend(python_problems(entries, ports_tree, read_python_allowlist(allow_path or os.path.join(tree, "build/closure/python-allowlist.txt"))))
    return problems, states


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--tree", default=".")
    ap.add_argument("--manifests", default=None)
    ap.add_argument("--pending", default=None)
    ap.add_argument("--ports-tree", default=None, help="a ports tree (/usr/ports): also check run-time Python dependencies of port entries")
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
    problems, states = check(a.tree, mdir, pend, a.ports_tree)
    have = sum(1 for s in states.values() if s[0] in HAS_TARGET)
    states = {k: v for k, v in states.items() if not k.startswith("world-member:")}
    print("%d default entries: %d with a target, %d pending (listed), %d problems" % (
        len(states), have, sum(1 for s in states.values() if s[2]), len(problems)))
    for p in problems:
        print("  " + p)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
