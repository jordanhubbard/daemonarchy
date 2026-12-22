"""Fixture helpers for the generators next to this file (gen_install_fixture.py, and dnix's gen_fixture.py): the throwaway test key
(public by design; it signs nothing real), small store packages and signed DIST-001 sets made with the Python reference packer.
Test tooling only. Moved here from tests/installer-apply.py when the Python installer engine was removed."""
import base64
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "pkgs", "sysutils", "daemonarchy-install"))

from daemonarchy_install import distlib, ed25519 as ed, verify  # noqa: E402

dist = distlib.load()
SEED = bytes([7]) * 32                       # throwaway test key
HASH = "$6$salt$" + "y" * 40
ABI = "freebsd16.0-amd64-test"


def sign(seed, msg):
    h = ed.H(seed)
    a = int.from_bytes(h[:32], "little") & ((1 << 254) - 8) | (1 << 254)
    pk = ed.encode_point(ed.scalar_base(a))
    r = int.from_bytes(ed.H(h[32:] + msg), "little") % ed.Q
    big_r = ed.encode_point(ed.scalar_base(r))
    k = int.from_bytes(ed.H(big_r + pk + msg), "little") % ed.Q
    return pk, big_r + ((r + k * a) % ed.Q).to_bytes(32, "little")


def keytext(name, seed=SEED):
    return "%s:%s" % (name, base64.b64encode(sign(seed, b"")[0]).decode())


def sigtext(name, seed, msg):
    return "%s:%s" % (name, base64.b64encode(sign(seed, msg)[1]).decode())


def read(path, mode="r"):
    with open(path, mode) as f:
        return f.read()


def write(path, data):
    with open(path, "wb" if isinstance(data, bytes) else "w") as f:
        f.write(data)


def h32(c):
    return c * 32


def write_pkg(store, base, manifest, files):
    d = os.path.join(store, base)
    os.makedirs(os.path.join(d, "nix-support"))
    with open(os.path.join(d, "nix-support", "install-manifest"), "w") as f:
        f.write("\n".join(manifest) + "\n")
    for rel, (mode, data) in files.items():
        p = os.path.join(d, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "wb") as f:
            f.write(data)
        os.chmod(p, mode)


def pack_set(base_dir, store, paths, signer="rel-1", sign_paths=True, sign_set=True, meta=None, name="base", version="1.7.0"):
    out = os.path.join(base_dir, "dist")
    cs = dist.ChunkStore(out, dist.Zstd())
    digest = dist.pack(cs, [os.path.join(store, p) for p in paths], name, version, abi=ABI,
                       params={"min": 64 << 10, "avg": 256 << 10, "max": 1 << 20}, **({"meta": meta} if meta else {}))
    sm_path = os.path.join(out, "sets", digest + ".json")
    sm = json.loads(read(sm_path))
    for d in sm["paths"]:
        mp = os.path.join(out, "paths", d + ".json")
        m = json.loads(read(mp))
        if sign_paths:
            fp = dist.fingerprint(m["storePath"], m["narHash"], m["narSize"], m["references"])
            m["signatures"] = [sigtext(signer, SEED, fp.encode())]
        write(mp, dist.canonical(m))
    if sign_set:
        sm["signatures"] = [sigtext(signer, SEED, (verify.SET_MESSAGE % digest).encode())]
    write(sm_path, dist.canonical(sm))
    return out, digest
