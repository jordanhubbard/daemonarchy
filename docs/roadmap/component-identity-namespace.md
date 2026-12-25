# Component identity: artifact keys that do not depend on repository layout (MONO-001 design note)

- **Status:** active
- **Scope / notes:** design proposal for operator review; nothing in this note is implemented and no existing decision is changed. Verified 2026-12-24: `PkgOutputInfo` and `kbi_requires`/`kbi_provides` exist (`build/rules/providers.bzl`, `build/rules/kbi.bzl`), `source-hash`/`recipe-hash` do not; `components/*/component.lock.json` hold Literate AI component identities, a different namespace from this proposal
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending operator decision; the evidence that motivates it is measured below
- **Method:** reading `build/nix/defs.bzl`, `build/nix/world` (the imported legacy Nix layer), `build/world.bzl`, [package-cache-design](package-cache-design.md), [distribution-format](distribution-format.md) and [shared-caches](shared-caches.md), and what the importer did to the layout. Nothing here was measured on a cache server.

## The problem

Two key families embed the place a package lives:

1. **Bazel remote cache keys.** An action key covers the command line, the environment and the digests of the inputs *with their execroot-relative paths*. `bin/echo/echo.c` (daemonarchy-src) and `pkgs/core/echo/echo.c` hold the same bytes and give different keys, and so do all the outputs that depend on them. Everything cached for daemonarchy-src is cold for the monorepo, by construction, once. The key stays path-dependent after the move too: relocating a package (for instance `pkgs/core` to `pkgs/devel`, as the taxonomy rename did) invalidates its cache entries and those of every dependant.
2. **Names derived from paths.** The legacy Nix layer names a package from its source directory (`component_name("bin/ls")` is `bin_ls`, pname `bin-ls`), and `build/world.bzl` stages by package path (`<name>/usr/src/<machine>/<package>/<file>`), so a Nix store path and a staged tree both change with the layout unless something pins the name.

The importer already keeps (2) stable on purpose: the `dir` of a `build/nix/world/comp_*.bzl` entry is kept as the source directory, so pnames do not move. That is an accident of one list, not a namespace.

## Proposal: a component identity that is a tuple, not a path

Every Nix package and every distribution artifact is keyed by

```text
id = (origin, name, version, source-hash, recipe-hash, abi)
```

| Field | What it is | Layout independent because |
|---|---|---|
| `origin` | Where the code comes from, as a name: `freebsd` (the in-tree FreeBSD-derived code), `daemonarchy` (first-party), `ports:<category>/<name>` for a converted port, `upstream:<project>` for a vendored upstream | it names an authority, not a directory; the path map and the provenance TSVs already record the old and new locations of every file |
| `name` | The stable package name: today's pname (`bin-ls`, `libc`), a short slug that is never derived from a path again after the first release | chosen once, kept in `PkgOutputInfo.pname`; moving a package does not rename it |
| `version` | `PkgOutputInfo.version` | unchanged |
| `source-hash` | SHA-256 of the package's input *content*: the sorted list of (path relative to the package root, SHA-256 of bytes) of its sources, headers and the closure of the sources of its in-tree dependencies | relative to the package root, so moving the package leaves it unchanged |
| `recipe-hash` | SHA-256 of the build recipe in layout-free form: rule kind, attributes with labels replaced by the `id`s of their targets, flags, toolchain id | labels are replaced by identities, so a `deps` list means the same thing in any layout |
| `abi` | The ABI id of [shared-caches](shared-caches.md) (`freebsd16.0-amd64-<12 hex>`), the KBI digests of `PkgOutputInfo.kbi_requires/kbi_provides` | already layout free |

The identity string is `<origin>/<name>@<version>+<source-hash:12>.<recipe-hash:12>/<abi>`; the full 64-hex digests live in the manifest.

### Where each key family uses it

- **Nix store path.** The output hash input is `id`, not the Bazel label or path. `nix_pkg` already writes `origin`, `pname`, `version` into `meta.json` and `default.nix`; it gains `source-hash` and `recipe-hash` there (computed by `nixtool stage` from the staged input list, which it already reads).
- **Distribution artifacts.** The path manifest of [distribution-format](distribution-format.md) carries the `id` next to the ABI id it already has. Chunk digests are content addressed and stay as they are; set manifests list path-manifest digests, so they are untouched.
- **Bazel remote cache.** Bazel's own action keys cannot be made path independent; this is its design. Two options, to be decided by the operator:
  1. *Accept one cold start* per layout change and keep the layout stable after the import (the importer's map is the last move). No work, honest about the cost.
  2. *An artifact-level cache in front of Bazel*: before building a package, look up `id` in the object store (`bazel-remote` or MinIO of the shared build cache, key `ac/pkg/<id>`), and use the stored `nix_pkg` output when present, so a relocated package is a lookup, not a rebuild. This is the same idea as the Nix cache by ABI, one level up, and it is the only way a cache hit survives a move. It needs `source-hash` and `recipe-hash` to be cheap to compute: both are computed by a small rule over the package's own file list and attribute text and do not require building anything.
- **Remote-cache layout key.** Whatever option is chosen, the Bazel cache continues to be partitioned by ABI id (the `<abi>/bz` partition of the shared Bazel cache; there is no `build/cache` directory in the tree, see [shared-caches](shared-caches.md)); the identity adds nothing to that partition.
- **Literate AI.** A component's owner is recorded against `origin/name`, not the directory (the lineage deviation in [import mechanics](monorepo-import-mechanics.md) already keeps `litai` identities out of the importer).

### Migration from today

1. `name` is frozen from the current pnames. For legacy components that is the `dir`-derived name (`bin-ls`); `build/nix/world` already preserves it. For packages that moved or were merged by dedupe, the table in [dedupe decisions](monorepo-dedupe-decisions.md) records the surviving name.
2. `origin` is read from the provenance TSV of the import (`build/fetch/provenance/<repo>/<slice>.tsv`) and the path map's `imports` records; ports carry their port origin, the rest `freebsd`.
3. `source-hash` and `recipe-hash` are added to `meta.json` without changing store paths, as an audit field first. Only when two layouts have been shown to give equal hashes for the same package (the stage comparison of the importer extended to hashes) do store paths and the artifact-cache lookup start to use them.

### What this does not decide

- Whether option 1 or 2 of the Bazel cache is wanted; option 2 is new work (a lookup in `nix_pkg` consumers and a writer on builders).
- Hash collision or ordering rules beyond SHA-256 of canonical JSON, which `distribution-format.md` already uses.
- Signing: identities are unsigned data; the set manifest signature at the final remote-signing step covers them (SIGN-001 is unchanged).

## Acceptance for a later implementation

- `id` of `echo` is equal in the old layout (`bin/echo`) and in the monorepo (`pkgs/core/echo`) on amd64 and aarch64.
- Moving a package directory (a test fixture) leaves its `id` unchanged and changes it when one source byte changes.
- A relocated package is served from the artifact cache without running its compile actions (option 2 only).
