Synthetic amd64 packed-root inspection fixture

master-complete.uzip is a nonbootable UFS2 parser fixture generated on native
FreeBSD with tests/fixtures/arm-ram/build.py --arch amd64, using fresh --work
and --output directories. Copy only master-complete.uzip into this directory.
It contains synthetic amd64 kernel, module, EFI and Python/SQLite ELF headers.
It tests static architecture checks; its fake Python cannot execute or satisfy
the separate native live-root SQLite import gate.

SHA256: be17d015a0e8876c7d2c0caa382071ba60c849618e7608406d67898d52e25c2f
