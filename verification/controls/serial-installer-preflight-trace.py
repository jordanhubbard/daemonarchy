"""Run the pinned preflight control on an owned disposable ARM VM console.

The VM owner retains reservation renewal and shutdown. This companion neither
boots a VM nor selects a disk; offline persistence verification follows shutdown.
"""

from pathlib import Path
import argparse
import base64
import datetime
import hashlib
import json
import os
import re
import select
import shlex
import socket
import subprocess
import time
import traceback

CONTROL_SHA256 = "a8f02d96b41b9966e8f21752a5dd692b0e12ac59df2d3d65df10f6ec6b69d02f"
PRODUCT = "95f4c04003f18da423fb8d15a25cae012bead0ff"
SERIAL = "DA16TRACEQA1204"


def send_console_bytes(connection, data, buffer, guard, limit):
    """Pace input while draining echo so neither serial direction deadlocks."""
    offset = 0
    next_send = next_guard = 0.0
    while offset < len(data):
        now = time.monotonic()
        assert now < limit, "Original console execution bound"
        if now >= next_guard:
            guard()
            next_guard = time.monotonic() + 0.25
        now = time.monotonic()
        writable = [connection] if now >= next_send else []
        timeout = 0.1 if writable else min(0.1, max(0.0, next_send - now))
        readable, ready, _ = select.select([connection], writable, [], timeout)
        if readable:
            chunk = connection.recv(65536)
            assert chunk, "Owned console closed during submission"
            buffer.extend(chunk)
            assert len(buffer) < 512 * 1024
        if ready:
            assert connection.send(data[offset : offset + 1]) == 1
            offset += 1
            next_send = time.monotonic() + 0.002


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", type=Path)
    parser.add_argument("--coordination-cli", required=True)
    args = parser.parse_args()
    os.umask(0o077)
    case = args.case.resolve(strict=True)
    output = case / "preflight-console-result.json"
    assert not output.exists(), "Preserve the previous attempt; never restart it"
    control = (
        Path(__file__).with_name("native-installer-preflight-trace.py").read_bytes()
    )
    assert hashlib.sha256(control).hexdigest() == CONTROL_SHA256
    limit = time.monotonic() + 600
    state = dict(
        status="starting", PID=os.getpid(), commands=[], release_qualified=False
    )
    checked_at = 0.0

    def save():
        temporary = case / "preflight-console-result.next.json"
        temporary.write_text(json.dumps(state, indent=2) + "\n")
        temporary.replace(output)

    def guard():
        nonlocal checked_at
        owner = json.loads((case / "boot-owner.json").read_text())
        lease = json.loads((case / "lease.json").read_text())
        now = datetime.datetime.now(datetime.timezone.utc)
        assert owner["status"] == "boot-observation-running"
        assert owner["input_product_commit"] == PRODUCT
        assert re.fullmatch("[0-9a-f]{64}", owner["media_SHA256"])
        assert lease["record_id"] == owner["ticket"] and lease["lease"]["current"]
        assert now < datetime.datetime.fromisoformat(
            lease["expires"]
        ) - datetime.timedelta(seconds=30)
        assert now < datetime.datetime.fromisoformat(
            owner["original_VM_deadline_UTC"]
        ) - datetime.timedelta(seconds=120)
        assert time.monotonic() < limit
        actual = Path("/proc", str(owner["QEMU_PID"]), "cmdline").read_bytes()
        assert actual.split(b"\0")[:-1] == [os.fsencode(x) for x in owner["argv"]]
        assert (
            Path("/proc", str(owner["QEMU_PID"]), "exe").resolve().name
            == "qemu-system-aarch64"
        )
        assert Path("/proc", str(owner["owner_PID"])).is_dir()
        argv = owner["argv"]
        disks = [argv[i + 1] for i, x in enumerate(argv) if x == "-drive"]
        assert len(disks) == 3 and sum("if=pflash," in x for x in disks) == 2
        assert (
            sum(
                "file=" + str(case / "media-child.qcow2") in x.split(",") for x in disks
            )
            == 1
        )
        assert not any(
            x in {"-blockdev", "-hda", "-hdb", "-hdc", "-hdd", "-cdrom", "-sd"}
            for x in argv
        )
        devices = [argv[i + 1] for i, x in enumerate(argv) if x == "-device"]
        block = [x for x in devices if x.startswith("virtio-blk-")]
        assert len(block) == 1 and {"drive=qa", "serial=" + SERIAL} <= set(
            block[0].split(",")
        )
        if time.monotonic() - checked_at > 15:
            view = json.loads(
                subprocess.check_output(
                    [args.coordination_cli, "coordinate", "view"], text=True, timeout=20
                )
            )
            resource = "node:" + owner["actor"]["node_id"] + ":heavy"
            slot = next(x for x in view["resources"] if x["id"] == resource)
            assert view["self"]["ref"] == slot["holder"] == owner["actor"]
            assert slot["fence"] == lease["fence"] and slot["occupied"]
            checked_at = time.monotonic()
        return owner, lease

    try:
        owner, lease = guard()
        state.update(status="waiting-owned-console", media_SHA256=owner["media_SHA256"])
        save()
        with socket.socket(socket.AF_UNIX) as connection:
            connection.settimeout(0.5)
            connection.connect(owner["owned_serial_socket"])
            buffer = bytearray()

            def receive(predicate, seconds):
                deadline = min(limit, time.monotonic() + seconds)
                while time.monotonic() < deadline:
                    guard()
                    if predicate(bytes(buffer)):
                        return
                    try:
                        data = connection.recv(65536)
                        assert data, "Owned console closed before result"
                        buffer.extend(data)
                        assert len(buffer) < 512 * 1024
                    except socket.timeout:
                        pass
                raise TimeoutError("Original console/command observation bound")

            def send(data):
                send_console_bytes(connection, data, buffer, guard, limit)

            def prompt(data):
                return re.search(rb"(?m)root@[^\r\n]*# $", data) is not None

            receive(lambda b: prompt(b) or b"login:" in b, 180)
            state["console_observed_before_first_input"] = True
            save()
            if not prompt(bytes(buffer)):
                buffer.clear()
                send(b"root\n")
                receive(lambda b: prompt(b) or b"Password:" in b, 30)
                assert b"Password:" not in buffer, "No credential guessing or bypass"

            def command(text, seconds=30):
                guard()
                index = len(state["commands"])
                marker = "__DA_PREFLIGHT_EXIT_" + str(index) + "="
                pattern = rb"(?m)^" + marker.encode() + rb"(\d+)\r?$"
                buffer.clear()
                submission = (text + "; echo " + marker + "$?\n").encode()
                assert b"\n" not in submission[:-1] and len(submission) < 900
                send(submission)
                receive(
                    lambda b: re.search(pattern, b) is not None and prompt(b), seconds
                )
                result = bytes(buffer)
                code = int(re.search(pattern, result).group(1))
                (case / ("preflight-command-%02d.stdout" % index)).write_bytes(result)
                state["commands"].append(dict(index=index, exit=code))
                save()
                assert code == 0, (index, code)
                return result

            context = dict(
                product_commit=PRODUCT,
                image_SHA256=owner["media_SHA256"],
                disposable_boot_medium_serial=SERIAL,
                installation_target_attached=False,
            )
            payload = base64.b64encode(control).decode()
            command("umask 077; set -C; : > /tmp/daemonarchy-preflight-control.b64")
            for offset in range(0, len(payload), 256):
                command(
                    "printf '%s' "
                    + shlex.quote(payload[offset : offset + 256])
                    + " >> /tmp/daemonarchy-preflight-control.b64"
                )
            stage = (
                "from pathlib import Path;import base64,hashlib,json;"
                "b=base64.b64decode(Path('/tmp/daemonarchy-preflight-control.b64').read_bytes(),validate=True);"
                "assert hashlib.sha256(b).hexdigest()==" + repr(CONTROL_SHA256) + ";"
                "Path('/tmp/daemonarchy-preflight-control.py').open('xb').write(b);"
                "Path('/tmp/daemonarchy-disposable-media-qa-context.json').open('x').write("
                + repr(json.dumps(context))
                + ")"
            )
            command("/usr/local/bin/python3.12 -B -c " + shlex.quote(stage))
            command(
                "/usr/local/bin/python3.12 -B /tmp/daemonarchy-preflight-control.py",
                210,
            )
            raw = command(
                "/usr/bin/base64 /tmp/daemonarchy-installer-preflight-control-result.json"
            )
            lines = raw.replace(b"\r", b"").splitlines()
            encoded = b"".join(
                line for line in lines if re.fullmatch(rb"[A-Za-z0-9+/=]+", line)
            )
            result = json.loads(base64.b64decode(encoded, validate=True))
            assert result["status"] == "native-preflight-failure-and-delivery-observed"
            assert result["image_SHA256"] == owner["media_SHA256"]
            assert (
                result["partition_table_unchanged"]
                and not result["installation_target_selected"]
            )
            (case / "native-preflight-control-result.json").write_text(
                json.dumps(result, indent=2) + "\n"
            )
            state.update(
                status="native-preflight-result-captured",
                native_result=result,
                offline_persistence_verified=False,
            )
            save()
    except BaseException:
        state.update(status="needs-inspection", error=traceback.format_exc())
        save()
        raise


if __name__ == "__main__":
    main()
