"""The profile catalog and the summary of a distribution set (DIST-001).

The catalog is a small JSON file that names the installable profiles and the set digest each one installs. It is
fetched like any other distribution object and is itself signed at the release step; this module only parses it.
"""
import re
from .model import ARCHES, GIB, MIB, Profile, SetInfo

FORMAT = "daemonarchy-profiles/1"
DIGEST = re.compile(r"^[0-9a-f]{64}$")
ID = re.compile(r"^[a-z0-9][a-z0-9._-]*$")


class CatalogError(ValueError):
    pass


def _need(cond, msg):
    if not cond:
        raise CatalogError(msg)


def parse_catalog(data):
    """``{"format": ..., "profiles": [{id, title, arch, set, abi, min_disk_gib, min_ram_mib, desktop, description}]}``"""
    _need(isinstance(data, dict) and data.get("format") == FORMAT, "catalog: expected format %s" % FORMAT)
    out, seen = [], set()
    for p in data.get("profiles", []):
        _need(isinstance(p, dict), "catalog: each profile must be an object")
        pid = p.get("id", "")
        _need(isinstance(pid, str) and ID.match(pid) is not None, "catalog: bad profile id %r" % (pid,))
        _need(pid not in seen, "catalog: duplicate profile %s" % pid)
        seen.add(pid)
        _need(p.get("arch") in ARCHES, "catalog: %s: arch must be one of %s" % (pid, ", ".join(ARCHES)))
        _need(DIGEST.match(str(p.get("set", ""))) is not None, "catalog: %s: set must be a SHA-256 hex digest" % pid)
        gib, ram = p.get("min_disk_gib", 16), p.get("min_ram_mib", 2048)
        _need(isinstance(gib, int) and gib > 0 and isinstance(ram, int) and ram > 0, "catalog: %s: bad minimums" % pid)
        man = p.get("manifest", "")
        _need(man == "" or (isinstance(man, str) and DIGEST.match(man) is not None), "catalog: %s: manifest must be a SHA-256 hex digest" % pid)
        _need(p.get("source_set", "") == "" or DIGEST.match(str(p["source_set"])) is not None, "catalog: %s: source_set must be a SHA-256 hex digest" % pid)
        _need(isinstance(p.get("default", False), bool), "catalog: %s: default must be true or false" % pid)
        out.append(Profile(pid, str(p.get("title", pid)), p["arch"], p["set"], str(p.get("abi", "")), gib * GIB,
                           ram * MIB, bool(p.get("desktop", False)), str(p.get("description", "")), man, bool(p.get("default", False)), str(p.get("source_set", ""))))
    for arch in ARCHES:                  # zero or one default per architecture
        d = [p.id for p in out if p.default and p.arch == arch]
        _need(len(d) <= 1, "catalog: two default profiles for %s: %s" % (arch, " and ".join(d)))
    return out


def select_profile(profiles, profile_id, arch):
    for p in profiles:
        if p.id == profile_id:
            _need(p.arch == arch, "profile %s is for %s, this machine is %s" % (profile_id, p.arch, arch))
            return p
    raise CatalogError("no profile %r; available for %s: %s" % (
        profile_id, arch, ", ".join(sorted(p.id for p in profiles if p.arch == arch)) or "none"))


def set_info(digest, set_manifest, path_manifests, arch, signature="unverified"):
    """Summarise a set manifest and its path manifests (both already verified by dist.py).

    ``path_manifests`` maps each path digest of the set to its manifest. Every path must be present and all must
    name one ABI; a set that mixes ABIs is refused."""
    _need(set_manifest.get("kind") == "set", "not a set manifest")
    abis, total = set(), 0
    for d in set_manifest["paths"]:
        m = path_manifests.get(d)
        _need(m is not None, "path manifest %s missing" % d)
        abis.add(m.get("abi", ""))
        total += int(m["narSize"])
    _need(len(abis) <= 1, "the set mixes ABIs: %s" % ", ".join(sorted(abis)))
    _need(signature in ("verified", "unsigned-dev", "unverified"), "bad signature status %r" % signature)
    ref = set_manifest.get("manifest")
    mdig = ref.get("digest", "") if isinstance(ref, dict) else ""
    _need(mdig == "" or DIGEST.match(str(mdig)) is not None, "the set names a bad manifest digest")
    return SetInfo(digest, set_manifest["name"], set_manifest["version"], len(set_manifest["paths"]), total, arch,
                   abis.pop() if abis else "", signature, mdig)
