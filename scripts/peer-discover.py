#!/usr/bin/env python3
"""Find package caches on the local link with DNS-SD, and advertise one (CACHE-001, phase 2).

A cache advertises ``_daemonarchy-cache._tcp`` through Avahi with TXT records ``v=1`` (protocol version),
``families=<comma list of feed families it holds>`` and its port. ``discover`` browses it and returns base URLs
(``http://host:port``) of caches that speak this version and hold the wanted family, ready for
``peer-fetch.fetch``. Discovery only proposes peers: every byte is still checked against a verified digest, so a
spoofed or hostile advertisement can only waste time. Without Avahi, or when it fails or hangs, ``discover``
returns no peers and the caller goes to the origin as it does today.
Design: docs/roadmap/package-cache-design.md.
"""
import ipaddress
import re
import subprocess

SERVICE = "_daemonarchy-cache._tcp"
VERSION = "1"
FAMILY = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,127}\Z")
MAX_PEERS = 16


def _unescape(field):
    """Avahi's parsable output escapes bytes as \\DDD (decimal)."""
    return re.sub(r"\\(\d{3})", lambda m: chr(int(m.group(1))), field)


def _txt(field):
    """Split avahi's TXT field, a run of double-quoted strings, into a dict of key -> value."""
    out = {}
    for item in re.findall(r'"((?:[^"\\]|\\.)*)"', field):
        key, sep, value = _unescape(item).partition("=")
        if sep and key:
            out.setdefault(key, value)               # the first of a repeated key wins, as in RFC 6763
    return out


def parse_browse(text):
    """Parse ``avahi-browse -rtpk`` output into [{'address', 'port', 'txt'}], resolved entries only."""
    peers = []
    for line in text.splitlines():
        fields = line.split(";", 9)
        if len(fields) < 10 or fields[0] != "=":
            continue
        _, _iface, proto, _name, stype, _domain, _host, address, port, txt = fields
        if stype != SERVICE or proto not in ("IPv4", "IPv6"):
            continue
        try:
            ip = ipaddress.ip_address(address)
            port = int(port)
        except ValueError:
            continue
        if not 0 < port < 65536 or ip.is_link_local or ip.is_unspecified or ip.is_multicast:
            continue                                 # a link-local address needs a zone we cannot name safely in a URL
        peers.append({"address": address, "port": port, "txt": _txt(txt), "version": ip.version})
    return peers


def select(peers, family):
    """Base URLs of the peers that speak this protocol version and hold ``family``, IPv4 first, without duplicates."""
    if not FAMILY.match(family or ""):
        raise ValueError(f"bad family {family!r}")
    urls = []
    for peer in sorted(peers, key=lambda p: (p["version"], p["address"], p["port"])):
        txt = peer["txt"]
        if txt.get("v") != VERSION or family not in txt.get("families", "").split(","):
            continue
        host = f"[{peer['address']}]" if peer["version"] == 6 else peer["address"]
        url = f"http://{host}:{peer['port']}"
        if url not in urls:
            urls.append(url)
    return urls[:MAX_PEERS]


def discover(family, run=subprocess.run, timeout=3.0):
    """Peers on the local link holding ``family``. Any failure of the browser means no peers, never an exception."""
    try:
        done = run(["avahi-browse", "-rtpk", SERVICE], capture_output=True, text=True, timeout=timeout, check=False)
    except (OSError, subprocess.SubprocessError):        # not installed, not runnable, or it hung
        return []
    if done.returncode != 0:
        return []
    return select(parse_browse(done.stdout), family)


def advertise_command(port, families, name="daemonarchy-cache"):
    """The ``avahi-publish`` argument list that advertises a cache; the caller runs it and stops it to withdraw."""
    families = list(families)
    if not families or any(not FAMILY.match(f) for f in families):
        raise ValueError("families must be a non-empty list of valid family names")
    if not 0 < int(port) < 65536:
        raise ValueError("bad port")
    return ["avahi-publish", "-s", name, SERVICE, str(int(port)), f"v={VERSION}", f"families={','.join(families)}"]
