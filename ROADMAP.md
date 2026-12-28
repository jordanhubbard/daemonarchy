# Daemonarchy roadmap

This is the navigation map for **unreleased Daemonarchy 1.7 development** on
`main`. The monorepo is already the development source; release completion and
hardware qualification remain separate work. The
[active queue](docs/roadmap/active-work.md) owns work IDs, and the
[release plan](docs/roadmap/release-1.7.0.md) owns the release gates.

## Current architecture

- One source tree in `jordanhubbard/daemonarchy`: base, kernel, drivers, desktop
  and third-party packages under a common Bazel workspace.
- Native Bazel builds and emitted Nix packages, with signed `DIST-001` sets
  and generation-based installation through `dnix`.
- `farmd` execution on one host or a larger farm, source shards, shared action
  caches and restartable manifest builds through `farmctl`.
- Thin `make` / `pkg` command shims and optional source views, without a second
  Makefile/poudriere build pipeline.

The source import and these implementations are not a declaration that the
remaining release, boot, desktop or hardware gates passed.

## Work and acceptance map

| Track | Implementation and remaining acceptance |
| --- | --- |
| [Monorepo and package coverage](docs/roadmap/monorepo-closure.md) | Source is consolidated; continue package conversion, declared dependencies, complete closure checks and native package qualification. See [MONO-001](docs/roadmap/active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy). |
| [Build and release](docs/release-builds.md) | World/farm results exist; validate per-ABI graph accuracy, fix blocking manifest failures and retain complete reports. `base` and `desktop` block release; `everything` is advisory. |
| [Nix package and installation engine](docs/roadmap/dnix.md) | Signed sets and generations have scoped tests; preserve trust, compatibility, failed-install and rollback boundaries. |
| [Distribution manifests](docs/roadmap/distribution-manifests.md) | Close all selected roots and record excluded/unbuilt references; a partial set is not a complete distribution. |
| [Boot replacement](docs/roadmap/boot-path-replacement.md) | BOOT-001 owns the minimal EFI loader and generation boot contract; implementation and actual boot acceptance are separate. |
| [Installer](docs/roadmap/nix-installer.md) | Qualify fresh installation, storage preservation and generation selection with exact artifacts. |
| [Linux compatibility](docs/roadmap/linux-abi-spec.md) | Linux application/container coverage needs version-specific native evidence; see the [Docker gap analysis](docs/roadmap/docker-gap-analysis.md). |
| [Foreign device drivers](docs/roadmap/linux-driver-loader-spec.md) | Qualify loader/provider interfaces and each device path independently; successful module loading is not hardware acceptance. |
| [Farm source distribution](docs/source-shards.md) | Source locality, scheduling, failure recovery and cache identity; [I/O audit](docs/roadmap/shard-io-audit-2026-12-25.md) records remaining work. |
| [Performance](docs/roadmap/build-performance-1.7-measurements.md) | Keep comparable worker, ABI, workload and cache conditions; build speed and installation speed are distinct measurements. |

Use the [documentation index](docs/README.md) for component guides and the
[architecture map](docs/architecture/design-traceability.md) for responsibility
and evidence boundaries. The [farm record](docs/roadmap/farm-world-build-2026-12-23.md)
is a dated result, not a guarantee for a later commit or a release image.

## Release and branch policy

All monorepo development lands on `main` first. Fixes for a later release branch
are cherry-picked with `-x` after landing. No monorepo-system image has been
published; publication requires the release gates and exact artifact evidence.

The old multi-repository system is maintained on `release/1.6.x`. Its procedures
and release priorities belong on those branches. That exception does not
reintroduce the former build, package or installation model on `main`.
`VERSION`, the project version and release-policy milestone track the upcoming
monorepo release; `release/current.json` retains published artifact identity.
