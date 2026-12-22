# aarch64 follow-ups

The merge gate is a fresh-root AMD64 farmd build plus GitGuardian (operator 2026-12-22). aarch64 verification trails and does not block merging. One line per PR merged on amd64 evidence only: "#NNNN name: aarch64 pending"; remove the line when the aarch64 build and smoke run pass.

- #1002 tobi-try: aarch64 pending
- #1010 aether 4.30.0: aarch64 pending (needs a FreeBSD arm64 npm cache asset, second sha256-pinned extra_archives entry)
- #1012 farmctl fleet submit (least-loaded auto-placement): aarch64 pending
- #1004 py312-setuptools: aarch64 pending
- #1006 py312-docopt: aarch64 pending
- #1007 py312-pyyaml: aarch64 pending
- #1014 gobject-introspection and two-stage glib20: aarch64 pending
- gap: py312-wheel skipped (needs flit_core)
- #897, #1005, #1008 nix component lists (nix-docs imports, kernel tree layout, share_man_db, ypserv Makefile.yp): aarch64 pending. aarch64 history: 1777 of 1777 staged components built in the Nix 2.37 jail (before these PRs); the post-#897 cold //build/nix/world:all on arm64-yowza failed on the three errors these PRs fix and needs a rerun on current main, then a jail build of the new components (kernel, share_man_db).
- #965 hermetic jail builds (substituters ""): aarch64 pending, same rerun.
- #1013 libsass and sassc: aarch64 pending
- #1016 lmdb, snowballstemmer, libfyaml, libxmlb: aarch64 pending
- #1022 appstream and libadwaita: aarch64 pending
- #1023 tensaku: aarch64 pending
- #1026 libnotify, #1027 udiskie, #1028 polkit-qt-1 and bsdisks, #1030 harfbuzz/pango/at-spi2-core/gtk30 typelibs: aarch64 pending (libnotify, udiskie, bsdisks queued on the aarch64 VM)
- #1025 json-glib, gmp, nettle, p11-kit, iso-codes, gsettings-desktop-schemas: aarch64 pending
- #1032 gcr and libportal: aarch64 pending
