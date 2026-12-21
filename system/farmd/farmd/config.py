# SPDX-License-Identifier: BSD-2-Clause
"""Configuration: JSON file, validated, with safe defaults."""
import copy, json, os, stat

DEFAULTS = {
    "node": "node",
    "listen": "127.0.0.1:7391",
    "unix_socket": None,
    "tls": {"cert": None, "key": None, "client_ca": None},
    "allow_plaintext_nonloopback": False,
    "state_dir": "/var/db/farmd",
    "tokens_file": "/usr/local/etc/farmd/tokens.json",
    "thresholds": {"run": 0.80, "reject": 0.95},
    "max_backlog": 64,
    "max_running": None,
    "retry_after": 30,
    "start_settle": 1.0,
    "tick": 0.5,
    "kill_grace": 5.0,
    "limit_check": 1.0,
    "disk_budget_bytes": None,
    "metrics": ["cpu", "mem", "disk"],
    "limits": {"wall_seconds": 7200, "cpu_seconds": 7200, "mem_bytes": 8 << 30, "disk_bytes": 8 << 30,
               "log_bytes": 16 << 20, "max_inputs_bytes": 1 << 20},
    "default_limits": {"wall_seconds": 3600, "cpu_seconds": 3600, "mem_bytes": 2 << 30, "disk_bytes": 2 << 30,
                       "log_bytes": 4 << 20},
    "gc": {"max_age_seconds": 3 * 86400, "max_total_bytes": 32 << 30, "interval": 300},
    "run_as": None,
    "allow_root_tasks": False,
    "allow_shell": False,
    "env_path": "/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin",
    "kinds": {},
    "update": {"url": None, "allowed_signers": None, "signer_identity": "farmd-release", "pinned_digests": None,
               "drain": False, "max_attempts": 2, "keep": 3, "interval": 3600, "install_root": None},
}


def _jload(path):
    with open(path) as f:
        return json.load(f)


def _merge(base, over):
    out = dict(base)
    for k, v in over.items():
        if k not in base:
            raise ValueError("unknown config key %r" % k)
        out[k] = _merge(base[k], v) if isinstance(base[k], dict) and isinstance(v, dict) and base[k] else v
    return out


def load(path_or_dict):
    over = path_or_dict if isinstance(path_or_dict, dict) else _jload(path_or_dict)
    cfg = copy.deepcopy(_merge(DEFAULTS, copy.deepcopy(over)))
    t = cfg["thresholds"]
    if not (0 < t["run"] <= t["reject"] <= 1.0):
        raise ValueError("need 0 < thresholds.run <= thresholds.reject <= 1")
    if not cfg["metrics"] or not set(cfg["metrics"]) <= {"cpu", "mem", "disk"}:
        raise ValueError("metrics must be a non-empty subset of cpu, mem, disk")
    if cfg["max_backlog"] < 0:
        raise ValueError("max_backlog must be >= 0")
    if not cfg["listen"] and not cfg["unix_socket"]:
        raise ValueError("need listen or unix_socket")
    if cfg["max_running"] is None:
        cfg["max_running"] = max(1, os.cpu_count() or 1)
    for name, k in cfg["kinds"].items():
        if not name or not all(c.isalnum() or c in "-_." for c in name):
            raise ValueError("bad kind name %r" % name)
        if not k.get("argv") or not os.path.isabs(k["argv"][0]):
            raise ValueError("kind %r needs an absolute argv[0]" % name)
    if cfg["allow_shell"]:
        cfg["kinds"].setdefault("shell", {"argv": ["/bin/sh", "-c"], "max_args": 1, "description": "arbitrary shell (operator enabled)"})
    return cfg


def is_loopback(host):
    return host in ("127.0.0.1", "::1", "localhost") or host.startswith("127.")


def split_listen(s):
    host, _, port = s.rpartition(":")
    return host.strip("[]") or "127.0.0.1", int(port)


def check_secret_file(path):
    """A secret file must be a regular file with no group/other access and owned by the running user."""
    st = os.stat(path)
    if not stat.S_ISREG(st.st_mode) or st.st_mode & 0o077:
        raise PermissionError("%s must be a regular file with mode 0600" % path)
    if st.st_uid != os.geteuid():
        raise PermissionError("%s must be owned by the running user" % path)
