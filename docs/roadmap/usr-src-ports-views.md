# Optional /usr/src and /usr/ports views of the monorepo (MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** `tools/mkviews/mkviews_test.sh` (33 checks: component directories, shims, `--as`, a real `make` against a recording stand-in, refusal and swap, and a smoke test of the real tree), the installer's unit tests, and the run on a FreeBSD host below.
- **State note:** on `main` the views are built by `tools/mkviews/mkviews.sh` driving `mkviews.lua` (a Lua interpreter is required). The unmerged branch `review/1.7-architecture-shims-and-consolidation` rewrites it in C++17 (`mkviews.cc`) and removes the Lua; this document describes `main` until that merges.
- **Method:** `tools/mkviews/mkviews.lua` reads the import provenance (`build/fetch/provenance/daemonarchy-{src,ports}/*.tsv`, old path to current path), the `origin` of natively imported ports (`SOURCE.json`, then the BUILD file) and the taxonomy map; written 2026-12-23
- **Related:** [taxonomy](monorepo-taxonomy.md) (browsing aids), [import mechanics](monorepo-import-mechanics.md), [unification plan](monorepo-unification-plan.md)

## Directive (operator, 2026-12-23)

`/usr/src` and `/usr/ports` are **not required** in 1.7. The monorepo is the single, stand-alone source of truth. Both are optional **views**
of it, to help people through the transition from the old layouts, and the views can hold more than symlinks: they carry the shim Makefiles, so
the monorepo itself is not cluttered with files used only for compatibility.

## Where things live

- The monorepo is **`/opt/daemonarchy`**, in its own ZFS dataset (`<pool>/opt/daemonarchy`; `<pool>/opt` is `canmount=off` and holds the
  mountpoint, as `usr` does), created by the installer when the user answers yes to the one installer dialog, "Install daemonarchy sources"
  ([installer](nix-installer.md)).
- `/usr/src` and `/usr/ports` are directories built by `tools/mkviews/mkviews.sh` from the installed tree. The old top-level layout (`bin`, `sbin`,
  `usr.bin`, `sys`, ...; the ports categories) is real directories; an old directory that is one monorepo component is a **component directory**:
  a real directory holding a link to every entry of the component (`/usr/src/bin/ls/ls.c` is a link to `/opt/daemonarchy/pkgs/core/ls/ls.c`) and a
  generated `Makefile`.
- The shim `Makefile` of a component (any `make` reads it) has the targets of the [make shim](../make-pkg-shims.md): `all`, `check`/`test`,
  `clean`, `cleandir`, `install` (for a port `package` too), `obj`/`depend` as no-ops. They `cd ${MONOREPO}` (default `/opt/daemonarchy`) and run
  `${BAZEL}` with `${BAZELFLAGS}` (default `--config=freebsd` on FreeBSD, which the build needs). The top level of `/usr/src` has `buildworld`,
  `installworld`, `buildkernel`, `installkernel`. Nothing is written into the monorepo, and the views are disposable: rebuild them any time.
- `mkviews.sh --root DIR --as INSTALLED-PATH --src DIR --ports DIR`: `--as` is the path the monorepo will have when the views are used, for an installer
  that builds in a target root. A destination that exists must be empty or carry the `.daemonarchy-view` marker; anything else is refused, and the new
  view is built beside it and swapped in.

## Shown on a FreeBSD host (2026-12-23, `msibsd`)

`zroot/opt/daemonarchy` mounted at `/opt/daemonarchy` (a clone of the monorepo, 3.6 GB); the two legacy 1.6.1 datasets `zroot/usr/src` and
`zroot/usr/ports` destroyed; `/usr/src` (12,220 links) and `/usr/ports` (2,973 links) rebuilt by mkviews, no dangling link in either;
`make -n all` in `/usr/src/bin/ls` and in `/usr/ports/ftp/curl` with FreeBSD's `make` prints the Bazel commands, and a real `make` in `/usr/src/bin/ls`
builds the component.

## Not done

The per-component `install` target reuses the make shim's `//nix:<component>` convention, which not every component has a target for yet; kernel
targets need `//sys:kernel`. Intermediate directories (`/usr/src/bin`) have no Makefile that builds their children. A signed source set carrying
the tree under `opt/daemonarchy` is not built yet (the installer lays out whatever the set holds).
