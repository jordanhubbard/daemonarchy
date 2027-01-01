# Daemonarchy project

Release status: this is unreleased Daemonarchy 1.7; these documents describe the finished system.

Daemonarchy 1.7 is developed in one monorepo on `main`. The product
combines a FreeBSD-derived kernel, the Hyprland desktop, base utilities,
drivers and third-party packages. Bazel owns the build graph, Nix packages and
`DIST-001` describe distributable closures, `dnix` handles signed installation
and generations, and `farmd` executes local and distributed jobs.

The monorepo source and implementation are the authority. A design, contract,
controller check or passing build target establishes only its own scope; it
does not establish a released image or accepted hardware behavior.

## Goals

The goal IDs remain stable for the [Component contracts](components/)
and [architecture map](docs/architecture/design-traceability.md).

- **G1 — Install safely:** select storage explicitly, preserve unrelated data,
  verify signed inputs and report actual installation completion.
- **G2 — Integrate the desktop:** deliver coherent sessions, services, menus,
  artwork, applications, networking and peripherals on supported machines.
- **G3 — Update recoverably:** select compatible base, kernel, driver and
  application closures, switch system generations and demonstrate rollback.
- **G4 — Diagnose reliably:** provide bounded, private diagnostics and
  console-approved remote access with clear ownership and revocation.
- **G5 — Preserve trust:** verify boot, package and artifact identities while
  protecting credentials and existing firmware trust.
- **G6 — Release honestly:** bind published artifacts to exact source and
  toolchain inputs, named acceptance results and explicit limitations.
- **G7 — Make progress useful and engaging:** provide accurate visual progress,
  safe parallel acquisition/installation and responsive package interfaces.
- **G8 — Account for the complete operating system:** retain source provenance
  and express selected base, kernel, driver and application dependencies in the
  monorepo graph and distribution manifests, with explicit omissions and variants.
- **G9 — Build and package substantially faster:** use native Bazel rules,
  incremental outputs, shared caches and farm scheduling, and measure
  equivalent end-to-end workloads on the actual target workers.

## Development source and responsibilities

| Area | Authority on `main` |
| --- | --- |
| Kernel, base and libraries | `pkgs/kernel`, `pkgs/core`, `pkgs/libc` and related categories |
| Device drivers | `pkgs/drivers-*` and the kernel interfaces they depend on |
| Desktop and third-party applications | Packages under `pkgs/<category>/<name>` |
| Native services, farm and interfaces | `system/` and their packaging rules |
| Build and distribution graph | `build/`, `MODULE.bazel`, `BUILD.bazel` and `profiles/` |
| Provenance and generated catalogue | `SOURCE.json`, `build/fetch/` and `pkgs/INDEX` |
| Product contracts and scoped evidence | `components/`, `docs/` and `verification/` |

All development for this line lands in `jordanhubbard/daemonarchy` on `main`
first. The former source, ports, desktop and compatibility siblings retain
historical source and separate `release/1.6.x` maintenance. The upstream
`jordanhubbard/omarchy` mirror is outside the consolidation. Native package
rules replace the old Makefile/poudriere build path; optional `/usr/src` and
`/usr/ports` directories are monorepo views.

## Dependencies and platform boundaries

The implementation retains FreeBSD-derived kernel facilities and upstream
source provenance, but compatibility with the older FreeBSD ABI, ports and
package model is not a goal for the monorepo line. Supported target architectures
are amd64 and aarch64; actual image and device support requires evidence on
those targets. Linux and macOS controllers do not establish target acceptance.
The Linux application, container and foreign-driver goals remain separately
scoped in [the release plan](docs/roadmap/release-1.7.0.md).

Build inputs are declared by package rules, source records, the pinned Bazel
version and toolchains. Controller-side Literate AI authority tooling is
separate from Bazel execution and from the shipped runtime; installing it does
not build the operating system or qualify a release. Component contracts keep
stable responsibility boundaries and may retain historical adoption context;
their original contract count is not a count of monorepo build units.

## Completion and release acceptance

The monorepo holds the import, the native build rules, the Nix and
distribution tools and the farm. Each result's scope is recorded in its
evidence record: the [farm build record](docs/roadmap/farm-world-build-2026-12-23.md),
the [release DAG review](docs/roadmap/release-dag-review-2026-12-25.md),
the [package-engine record](docs/roadmap/dnix.md) and the
[Python-removal record](docs/roadmap/python-removal.md). A recorded result
states its own scope; it is not release acceptance.

The `base` and `desktop` manifests are blocking release gates on their selected
architectures. `everything` is advisory and reports failures separately.
Kernel and boot behavior, complete distribution closures, installation,
rollback, desktop rendering and device support each require their own exact
artifact and runtime evidence. The
[active queue](docs/roadmap/active-work.md),
[release plan](docs/roadmap/release-1.7.0.md) and
[ROADMAP.md](ROADMAP.md) record the remaining work and acceptance criteria.

`VERSION` and `literate.project.json` identify the development line. Published
artifact identity is recorded in [release/current.json](release/current.json),
separately from `main`. The multi-repository guides and the 1.6.x maintenance
workflow are on `release/1.6.x`.

## Working agreement

Use [HACKING.md](HACKING.md) for development commands and [SKILL.md](SKILL.md)
for authority and evidence. Keep source, published tags, artifacts and signing
material intact. Do not discard other contributors' active work; use isolated
worktrees. Failed tests and missing qualification are reported as they are; a
plan, controller check or historical result is not a claim of product support.
