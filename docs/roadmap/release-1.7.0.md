# 1.7.0 plan: native Bazel builds and Nix package management

- **Status:** deferred
- **Owning queue item:** [BAZEL-001](active-work.md#bazel-001-transform-freebsd-source-and-ports-into-a-native-bazel-build-system)
- **Additional release goal:** [NIX-001](active-work.md#nix-001-adopt-nix-as-the-native-freebsd-package-management-system)
- **Completion / archival evidence:** pending native implementation, complete distribution cut-over and measured acceptance on both architectures

## Operator decision and release order

On 2026-12-05 the operator assigned a complete transformation of FreeBSD's
build and packaging system to 1.7: **native Bazel builds and Nix package
management**. These are selected systems, not optional experiments or wrappers
around an otherwise unchanged whole-tree build and package workflow.

Ship 1.6 first using the current native FreeBSD build, Poudriere/pkg and image
tools. The transformation does not block 1.6. Current native correctness,
installation, desktop, upgrade/recovery, artifact-integrity and signing
requirements remain required for 1.6. No unfinished adoption or optimization
work becomes complete through this deferral.

FreeBSD remains the target operating system. The new build and package
systems must work natively on amd64 and aarch64 and cover the distribution's
source, kernel, loader, libraries, applications and selected ports closure.

## Native Bazel build system — BAZEL-001

- Define real compilation, linking, generated-file, kernel and loader actions,
  with complete source, shared-input, toolchain, sysroot and option identities.
- Translate or replace the required source and ports build definitions with
  native Bazel rules and explicit dependency edges. Invoking an opaque
  `make buildworld` or `poudriere bulk` command is not the completed system.
- Support correct incremental invalidation, content-addressed action reuse and
  dependency-ready parallel execution across qualified workers.
- Build the complete selected distribution and installer images, with exact
  provenance for each product and package. Preserve upstream import and patch
  workflows, published releases and existing acceptance coverage.

## Native Nix package management — NIX-001

- Implement and qualify the Nix store, daemon, package definitions and runtime
  dependency closures on native FreeBSD for both architectures.
- Consume the Bazel-built products as reproducible, versioned Nix packages.
  Define base, kernel, module, firmware and boot-file ownership and activation
  alongside application packages and service integration.
- Provide authenticated binary caches, installation, upgrades, rollback and
  safe garbage collection, integrated with the installer and desktop tools.
- Define and test migration from 1.6, including boot-environment recovery,
  trust continuity, preserved user data and coexistence during the transition.
  Nix package management must be operational rather than a front-end name for
  unchanged pkg transactions.

## Acceptance and cut-over

Retain matched native baselines and exact source, options, toolchain, worker
and cache identities. Measure clean, unchanged, changed-header and changed-port
workloads, including complete image assembly and package delivery. Report
elapsed time, action counts, cache hits and rebuild scope without weakening
correctness, signatures or existing acceptance.

Require actual installation, desktop use, upgrades, dependency resolution,
rollback and garbage collection on both architectures. Admit the new system
only after a complete distribution rehearsal and a demonstrated recovery path.
Metadata inventories, successful wrapper commands and framework configuration
alone do not complete either release goal.

The [earlier build-performance program](build-performance.md),
[source/ports coverage work](freebsd-components.md) and
[parallel-workspace observations](native-workspace.md) remain inputs to this
work. Preserve their failures, measurements and incomplete acceptance rather
than claiming them as delivery of the 1.7 transformation.
