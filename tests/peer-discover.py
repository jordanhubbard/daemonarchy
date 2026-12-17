#!/usr/bin/env python3
"""Tests for scripts/peer-discover.py (CACHE-001, phase 2). A live Avahi test runs only where Avahi is usable."""
import importlib.util
import pathlib
import shutil
import socket
import subprocess
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("peer_discover", ROOT / "scripts" / "peer-discover.py")
pd = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pd)

FAM = "packages-16-amd64-1.7"
OTHER = "packages-16-aarch64-1.7"
T = "_daemonarchy-cache._tcp"


def line(addr, port, txt, proto="IPv4", kind="=", stype=T, name="cache"):
    return f"{kind};eth0;{proto};{name};{stype};local;host.local;{addr};{port};{txt}"


def txt(v="1", families=FAM):
    return f'"v={v}" "families={families}"'


class ParseAndSelect(unittest.TestCase):
    def urls(self, *lines, family=FAM):
        return pd.select(pd.parse_browse("\n".join(lines)), family)

    def test_a_matching_peer_becomes_a_base_url(self):
        self.assertEqual(self.urls(line("192.168.1.20", 8731, txt())), ["http://192.168.1.20:8731"])

    def test_only_peers_holding_the_family_and_speaking_this_version_are_kept(self):
        self.assertEqual(self.urls(line("10.0.0.2", 1, txt(families=OTHER)), line("10.0.0.3", 1, txt(v="2")),
                                   line("10.0.0.4", 1, txt(families=f"{OTHER},{FAM}"))), ["http://10.0.0.4:1"])

    def test_a_family_is_matched_whole_not_as_a_substring(self):
        self.assertEqual(self.urls(line("10.0.0.2", 9, txt(families=FAM + "-extra"))), [])

    def test_unresolved_and_other_service_and_garbage_lines_are_ignored(self):
        text = [line("10.0.0.2", 9, txt(), kind="+"), line("10.0.0.3", 9, txt(), stype="_http._tcp"), "", "garbage", "=;x",
                "=;eth0;IPv4;n;" + T + ";local;h;not-an-ip;9;" + txt(), "=;eth0;IPv4;n;" + T + ";local;h;10.0.0.5;nan;" + txt()]
        self.assertEqual(self.urls(*text), [])

    def test_ports_outside_range_and_unusable_addresses_are_dropped(self):
        self.assertEqual(self.urls(line("10.0.0.2", 0, txt()), line("10.0.0.3", 70000, txt()), line("0.0.0.0", 80, txt()),
                                   line("224.0.0.251", 80, txt()), line("169.254.1.1", 80, txt()),
                                   line("fe80::1", 80, txt(), proto="IPv6")), [])

    def test_ipv6_is_bracketed_and_sorted_after_ipv4(self):
        self.assertEqual(self.urls(line("2001:db8::5", 8000, txt(), proto="IPv6"), line("10.1.1.1", 8000, txt())),
                         ["http://10.1.1.1:8000", "http://[2001:db8::5]:8000"])

    def test_the_same_peer_seen_on_two_interfaces_appears_once(self):
        self.assertEqual(self.urls(line("10.1.1.1", 8000, txt()), line("10.1.1.1", 8000, txt(), name="again")),
                         ["http://10.1.1.1:8000"])

    def test_the_result_is_capped(self):
        many = [line(f"10.0.{i}.1", 8000, txt()) for i in range(40)]
        self.assertEqual(len(self.urls(*many)), pd.MAX_PEERS)

    def test_txt_with_escapes_and_a_repeated_key(self):
        peers = pd.parse_browse(line("10.1.1.1", 8000, '"v=1" "families=' + FAM + '" "note=a\\032b" "v=9" "bare"'))
        self.assertEqual(peers[0]["txt"], {"v": "1", "families": FAM, "note": "a b"})

    def test_a_bad_family_argument_is_refused(self):
        with self.assertRaises(ValueError):
            pd.select([], "../x")


class Discover(unittest.TestCase):
    def runner(self, stdout="", returncode=0, raises=None):
        def run(cmd, **kw):
            self.cmd, self.kw = cmd, kw
            if raises:
                raise raises
            return subprocess.CompletedProcess(cmd, returncode, stdout, "")
        return run

    def test_discover_runs_the_browser_with_a_timeout_and_returns_urls(self):
        out = line("10.1.1.1", 8000, txt()) + "\n"
        self.assertEqual(pd.discover(FAM, run=self.runner(out), timeout=2.5), ["http://10.1.1.1:8000"])
        self.assertEqual(self.cmd, ["avahi-browse", "-rtpk", T])
        self.assertEqual(self.kw["timeout"], 2.5)

    def test_no_avahi_a_hang_or_a_failure_means_no_peers_not_an_error(self):
        for case in (dict(raises=FileNotFoundError()), dict(raises=subprocess.TimeoutExpired("avahi-browse", 3)),
                     dict(raises=PermissionError()), dict(returncode=1, stdout=line("10.1.1.1", 8000, txt()))):
            self.assertEqual(pd.discover(FAM, run=self.runner(**case)), [], case)

    def test_advertise_command_is_exact_and_validates(self):
        self.assertEqual(pd.advertise_command(8731, [FAM, OTHER]),
                         ["avahi-publish", "-s", "daemonarchy-cache", T, "8731", "v=1", f"families={FAM},{OTHER}"])
        for bad in [(0, [FAM]), (70000, [FAM]), (80, []), (80, ["../x"]), (80, ["a,b"])]:
            with self.assertRaises(ValueError):
                pd.advertise_command(*bad)


def avahi_usable():
    if not (shutil.which("avahi-browse") and shutil.which("avahi-publish")):
        return False
    try:
        return subprocess.run(["avahi-browse", "-a", "-t", "-p"], capture_output=True, timeout=5).returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False


@unittest.skipUnless(avahi_usable(), "no usable Avahi daemon here")
class Live(unittest.TestCase):
    def test_an_advertised_cache_is_found_and_withdrawn(self):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        family = f"packages-test-{port}"
        proc = subprocess.Popen(pd.advertise_command(port, [family], name=f"dtest-{port}"),
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            found = []
            for _ in range(10):
                found = pd.discover(family, timeout=4)
                if found:
                    break
                time.sleep(1)
            self.assertTrue(any(u.endswith(f":{port}") for u in found), found)
        finally:
            proc.terminate()
            proc.wait(5)
        time.sleep(2)
        self.assertEqual(pd.discover(family, timeout=4), [])


if __name__ == "__main__":
    unittest.main()
