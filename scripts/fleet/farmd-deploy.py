#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Install or refresh farmd on one worker as the ssh user (no sudo needed), bound to 127.0.0.1:7391, and verify it.

    farmd-deploy.py [--install-only] NODE MAXRUN BINDIR -- SSH-COMMAND...

BINDIR holds farmd, farmctl (built for the worker's ABI) and, optionally, VERSION (the release name farmd reports). SSH-COMMAND is the whole
ssh invocation up to and excluding the remote command, e.g. "ssh -o BatchMode=yes HOST" or the jump-host form for a VM. farmd runs under
daemon(8), which restarts it; its state stays in ~/farmd/state, so a running task survives a redeploy (shutdown_tasks=keep re-adopts it).
--install-only lays the files and the config down and stops there (no restart).

The restart commands detach their standard streams: a daemon that inherits the ssh session's output keeps the session open for ever.
Standard library only.
"""
import argparse
import io
import os
import sys
import tarfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fleetlib  # noqa: E402

ETC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "system", "farmd-cpp", "etc")

INSTALL_FILES = "mkdir -p ~/farmd/bin ~/farmd/etc ~/farmd/state && tar xf - -C ~/farmd/bin && chmod 755 ~/farmd/bin/*"
INSTALL_CONFIG = 'sed "s|@HOME@|$HOME|g" > ~/farmd/etc/farmd.json.new && mv ~/farmd/etc/farmd.json.new ~/farmd/etc/farmd.json'
RC_ACTIVE = 'test -x /usr/local/etc/rc.d/farmd && sudo -n true && [ "$(sysrc -n farmd_enable 2>/dev/null)" = YES ]'
RC_RESTART = "sudo -n service farmd restart </dev/null >/dev/null 2>&1; sleep 2; $HOME/farmd/bin/farmctl status"
STOP_OLD = ('f=$HOME/farmd/farmd.pid; if [ -f $f ]; then p=$(cat $f); kill $p 2>/dev/null || true; '
            'for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $p 2>/dev/null || break; sleep 1; done; fi\n')
DAEMON_START = ("cd $HOME/farmd && daemon -r -R 5 -P $f -o $HOME/farmd/farmd.log $HOME/farmd/bin/farmd-run $HOME/farmd "
                "$HOME/farmd/etc/farmd.json </dev/null >/dev/null 2>&1\nsleep 2; $HOME/farmd/bin/farmctl status")


def make_tar(bindir):
    names = ["farmd", "farmctl"]
    if os.path.isfile(os.path.join(bindir, "VERSION")):
        names.append("VERSION")   # a VERSION beside the binaries makes farmd report the release it is
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w") as t:
        for n in names:
            t.add(os.path.join(bindir, n), arcname=n)
        t.add(os.path.join(ETC, "farmd-run"), arcname="farmd-run")
    return buf.getvalue()


def render_config(node, maxrun):
    with open(os.path.join(ETC, "farmd.worker.json"), encoding="utf-8") as f:
        return f.read().replace("@NODE@", node).replace("@MAXRUN@", str(maxrun)).encode("utf-8")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--install-only", action="store_true")
    ap.add_argument("node")
    ap.add_argument("maxrun", type=int)
    ap.add_argument("bindir")
    ap.add_argument("ssh", nargs=argparse.REMAINDER)
    a = ap.parse_args(argv)
    prefix = fleetlib.after_dashdash(a.ssh)
    for n in ("farmd", "farmctl"):
        if not os.path.isfile(os.path.join(a.bindir, n)):
            sys.exit("%s has no %s" % (a.bindir, n))
    fleetlib.must(fleetlib.ssh(prefix, INSTALL_FILES, make_tar(a.bindir)), "installing the binaries")
    fleetlib.must(fleetlib.ssh(prefix, INSTALL_CONFIG, render_config(a.node, a.maxrun)), "installing the config")
    if a.install_only:
        print("installed (not started)")
        return 0
    # Where the rc.d service is installed (farmd-rc-install.py), refresh through it; otherwise use the hand-started daemon(8).
    if fleetlib.ssh(prefix, RC_ACTIVE).returncode == 0:
        r = fleetlib.ssh(prefix, RC_RESTART)
    else:
        r = fleetlib.ssh(prefix, STOP_OLD + DAEMON_START)
    sys.stdout.write(fleetlib.out(r))
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
