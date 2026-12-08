"""Native disposable-image control: preflight failure must persist installer facts.

This invokes the exact shipped installer once with an absent configuration, so
it exits before loading disk-layout code or selecting an installation target.
The only intended persistent writes are to this QA image's own trace partition.
It is not a successful installation, reset test or physical qualification.
"""

from pathlib import Path
import hashlib
import json
import os
import re
import signal
import stat
import subprocess
import sys
import time

CONTEXT = Path("/tmp/daemonarchy-disposable-media-qa-context.json")
OUTPUT = Path("/tmp/daemonarchy-installer-preflight-control-result.json")
ABSENT = Path("/tmp/daemonarchy-preflight-absent-20261204.conf")
TRACE = Path("/tmp/daemonarchy-install-trace.jsonl")
COMMIT = "95f4c04003f18da423fb8d15a25cae012bead0ff"
SERIAL = "DA16TRACEQA1204"
EXPECTED = {
    "/usr/local/libexec/daemonarchy-installer/install": "1f0acc27abd5d7b8b969012bd6b4043f9cb6bb479808c631043690f3e281da7b",
    "/usr/local/libexec/daemonarchy-installer/install-trace": "fc18090d0ff79f8fb01984a5986a79257930c39c7c2529b857d876d6ae032928",
    "/usr/local/libexec/daemonarchy-boottrace/installer-evidence.py": "7afc4e5bbfd8af80e2b5be72df92811f05ca655b690a6fdd48f50a755e61c800",
}


