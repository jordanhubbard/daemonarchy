#!/usr/bin/env python3.12
"""Per-section comparison of two ELF files: which sections differ."""
import hashlib, struct, sys
def secs(path):
    b = open(path, "rb").read()
    shoff, = struct.unpack_from("<Q", b, 0x28)
    ent, num, strn = struct.unpack_from("<HHH", b, 0x3A)
    sh = [struct.unpack_from("<IIQQQQIIQQ", b, shoff + i * ent) for i in range(num)]
    so = sh[strn][4]
    out = {}
    for s in sh:
        n = b[so + s[0]:b.index(b"\0", so + s[0])].decode()
        data = b"" if s[1] == 8 else b[s[4]:s[4] + s[5]]
        out[n] = (len(data), hashlib.sha256(data).hexdigest()[:12])
    return out, b
a, ba = secs(sys.argv[1]); b, bb = secs(sys.argv[2])
print("sections: %d vs %d, names equal: %s" % (len(a), len(b), sorted(a) == sorted(b)))
for n in sorted(a):
    if a[n] != b.get(n):
        print("  DIFF %-28s %s %s" % (n, a[n], b.get(n)))
