#!/usr/bin/env python3
"""sha256 of an ELF file with .note.gnu.build-id and the CRC of .gnu_debuglink zeroed (they depend on the build path)."""
import hashlib, struct, sys
def sections(b):
    assert b[:4] == b"\x7fELF" and b[4] == 2 and b[5] == 1
    shoff, = struct.unpack_from("<Q", b, 0x28)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", b, 0x3A)
    sh = [struct.unpack_from("<IIQQQQIIQQ", b, shoff + i * shentsize) for i in range(shnum)]
    stroff = sh[shstrndx][4]
    out = {}
    for s in sh:
        n = b[stroff + s[0]:b.index(b"\0", stroff + s[0])].decode()
        out[n] = (s[4], s[5])
    return out
def norm(path):
    b = bytearray(open(path, "rb").read())
    s = sections(b)
    if ".note.gnu.build-id" in s:
        o, z = s[".note.gnu.build-id"]
        b[o + 16:o + z] = b"\0" * (z - 16)  # note header (12) + name "GNU\0" (4), then the id
    if ".gnu_debuglink" in s:
        o, z = s[".gnu_debuglink"]
        b[o + z - 4:o + z] = b"\0" * 4
    return hashlib.sha256(bytes(b)).hexdigest()
if __name__ == "__main__":
    # elfnorm.py stage-prefix package-prefix machine ROOT : listing "sha256<TAB>world/usr/src/<machine>/sys/GENERIC/modules/usr/src/<pkg>/<file>"
    import os
    root, pre, machine = sys.argv[1:4]
    for dp, _, fn in sorted(os.walk(root)):
        for f in sorted(fn):
            if f.endswith(".ko") and not os.path.islink(os.path.join(dp, f)) or f.endswith(".ko"):
                rel = os.path.relpath(dp, root)
                print("%s\tworld/usr/src/%s/sys/GENERIC/modules/usr/src/%s/%s" % (norm(os.path.join(dp, f)), machine, (pre + "/" + rel).rstrip("/.") if rel != "." else pre, f))