def main():
    assert (
        sys.platform.startswith("freebsd")
        and os.uname().machine == "arm64"
        and os.geteuid() == 0
    )
    os.umask(0o077)
    st = CONTEXT.lstat()
    assert (
        stat.S_ISREG(st.st_mode)
        and st.st_uid == 0
        and stat.S_IMODE(st.st_mode) == 0o600
        and st.st_nlink == 1
    )
    context = json.loads(CONTEXT.read_text())
    assert (
        context["product_commit"] == COMMIT
        and context["disposable_boot_medium_serial"] == SERIAL
    )
    assert context["installation_target_attached"] is False and re.fullmatch(
        "[0-9a-f]{64}", context["image_SHA256"]
    )
    assert not any(x.exists() or x.is_symlink() for x in (ABSENT, TRACE, OUTPUT)), (
        "Preserve any previous attempt; never overwrite or retry it"
    )
    env = {
        "PATH": "/sbin:/bin:/usr/sbin:/usr/bin:/usr/local/sbin:/usr/local/bin",
        "LC_ALL": "C",
        "HOME": "/root",
        "TERM": "dumb",
        "PYTHONDONTWRITEBYTECODE": "1",
        "DAEMONARCHY_INSTALL_CONF": str(ABSENT),
    }
    disk = subprocess.run(
        ["/sbin/geom", "disk", "list", "vtbd0"],
        env=env,
        capture_output=True,
        check=True,
        timeout=10,
    )
    assert re.search(rb"(?m)^\s*ident:\s*" + SERIAL.encode() + rb"\s*$", disk.stdout), (
        "Disposable boot-medium identity required"
    )
    capture = subprocess.run(
        ["/bin/kenv", "-q", "daemonarchy.trace.capture"],
        env=env,
        capture_output=True,
        timeout=5,
    )
    assert capture.returncode == 0 and capture.stdout.strip() == b"saved", (
        "Require the image default trace mode; never enable a substitute mode"
    )
    for name, digest in EXPECTED.items():
        f = Path(name)
        s = f.lstat()
        assert (
            stat.S_ISREG(s.st_mode)
            and not f.is_symlink()
            and hashlib.sha256(f.read_bytes()).hexdigest() == digest
        )
    assert (
        Path("/usr/local/share/daemonarchy-installer/ABI").read_text().strip()
        == "FreeBSD:16:aarch64"
    )
    before = subprocess.run(
        ["/sbin/gpart", "backup", "vtbd0"],
        env=env,
        capture_output=True,
        check=True,
        timeout=10,
    ).stdout
    prior = {x.name for x in Path("/var/run").glob("daemonarchy-installer-evidence.*")}
    started = time.monotonic()
    child = subprocess.Popen(
        ["/usr/local/bin/bash", "/usr/local/libexec/daemonarchy-installer/install"],
        env=env,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        start_new_session=True,
    )
    try:
        stdout, stderr = child.communicate(timeout=180)
    except subprocess.TimeoutExpired:
        os.killpg(child.pid, signal.SIGTERM)
        try:
            child.communicate(timeout=10)
        except subprocess.TimeoutExpired:
            os.killpg(child.pid, signal.SIGKILL)
            child.communicate(timeout=10)
        raise
    assert (
        child.returncode == 1
        and str(ABSENT).encode() in stderr
        and b"No such file or directory" in stderr
    ), (child.returncode, stdout, stderr)
    after = subprocess.run(
        ["/sbin/gpart", "backup", "vtbd0"],
        env=env,
        capture_output=True,
        check=True,
        timeout=10,
    ).stdout
    assert after == before, "Installer preflight must not alter the partition table"
    info = TRACE.lstat()
    assert (
        stat.S_ISREG(info.st_mode)
        and info.st_uid == 0
        and stat.S_IMODE(info.st_mode) == 0o600
        and info.st_nlink == 1
        and info.st_size < 65536
    )
    trace = TRACE.read_bytes()
    events = [json.loads(line) for line in trace.splitlines()]
    assert [r["event"] for r in events] == ["trace_start", "exit", "installer_result"]
    assert events[1]["status"] == events[2]["status"] == 1
    fresh = [
        x
        for x in Path("/var/run").glob("daemonarchy-installer-evidence.*")
        if x.name not in prior
    ]
    assert len(fresh) == 1
    state = fresh[0]
    producer = json.loads((state / "input.json").read_text())
    assert producer["producer_pid"] == child.pid
    delivery = json.loads((state / "result.json").read_text())
    assert delivery == {"status": "recorded", "events_written": 2}, delivery
    batch = [
        json.loads(line) for line in (state / "batch.jsonl").read_text().splitlines()
    ]
    assert [row["kind"] for row in batch] == ["started", "result"] and batch[-1][
        "status"
    ] == 1
    assert all(row["attempt"] == producer["attempt"] for row in batch) and [
        row["sequence"] for row in batch
    ] == [1, 2]
    result = {
        "schema": "daemonarchy/native-installer-preflight-control@1",
        "status": "native-preflight-failure-and-delivery-observed",
        "product_commit": COMMIT,
        "image_SHA256": context["image_SHA256"],
        "runtime": {
            "system": os.uname().sysname,
            "release": os.uname().release,
            "machine": os.uname().machine,
        },
        "source_SHA256": EXPECTED,
        "installer_exit": child.returncode,
        "installer_stderr": stderr.decode(),
        "trace_events": events,
        "trace_SHA256": hashlib.sha256(trace).hexdigest(),
        "projected_installer_events": batch,
        "delivery": delivery,
        "elapsed_seconds": time.monotonic() - started,
        "partition_table_unchanged": True,
        "partition_table_SHA256": hashlib.sha256(before).hexdigest(),
        "installation_target_selected": False,
        "disk_layout_code_reached": False,
        "original_default_trace_mode": "saved",
        "offline_after_shutdown_persistence_verified": False,
        "reset_persistence_verified": False,
        "successful_installation_verified": False,
        "physical_qualified": False,
        "release_qualified": False,
    }
    with OUTPUT.open("x") as f:
        json.dump(result, f, indent=2)
        f.write("\n")
    OUTPUT.chmod(0o600)
    print(json.dumps(result))


if __name__ == "__main__":
    main()
