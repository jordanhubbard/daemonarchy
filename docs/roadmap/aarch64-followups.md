# aarch64 follow-ups

The merge gate is a fresh-root AMD64 farmd build plus GitGuardian (operator 2026-12-22). aarch64 verification trails and does not block merging. One line per PR merged on amd64 evidence only: "#NNNN name: aarch64 pending"; remove the line when the aarch64 build and smoke run pass.

- #1002 tobi-try: aarch64 pending
- #1001 webkit2-gtk41 2.46.6 and libxslt 1.1.45: aarch64 pending (building on arm64-yowza VM 2382)
- #1010 aether 4.30.0: aarch64 pending (needs a FreeBSD arm64 npm cache asset, second sha256-pinned extra_archives entry)
- #1012 farmctl fleet submit (least-loaded auto-placement): aarch64 pending
