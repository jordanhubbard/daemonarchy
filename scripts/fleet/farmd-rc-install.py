#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Make the farmd that farmd-deploy.py installed start at boot, using the rc.d script and sudo -n (no password; stops with an error where sudo
needs one). Replaces the hand-started daemon(8) with the rc service, keeping the same state directory.

    farmd-rc-install.py -- SSH-COMMAND...

The rc.d script itself stays a shell script: rc.subr requires it. Standard library only.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fleetlib  # noqa: E402

RC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "system", "farmd-cpp", "etc", "rc.d", "farmd")
PUT_RC = "cat > /tmp/farmd.rc.$$ && sudo -n install -m 555 /tmp/farmd.rc.$$ /usr/local/etc/rc.d/farmd && rm -f /tmp/farmd.rc.$$"
ENABLE_AND_START = r'''set -e; d=$HOME/farmd; u=$(id -un)
sudo -n sysrc farmd_enable=YES farmd_user=$u farmd_dir=$d farmd_config=$d/etc/farmd.json >/dev/null
# stop the hand-started supervisor recorded in its pid file (only that one), then start the service
f=$d/farmd.pid; if [ -f $f ]; then p=$(cat $f); kill $p 2>/dev/null || true; for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $p 2>/dev/null || break; sleep 1; done; rm -f $f; fi
sudo -n service farmd start </dev/null >/dev/null 2>&1
sleep 2; sudo -n service farmd status; $d/bin/farmctl status'''


def main(argv=None):
    prefix = fleetlib.after_dashdash(sys.argv[1:] if argv is None else argv)
    if fleetlib.ssh(prefix, "sudo -n true").returncode != 0:
        sys.exit("farmd-rc-install: passwordless sudo is not available there")
    with open(RC, "rb") as f:
        fleetlib.must(fleetlib.ssh(prefix, PUT_RC, f.read()), "installing the rc script")
    r = fleetlib.ssh(prefix, ENABLE_AND_START)
    sys.stdout.write(fleetlib.out(r))
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
