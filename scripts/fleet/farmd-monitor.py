#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""One web page for the whole farm. Reads the untracked fleet/farm.local.json (the file farm.py uses), opens an ssh tunnel to each worker's
farmd (jump hosts and the worker key come from that file and are only passed to ssh, never read or printed), and serves the fleet page;
Ctrl-C closes the tunnels and the server it started. A worker whose tunnel or farmd does not come up is skipped with a warning. Read-only;
pass --controls for drain and cancel buttons.

    farmd-monitor.py [--farm-config FILE] [--listen HOST:PORT] [--controls]     (default page: http://127.0.0.1:8099/)

farmctl is taken from $FARMCTL or the PATH. Standard library only.
"""
import os
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")


def main(argv=None):
    args = list(sys.argv[1:] if argv is None else argv)
    cfg = os.path.join(ROOT, "fleet", "farm.local.json")
    if len(args) >= 2 and args[0] == "--farm-config":
        cfg, args = args[1], args[2:]
    if not os.access(cfg, os.R_OK):
        sys.exit("farmd-monitor: cannot read %s (copy fleet/farm.example.json to fleet/farm.local.json and fill it in)" % cfg)
    ctl = os.environ.get("FARMCTL", "farmctl")
    os.execvp(ctl, [ctl, "fleet", "monitor", "--farm-config", cfg] + args)


if __name__ == "__main__":
    sys.exit(main())
