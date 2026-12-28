# Product architecture and acceptance traceability

[PROJECT.md](../../PROJECT.md) defines the goals for **unreleased Daemonarchy
1.7 development** on `main`. The implementation is the monorepo: `pkgs/`,
`system/`, `boot/`, the Bazel graph and distribution manifests. The Component
contracts below describe logical product responsibilities, not separate
repositories, generated replacements or proof of completed release acceptance.

| Goals | Component | Monorepo implementation | Acceptance boundary |
| --- | --- | --- | --- |
| G1, G7 | [Installer](../../components/installer/component.md) | `pkgs/sysutils/daemonarchy-install`, the dnix engine and `system/installer-ui` | Explicit storage selection, unrelated-data preservation, verified inputs and actual completion |
| G2, G7 | [Desktop](../../components/desktop/component.md) | Desktop packages in `pkgs/`, services and visual interfaces in `system/` | Greeter, authenticated session, input, application rendering and native device behavior |
| G2 | [Compatibility](../../components/compatibility/component.md) | Ported package source and native compatibility interfaces in the monorepo | Version-specific application, service and peripheral results; unsupported paths fail explicitly |
| G3 | [Updates](../../components/updates/component.md) | `pkgs/sysutils/daemonarchy-pkg/dnix` and signed distribution/generation tools | Compatible closures, preserved user data, atomic generations and actual rollback/return |
| G4 | [Diagnostics](../../components/diagnostics/component.md) | Native diagnostic tools, observers and boot-trace tooling | Approval, revocation, bounded private evidence and honest abrupt-loss handling |
| G5 | [Verified boot](../../components/verified-boot/component.md) | `boot/`, signing tools and kernel trust interfaces | Exact signed closure, enforcement/rejection and recoverable maintenance |
| G6, G8, G9 | [Release](../../components/release/component.md) | `build/`, `profiles/`, `system/farmd-cpp`, package provenance and release reports | Complete selected closures, exact inputs, per-ABI build results and scoped native/runtime acceptance |
| G3, G7 | [Package engine](../../components/package-engine/component.md) | dnix, `daemonarchy-pkg`, signed `DIST-001` acquisition and Nix generations | Dependency closure, integrity, safe parallel operations, interruption and recovery |

## Source custody and build ownership

All new development for this line lands in `jordanhubbard/daemonarchy` on
`main` first. Kernel, base, drivers, desktop and application changes belong
here. The former sibling repositories retain their old release branches and
source history; they are not required peer checkouts for monorepo development.
The upstream Omarchy mirror remains outside this consolidation.

`SOURCE.json`, patches and `build/fetch/provenance/` retain upstream identity
and import custody. `MODULE.bazel`, package rules and selected toolchains define
execution inputs; `pkgs/INDEX` and the world-member lists are generated from
the retained tree. `profiles/` defines distribution roots and architecture
selection. A missing or excluded root must remain visible in build reports.
See [the package guide](../../pkgs/README.md) and
[distribution manifests](../roadmap/distribution-manifests.md).

Bazel builds the components and emits Nix packages. The C++ Nix/distribution
tools under `build/tools/` and dnix implement packaging and acquisition.
`farmd` executes jobs; `farmctl` coordinates their source, dependency graph,
worker placement and reports. A farm of one is valid; a larger fleet is opt-in.
Optional `/usr/src` and `/usr/ports` are generated views, and `make` / `pkg`
are compatibility command shims. None is a second build system.

## Cross-component invariants

- Distribution roots are explicit and architecture-specific; an advisory
  `everything` result cannot mask a failed blocking `base` or `desktop` result.
- Kernel, module, library and package identities must agree with the selected
  ABI/KBI and signed closure. Source presence is not native qualification.
- Privileged installation, package trust and disk ownership stay in the engine;
  visual interfaces and extension callbacks do not grant those privileges.
- Signing credentials stay off build hosts and out of source, actions and caches.
- Failure, cancellation, worker loss and interruption retain useful evidence;
  missing completion is never converted into success.
- Updates preserve unrelated data and support demonstrated rollback. A package
  operation alone does not prove the complete system boots or renders.
- Historical test and release records keep their original artifact identities
  and scope. They do not establish acceptance for the monorepo system.

## Acceptance inventory and release scope

The [active queue](../roadmap/active-work.md) and
[release plan](../roadmap/release-1.7.0.md) own unfinished work. The
[required closure](../roadmap/monorepo-closure.md),
[manifest build guide](../release-builds.md),
[boot plan](../roadmap/boot-path-replacement.md),
[installer design](../roadmap/nix-installer.md) and
[foreign-driver specification](../roadmap/linux-driver-loader-spec.md)
define separate acceptance boundaries.

The [farm build record](../roadmap/farm-world-build-2026-12-23.md),
[DAG review](../roadmap/release-dag-review-2026-12-25.md) and
[shard I/O audit](../roadmap/shard-io-audit-2026-12-25.md) are dated evidence.
Portable tests, a staged world, package creation and a controller report do not
substitute for boot, installation, desktop or physical-device results.
No monorepo-system release is claimed by this documentation update.

## Authority tooling

Literate AI validates project contracts, roadmap metadata, locks and receipts.
It does not replace Bazel execution or create native qualification by inspection.
Run `litai project validate` and `litai verify` and report all failed gates;
never synthesize `verification/current.json` or a passing receipt.

The project's Literate AI source-intelligence provider remains `none`. This is
separate from the operator-enabled local CodeGraph developer index described
in [AGENTS.md](../../AGENTS.md); do not enable new indexing or treat an index as
build evidence. Human review of the documentation authority marker is separate
from editing the guides; agents must not self-attest it.

<!-- literate-ai:authority-reviewed sha256:b14949086cd3fac2642e7650199cb736c167047d06636c64c3e99fa173b306e2 -->

The retained original-source and adoption inventories under `verification/`
remain historical evidence. They are not a current catalogue of every monorepo
file or a passing build receipt. Older multi-repository procedures belong on
`release/1.6.x`, not in this development architecture.
