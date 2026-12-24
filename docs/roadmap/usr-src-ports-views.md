# Optional /usr/src and /usr/ports views of the monorepo (MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** `tools/mkviews/mkviews_test.sh` (fixture cases and a smoke test of the real tree: both views have no dangling links); a run on 2026-12-23 produced 1,943 src links for 84,969 files and 2,506 ports links
- **Method:** `tools/mkviews/mkviews.lua` reads the import provenance (`build/fetch/provenance/daemonarchy-{src,ports}/*.tsv`, old path to current path), the `origin` of natively imported ports (`SOURCE.json`, then the BUILD file) and the taxonomy map; written 2026-12-23
- **Related:** [taxonomy](monorepo-taxonomy.md) (browsing aids), [import mechanics](monorepo-import-mechanics.md), [unification plan](monorepo-unification-plan.md)

## Directive (operator, 2026-12-23)

`/usr/src` and `/usr/ports` are **not required** in 1.7. The monorepo is the single, stand-alone source of truth. Both are optional **views**
built from it, as symlink trees, to help people through the transition from the old layouts.

## What they are

- **`/usr/src` view:** the old `daemonarchy-src` layout (`bin/ls`, `lib/libc`, `sbin/ping`, `sys/...`) as links into `pkgs/<category>/<name>`.
- **`/usr/ports` view:** the old ports layout (`<category>/<name>`) as links into the monorepo. An old origin that moved category (`devel/p5-Foo` to `pkgs/perl/Foo`) is still found under its old name.
- Disposable: nothing in the build reads them, nothing is written through them as the source of truth, and they are rebuilt, never merged.

## Use

    tools/mkviews/mkviews.sh --src /usr/src --ports /usr/ports      # as root, or any directory you own

The destination is never defaulted. It must be absent, empty, or a view made earlier (it carries a `.daemonarchy-view` marker); anything
else is refused, so an existing `/usr/src` is never overwritten. The new view is built beside the destination and swapped in.

## How they stay correct

The provenance is the only input, and `rename_taxonomy.py` rewrites it when components move, so a taxonomy change (for instance the
per-ecosystem categories replacing `pkgs/dev`) needs only a re-run. An old directory becomes **one** directory link when every file in it
maps into one component directory (`pkgs/<category>/<name>`, three levels or more) with the same layout; otherwise it is a real directory
of links. Collapsing into a category or into a top-level directory is refused, because it would show everything that lives beside it.
Entries whose target no longer exists are skipped and counted, so there are no dangling links.

## Not covered

- Files of the old trees that were left behind (see [import status](monorepo-import-status.md)) are absent from the views.
- Ports that are not imported yet (`port-pending`) have no entry until they are.
- The views are read-mostly conveniences: `make` in a linked directory works through the make shim, which resolves the real path.
