---
name: literate-ai
description: Maintain the Daemonarchy monorepo, product contracts, source provenance and scoped acceptance evidence.
metadata:
  author: "Daemonarchy maintainers <jordanhubbard@users.noreply.github.com>"
---
# Working on Daemonarchy

Start with [the documentation index](docs/README.md), [README.md](README.md),
[PROJECT.md](PROJECT.md), [ROADMAP.md](ROADMAP.md) and
[the architecture and acceptance map](docs/architecture/design-traceability.md).
[HACKING.md](HACKING.md) owns current development and build/test commands.
[The active queue](docs/roadmap/active-work.md) and the selected Component
contract own work scope and acceptance.

## Current development source

`main` is the unreleased monorepo line. Kernel, base, drivers, desktop and
third-party package work belongs in `jordanhubbard/daemonarchy`, with component
source under `pkgs/`, native services under `system/`, Bazel rules under `build/`
and distribution manifests under `profiles/`. All changes land on `main` first;
use `git cherry-pick -x` for a later release branch.

Bazel owns the native build graph and emits Nix packages; `farmd` executes jobs,
`farmctl` coordinates builds, and `dnix` supplies signed distribution and system
generations. Use the current implementation and source records as authority.
Do not replace them with generated specifications or restore the retired
Makefile/poudriere release path on `main`.

The former sibling Daemonarchy repositories retain historical source and
`release/1.6.x` maintenance. That line has an operator exception permitting
fixes directly on its release branches without a mandatory forward port.
Its procedures stay on those release branches, not in the guides for `main`.
The upstream Omarchy mirror is outside this monorepo's scope.

## Work ownership and evidence

Use isolated worktrees beneath the canonical `.worktrees/` directory. Preserve
other agents' branches, dirty files and running jobs. Use
`litai project tracker inspect` and
`litai project guidance --operation develop` for forge/policy guidance,
`litai work record` for new stable work IDs, and
`litai project validate` for authority validation.

Run tests appropriate to the changed component and `litai verify`; report
missing authority, lock, receipt and documentation gates honestly. These
metadata checks do not execute a native operating-system build. Native
FreeBSD, VM and hardware claims must come from the actual workers and exact
artifacts. A controller result or manifest build is not complete release
acceptance. Record remaining integration and qualification work in the queue.

Preserve source provenance, published tags and artifact bytes. Keep signing
keys, credentials, private worker addresses and raw debugging evidence out of
committed authority. Never synthesize a passing receipt, self-attest the human
documentation-review marker or broaden historical test results. Use CodeGraph
when its local index exists, as directed by [AGENTS.md](AGENTS.md); do not add
source indexing unless the operator explicitly chooses it.
