#!/usr/bin/env python3
"""Writes cc/testdata/plan/<case>/ from the Python engine (daemonarchy_install): the inputs of `plan` and what it prints. The C++ engine's
plan_test compares its own output with these files. Run from the repository root: python3 -I pkgs/sysutils/daemonarchy-install/cc/testdata/gen_golden.py
(a test-host tool; nothing here is shipped)."""
import json, os, pathlib, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parents[5]
ENG = ROOT / "pkgs/sysutils/daemonarchy-install"
OUT = pathlib.Path(__file__).resolve().parent / "plan"
SET, SET2 = "a" * 64, "b" * 64
HASH = "$6$salt$" + "x" * 40
KEY = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIexample alice@example"
GIB = 1 << 30
base_cfg = {"disk": "nda0", "profile": "base", "confirm_erase": "nda0", "hostname": "box", "timezone": "Europe/Berlin", "root_password_hash": HASH,
            "accounts": [{"name": "alice", "password_hash": HASH, "ssh_keys": [KEY], "groups": ["wheel"]}],
            "sources": ["discover", "https://cache.example/dist"], "trusted_keys": ["daemonarchy-release-1:AAAA+/=="]}
catalog = {"format": "daemonarchy-profiles/1", "profiles": [
    {"id": "base", "title": "Base system", "arch": "amd64", "set": SET, "abi": "freebsd16.0-amd64-x", "min_disk_gib": 16, "default": True},
    {"id": "base-arm", "title": "Base system (arm64)", "arch": "aarch64", "set": SET2, "abi": "freebsd16.0-aarch64-x"},
    {"id": "desktop", "title": "Desktop", "arch": "amd64", "set": SET, "desktop": True, "min_ram_mib": 4096}]}
disks = {"disks": [{"name": "nda0", "size": 256 * GIB, "model": "TestDisk", "partitions": []}, {"name": "da0", "size": 64 * GIB, "removable": True},
                   {"name": "da1", "size": 64 * GIB, "is_install_medium": True}, {"name": "ada0", "size": 20 * GIB},
                   {"name": "nda1", "size": 128 * GIB, "partitions": [{"name": "nda1p1", "size": GIB, "kind": "efi", "mountpoint": "/mnt/x"}]}]}
setinfo = {"digest": SET, "name": "base", "version": "1.7.0", "paths": 120, "nar_bytes": 3 * GIB, "arch": "amd64", "abi": "freebsd16.0-amd64-x",
           "signature": "verified"}
def case(name, cfg=None, arch="amd64", ram=8192, info=None, cat=None, dsk=None, extra=()):
    d = OUT / name
    d.mkdir(parents=True, exist_ok=True)
    c = dict(base_cfg); c.update(cfg or {})
    si = dict(setinfo); si.update(info or {})
    for fn, v in (("config.json", c), ("disks.json", dsk or disks), ("catalog.json", cat or catalog), ("setinfo.json", si)):
        (d / fn).write_text(json.dumps(v, indent=1, sort_keys=True))
    (d / "args").write_text("%s %d" % (arch, ram))
    for kind, flag in (("txt", []), ("json", ["--json"])):
        r = subprocess.run([sys.executable, "-m", "daemonarchy_install", "plan", "--config", str(d / "config.json"), "--disks", str(d / "disks.json"),
                            "--catalog", str(d / "catalog.json"), "--set-info", str(d / "setinfo.json"), "--arch", arch, "--ram-mib", str(ram)] + flag,
                           cwd=ENG, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env={"PATH": os.environ["PATH"], "PYTHONPATH": str(ENG)})
        (d / ("expected." + kind)).write_text(r.stdout)
        (d / ("expected.%s.err" % kind)).write_text(r.stderr.replace(str(d), "DIR"))
        (d / ("expected.%s.rc" % kind)).write_text("%d\n" % r.returncode)
case("base")
case("arm", {"profile": "base-arm", "swap_mib": 0}, arch="aarch64", info={"digest": SET2, "arch": "aarch64", "abi": "freebsd16.0-aarch64-x"})
case("static", {"network": {"mode": "static", "interface": "em0", "address": "10.0.0.5/24", "gateway": "10.0.0.1", "dns": ["10.0.0.1"]}, "compression": "zstd-3", "pool": "tank", "boot_environment": "main"})
case("git", {"source": "git", "source_git": "https://example.org/daemonarchy.git"})
case("removable", {"disk": "da0", "confirm_erase": "da0", "swap_mib": 20000})
case("unsigned-dev", {"allow_unsigned_dev": True}, info={"signature": "unsigned-dev", "name": "base-partial"})
case("refuse-unsigned", {}, info={"signature": "unverified"})
case("refuse-ram", {}, ram=1024)
case("refuse-medium", {"disk": "da1", "confirm_erase": "da1"})
case("refuse-mounted", {"disk": "nda1", "confirm_erase": "nda1"})
case("refuse-confirm", {"confirm_erase": ""})
case("refuse-small", {"disk": "ada0", "confirm_erase": "ada0"})
case("refuse-nodisk", {"disk": "nvd9", "confirm_erase": "nvd9"})
case("refuse-profile", {"profile": "nope"})
case("refuse-wrongarch", {"profile": "base-arm"})
case("refuse-config", {"hostname": "bad_host"})
case("refuse-field", {"bogus": 1})
case("refuse-hash", {"root_password_hash": "hunter2"})
case("refuse-set", {}, info={"digest": SET2})
case("refuse-manifest", {}, cat={**catalog, "profiles": [dict(catalog["profiles"][0], manifest="c" * 64)] + catalog["profiles"][1:]})
