#!/usr/bin/env python3
"""Run the real QML application without a camera and validate its PNG outputs."""

import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib


def png_size(path):
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", path
    width, height = struct.unpack(">II", data[16:24])
    assert width > 100 and height > 100, (path, width, height)
    offset = 8
    pixels = bytearray()
    while offset < len(data):
        size = struct.unpack(">I", data[offset:offset + 4])[0]
        kind = data[offset + 4:offset + 8]
        chunk = data[offset + 8:offset + 8 + size]
        crc = struct.unpack(">I", data[offset + 8 + size:offset + 12 + size])[0]
        assert zlib.crc32(kind + chunk) == crc, path
        if kind == b"IDAT":
            pixels.extend(chunk)
        offset += size + 12
        if kind == b"IEND":
            break
    assert len(set(zlib.decompress(pixels))) > 16, f"Blank image: {path}"
    return width, height


def main():
    binary = str(Path(sys.argv[1]).resolve())
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software")
    with tempfile.TemporaryDirectory(prefix="omabooth-showcase-") as tmp:
        out = Path(tmp) / "showcase"
        env["OMABOOTH_PICTURES_DIR"] = str(out / "shots")
        result = subprocess.run([binary, "--showcase-dir", str(out)], env=env,
                                capture_output=True, text=True, timeout=30)
        print(result.stderr, end="")
        assert result.returncode == 0, result
        for diagnostic in ("ReferenceError", "TypeError", "Binding loop", "failed to load component"):
            assert diagnostic not in result.stderr, result.stderr
        for name in ("stage", "effects", "strip"):
            path = out / f"omabooth-{name}.png"
            print(f"{path.name}: {png_size(path)}")
        assert (out / "omabooth-stage.png").read_bytes() != (out / "omabooth-effects.png").read_bytes()
        shots = list((out / "shots").glob("*.png"))
        assert len(shots) == 2, shots
        for shot in shots:
            png_size(shot)

        blocked = Path(tmp) / "blocked"
        blocked.write_text("Not a directory\n")
        result = subprocess.run([binary, "--showcase-dir", str(blocked)], env=env,
                                capture_output=True, text=True, timeout=30)
        assert result.returncode == 3, result
    print("showcase_test: PASS (QML render, effects grid, captures, output failure)")


if __name__ == "__main__":
    main()
