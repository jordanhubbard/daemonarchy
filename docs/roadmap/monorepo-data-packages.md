# Data packages: share/ and etc/ in the monorepo

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; slice `s6-share-etc` is imported and builds on amd64; the aarch64 build, the comparison against the source tree's install layouts, and the packages listed under "Not default / not yet" are open
- **Related:** [import status](monorepo-import-status.md), [import mechanics](monorepo-import-mechanics.md), [taxonomy](monorepo-taxonomy.md)

## What the source tree already had

The pinned `daemonarchy-src` commit (13cef3b59364) has Bazel for `share/` and `etc/` (the earlier audit of the monorepo said it had none, because nothing of it was imported): `BUILD.bazel` files with filegroups, genrules that run the imported `zic`, `cap_mkdb`, `localedef`, `mkesdb`, `mkcsmapper` and `vtfontcvt`, `share/locale_data.bzl`, and the install layouts of `nix/comp_share.bzl`. Slice `s6-share-etc` imports all of it with the importer, no hand edits: `share/` to `pkgs/core/share/<dir>` (one package per directory), `etc/` to `pkgs/core/etc`, and the inputs the genrules read: `contrib/tzdata` to `pkgs/misc/tzdata`, `contrib/spleen` to `pkgs/misc/spleen`, `contrib/smbfs` to `pkgs/net/smbfs`, the iwm firmware to `pkgs/kernel/core/contrib/dev/iwm`, and the locale charmaps `tools/tools/locale/etc` to `pkgs/core/locale-maps` (build inputs of `share/colldef` and `share/ctypedef`; the rest of `tools/` and `tests/` still wait).

## `data_install`

`build/data.bzl` has `data_install`, the rule kind of a data package: it lays out the installed files in a tree artifact `<name>` (DESTDIR-relative) and lists them in `<name>.install.list`. It takes the attributes of `nix_install` (`files`, `renames`, `man`, `mlinks`, `links`, `symlinks`), so the install layouts of `build/nix/world/comp_share.bzl` are used as they are. `pkgs/core/data/BUILD.bazel` instantiates one target per share component and the hand-read `etc` target. `build/gen_world_members.py` lists `data_install` among the member kinds, so every data package is a `//:world` member, staged as `<package>/<name>/<DESTDIR path>`. A link whose target is not in the package (`etc/os-release`) is only in the install list, because a tree artifact cannot hold a dangling link.

## Decisions (operator, 2026-12-21)

- Layout: a data package per directory; `etc` is `pkgs/core/etc` (taxonomy-map.tsv).
- `share/mk` is not a build input and not in the default set: Bazel rules replace the `bsd.*.mk` files. Checked: the only default consumer of `share/mk` is `//pkgs/core/share/mk:version_gen.awk` (an awk script, imported with slice 3), not a `.mk` file. Legacy tools that read `share/mk` (`scripts/resolve-freebsd-dirdeps.py`, `tests/native-dirdeps.py`) are authoring-time and test-time only. The `.mk` files stay out of the tree; they become an optional component, installable through the app installation workflow.
- No MTA by default: `share/sendmail`, `etc/sendmail` and `etc/mail` are not in the default set (optional components). Default content that still assumes a local MTA is listed in [the import status](monorepo-import-status.md#default-content-that-assumes-an-mta).

## Not default / not yet

- `share/misc/usbdevs` is built from `sys/dev/usb/usbdevs`; it is installed with the kernel import (#755) and skipped in `pkgs/core/data/BUILD.bazel` until then.
- `share/man`, `share/doc`, `share/examples` (the non-ipfilter, non-smbfs part), `share/syscons`, `share/vt`, `share/tabset`, `share/snmp` and `share/zoneinfo` are imported and their genrules and filegroups build, but the source tree's nix layouts do not install them, so they have no `data_install` target yet; their layout has to be read from the Makefiles (man gzip and MLINKS, `zic` output as `/usr/share/zoneinfo`, the `mandoc.db` index).
- `share/examples/ipfilter` is left behind with the ipf family.
- `etc/group`, `etc/master.passwd` and `etc/shells` are imported but no Makefile of `etc/` installs them; the installer's overlay owns them. `/COPYRIGHT` is `licenses/freebsd/COPYRIGHT`.
- `etc/mtree/BSD.lib32.dist` is not installed (no lib32 in 1.7), nor is `BSD.sendmail.dist`.
