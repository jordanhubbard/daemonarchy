# SPDX-License-Identifier: BSD-2-Clause
"""Shared helpers for the fleet scripts: running a command on a worker through whatever ssh invocation the operator gives.

The ssh invocation is a list of arguments up to, and excluding, the remote command (for example ["ssh", "-o", "BatchMode=yes", "HOST"], or the
jump-host form for a VM). Nothing about hosts or keys lives in the repository. Standard library only.
"""
import subprocess
import sys


def after_dashdash(argv):
    """The ssh invocation: everything after an optional leading "--"."""
    a = list(argv)
    if a and a[0] == "--":
        a = a[1:]
    if not a:
        sys.exit("an ssh invocation is needed after --, for example: -- ssh -o BatchMode=yes HOST")
    return a


def ssh(prefix, script, data=None, timeout=None):
    """Run a shell script on the worker. data (bytes) is its standard input. Returns the CompletedProcess; never raises on a nonzero exit."""
    return subprocess.run(list(prefix) + [script], input=data, capture_output=True, timeout=timeout)


def must(proc, what):
    """Stop with a message when a remote step failed."""
    if proc.returncode != 0:
        err = (proc.stderr or b"").decode("utf-8", "replace").strip()[-400:]
        sys.exit("%s failed (exit %d)%s" % (what, proc.returncode, ": " + err if err else ""))
    return proc


def out(proc):
    return (proc.stdout or b"").decode("utf-8", "replace")
