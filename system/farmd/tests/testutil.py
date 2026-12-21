# SPDX-License-Identifier: BSD-2-Clause
import os, sys, tempfile, time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from farmd import auth, config, service  # noqa: E402

CLIENT = {"name": "alice", "scopes": ["admin"], "kinds": ["*"]}
KINDS = {"echo": {"argv": ["/bin/echo"], "description": "echo"},
         "sleep": {"argv": ["/bin/sleep"], "arg_pattern": r"[0-9.]+", "max_args": 1},
         "sh": {"argv": ["/bin/sh", "-c"], "max_args": 1}}


def make_cfg(state_dir, **over):
    d = {"state_dir": state_dir, "listen": "127.0.0.1:0", "kinds": KINDS, "start_settle": 0, "tick": 0.05,
         "kill_grace": 0.5, "limit_check": 0.1, "shutdown_tasks": "stop", "max_running": 4, "node": "test"}
    d.update(over)
    return config.load(d)


class Util:
    """Injected utilization."""
    def __init__(self, v=0.0):
        self.v = v

    def __call__(self):
        return {"cpu": self.v, "mem": 0.0, "disk": 0.0, "max": self.v}


def wait_for(fn, timeout=20.0):
    end = time.time() + timeout
    while time.time() < end:
        r = fn()
        if r:
            return r
        time.sleep(0.02)
    raise AssertionError("timed out")


def free_port():
    import socket
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p
