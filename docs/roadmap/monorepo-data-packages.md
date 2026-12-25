# Data packages: share/ and etc/ in the monorepo

Paths without a `pkgs/` or `build/` prefix in this document (`share/`, `etc/`, `contrib/`, `sys/`, `tools/tools/`) are paths in the pinned `daemonarchy-src` tree, not in the monorepo; verified 2026-12-24.

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; slice `s6-share-etc` is imported, built and compared on amd64 and aarch64; what is under "Not default / not yet" is open
- **Related:** [import status](monorepo-import-status.md), [import mechanics](monorepo-import-mechanics.md), [taxonomy](monorepo-taxonomy.md)

> **Tooling retired (2026-12-24, [python-removal](python-removal.md)):** `gen_man_layout.py` was deleted: the share/man Makefiles it read are not in the monorepo, so it could not be re-run; `pkgs/core/data/man_layout.bzl` is now the hand-edited record of the layout. It remains in git history, last at `611080faad`.

## What the source tree already had

The pinned `daemonarchy-src` commit (13cef3b59364) has Bazel for `share/` and `etc/` (the earlier audit of the monorepo said it had none, because nothing of it was imported): `BUILD.bazel` files with filegroups, genrules that run the imported `zic`, `cap_mkdb`, `localedef`, `mkesdb`, `mkcsmapper` and `vtfontcvt`, `share/locale_data.bzl`, and the install layouts of `nix/comp_share.bzl` (now `build/nix/world/comp_share.bzl`). Slice `s6-share-etc` imports all of it with the importer, no hand edits: `share/` to `pkgs/core/share/<dir>` (one package per directory), `etc/` to `pkgs/core/etc`, and the inputs the genrules read: `contrib/tzdata` to `pkgs/misc/tzdata`, `contrib/spleen` to `pkgs/misc/spleen`, `contrib/smbfs` to `pkgs/net/smbfs`, the iwm firmware to `pkgs/kernel/core/contrib/dev/iwm`, and the locale charmaps `tools/tools/locale/etc` to `pkgs/core/locale-maps` (build inputs of `share/colldef` and `share/ctypedef`; the rest of `tools/` and `tests/` still wait).

## `data_install`

`build/data.bzl` has `data_install`, the rule kind of a data package: it lays out the installed files in a tree artifact `<name>` (DESTDIR-relative) and lists them in `<name>.install.list`. It takes the attributes of `nix_install` (`files`, `renames`, `man`, `mlinks`, `links`, `symlinks`), so the install layouts of `build/nix/world/comp_share.bzl` are used as they are. `pkgs/core/data/BUILD.bazel` instantiates one target per share component and the hand-read `etc` target. `build/gen_world_members.lua` lists `data_install` among the member kinds, so every data package is a `//:world` member, staged as `<package>/<name>/<DESTDIR path>`. A link whose target is not in the package (`etc/os-release`) is only in the install list, because a tree artifact cannot hold a dangling link.

## Decisions (operator, 2026-12-21)

- Layout: a data package per directory; `etc` is `pkgs/core/etc` (taxonomy-map.tsv).
- `share/mk` is not a build input and not in the default set: Bazel rules replace the `bsd.*.mk` files. Checked: the only default consumer of `share/mk` is `//pkgs/core/share/mk:version_gen.awk` (an awk script, imported with slice 3), not a `.mk` file. Legacy tools that read `share/mk` (`scripts/resolve-freebsd-dirdeps.py`, `tests/native-dirdeps.py`; both removed from `main` with the 1.6-only trees, #1131, and kept on `release/1.6.x`) were authoring-time and test-time only. The `.mk` files stay out of the tree; they become an optional component, installable through the app installation workflow.
- No MTA by default: `share/sendmail`, `etc/sendmail` and `etc/mail` are not in the default set (optional components). Default content that still assumes a local MTA is listed in [the import status](monorepo-import-status.md#default-content-that-assumes-an-mta).

## Installed by `pkgs/core/data` (second pass)

Layouts the source tree's nix components never had, read from the Makefiles (no make):

- `share_man`: the MAN, MANGROUPS and MLINKS of `share/man/man*/Makefile`, read by `build/fetch/gen_man_layout.py` into `pkgs/core/data/man_layout.bzl` (re-run it when the Makefiles change; amd64 and aarch64 lists). Defaults of `src.opts.mk`, `MK_TESTS=no` (this drops `tests.7` and the ATF pages; tests wait) and no MTA; every `man4.<arch>` directory is installed, as the Makefile does. Pages are `gzip -cn9`'d, MLINKS are hard links. `share_man_db` runs `makewhatis` (the imported `mandoc`) over that tree and produces `usr/share/man/mandoc.db` (the Makefile target `makedb`).
- `share_zoneinfo`: the `zic` tarball extracted under `/usr/share/zoneinfo` (mode 444) plus `zone.tab` and `zone1970.tab`.
- `share_examples` (the `SE_DIRS` files, mode 444; `ipfilter` is left behind, `smbfs` is its own component), `share_syscons`, `share_vt`, `share_tabset`, `share_snmp`, and `share_doc` (only `doc/IPv6/IMPLEMENTATION`: atf and pjdfstest are tests, llvm and legal take their files from `contrib`, and the roff documents are not built by default). `share_misc` now includes `usbdevs` from the imported `sys/dev/usb`.

**Baseline.** There is no old install tree for these, so they are compared with the system the 1.6 source tree built, the amd64 builder's own `/usr/share`: all 3,620 pages of man4, man5 and man9 are present with identical decompressed content (the gzip headers differ), all 601 zoneinfo files, 182 examples, 182 syscons, 107 vt, 20 tabset, `snmp` and `doc/IPv6` files are byte-identical, and nothing is missing on the Bazel side except what is left out on purpose: the host also has 55 more files under examples (ipfilter, the smbfs part, and the tests), and `doc` holds `atf`, `llvm`, `legal`, `ntp`, `kyua` and `pjdfstest`.

## Not default / not yet

- `share/doc/llvm` and `share/doc/legal` need their files from `contrib/llvm-project` and `sys/contrib/dev`; `share/doc/{papers,psd,smm,usd}` (roff) are imported but not installed (optional).
- `share/examples/ipfilter` is left behind with the ipf family.
- `etc/group`, `etc/master.passwd` and `etc/shells` are imported but no Makefile of `etc/` installs them; the installer's overlay owns them. `/COPYRIGHT` is `licenses/freebsd/COPYRIGHT` (the installer's overlay, `overlay/`, was removed from `main` in #1131).
- `etc/mtree/BSD.lib32.dist` is not installed (no lib32 in 1.7), nor is `BSD.sendmail.dist`.
