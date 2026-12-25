# Release engineering on Bazel and Nix, and incremental builds (RELENG-170, BUILD-002 plan)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals RELENG-170 and BUILD-002
- **Completion / archival evidence:** pending. This is a plan. Nothing here is implemented beyond the Bazel test targets already on main, and no release was built with it.
- **Method:** read of the scripts in `scripts/` and of [build performance](build-performance.md) on 2026-12-16. Stage boundaries below are read from script headers, not from a run.

**Status (2026-12-24):** the direction below is largely built on main: `//:world` builds under Bazel, `build/nix` makes Nix packages, and world builds run on the farm (see [the 1.7 status](release-1.7.0.md#status-on-main-2026-12-24)). The "Nix wraps poudriere" stopgap and the `scripts/` stage list were not re-read for this note and are historical; poudriere is not a 1.7 build tool. Release images are not built yet.

**Build tools are C++ (operator decision, 2026-12-24).** Python is not a base build-time or run-time requirement: `//:world` and the Bazel rules it runs do not call `python3`. The tools of the Nix and distribution rules are `//build/tools:nixtool` (`stage`, `index`, `port`, `port-index`, `abi`, `kbi`, plus the maintenance verbs `check`, `gen-components`, `apply-exports`) and `//build/tools:disttool` (`pack`, `stat`, `measure`, `mkindex`, the manifest-to-set verbs and `dist-set`). `nix_pkg`, `nix_system_index`, `nix_port`, `nix_ports_index`, `abi_fingerprint`, `kernel_kbi` and `dist_set` take them as `executable = True, cfg = "exec"` attributes, so they are built for the machine that runs the build (a FreeBSD worker, or the Linux development host) and no interpreter is needed. They reuse the dnix library for hashes, JSON, canonical manifests and NAR restore. Their outputs are byte for byte those of the Python tools they replaced (`build/nix/stage.py`, `index.py`, `ports/nixport.py`, `ports/nixindex.py`, `build/dist/dist.py`, `mkindex.py`, `build/closure/mkdist.py` and the `python3` heredocs of `abi.bzl` and `kbi.bzl`); [python-removal](python-removal.md) has the evidence. The release scripts named in the stage table below are not part of `//:world` and are unchanged.

## Direction (operator decision, 2026-12-17)

This replaces the "Nix wraps poudriere" stopgap below as the target:

1. **A bootstrap mechanism of our own**, so building no longer depends on `pkg` for anything.
   What it must contain (a compiler, a make-free build tool, Bazel and Nix themselves) is not
   yet worked out; the first task is to list exactly what the builders take from pkg today.
2. **src and ports both build exclusively with Bazel.** No make or poudriere in the 1.7 build path.
3. **Bazel build rules generate Nix packages by default.** A target's output is a Nix package, not
   only a binary or an image.
4. **A builder host generates the full Nix package cache from those rules.**
5. **The cache tests the peer-to-peer installer** from the [package cache design](package-cache-design.md):
   it discovers caches on the local network, or is pointed at an upstream cache, or both.

6. **Fleet parallelism is first class.** The Bazel build for src and ports must spread package builds
   across the FreeBSD worker fleet (named by the operator: msibsd.local, freebsd.local and
   macdaemon.local), not run on one host. This means remote execution or an equivalent scheduler
   with per-worker platforms; the choice is open and is part of the design work.

7. **Signing keys are not stored on build hosts.** Build workers may be ephemeral and are
   distributed and parallel, so no key, and no long-lived secret, may live on one. See the
   [remote signing design](remote-signing-design.md).
8. **Signing is decoupled from building.** Every build produces unsigned artifacts only, and developer
   test and staging loops need no signing machinery. Signing is a later release step over finished digests.

The operator also asked (2026-12-17) that earlier decisions be challenged for 1.7: poudriere, `pkg`
and `make` are not used, so anything in this plan or in the retained-project draft that assumes them
is superseded.

9. **Release engineering and development are agentically assisted.** Procedure goes into skills, not code. Where
   code is needed it is controlled by configuration. The first example is worker setup: the
   fleet-workers skill (`.claude/skills/fleet-workers/SKILL.md`) holds the procedure (set up, verify, create
   FreeBSD VM workers, spread the suite over N workers) and [`fleet/config.json`](../../fleet/config.json) the profile
   (packages, links, test exclusions, VM sizing, cache settings). The only code is the shared-cache server, which
   a server has to be. The config holds no host names, addresses or keys; the operator supplies those at run time.

Nothing in 1-9 exists yet, except the worker skill and its config, which were used to add and check workers. The ordering constraint is that 1 and 2 come before 3 and 4, and
the Nix FreeBSD sandbox (NIX-002) must work on a native worker before 3 can be claimed. Native
amd64 work runs on the fleet workers named in item 6. mudflap, named earlier for the retained-project build, no longer exists.

## Where release building is today

A release is a chain of shell and Python scripts, run by hand on specific workers:

| Stage | Today | Runs on |
| --- | --- | --- |
| Package selection and reuse | `release-input-graph.py`, `package-dag.py`, `package-reuse-inventory.py`, `native-package-plan.py` | any host, read-only |
| Package build | `build-release-packages.sh` (poudriere dry run, seed, bulk) | native FreeBSD, per architecture |
| Package feed | `package-feed-manifest.py`, `-stage.py`, `-upload.py`, `cache-release-sets.sh` | any host; upload needs credentials |
| Image assembly | `iso-stage.sh`, `make-efi-iso.sh` (makefs, mkimg), `media-layout.py` | native FreeBSD, root |
| Boot signing | `scripts/key-windows/*` | madmax; keys never leave it |
| Verification and publish | `verify-release-assets.py`, `release-check-*.py`, `master-release.sh` | mixed |

The graph tools already hash inputs and record when a unit can be reused
(`release-input-graph.py`, `verified-artifact-cache.py`). So the first Bazel and Nix
work is to give that graph an executor, not to invent one.

## What can and cannot move

**Moves to Bazel now.** Anything that is pure computation over files: the planners and
manifest tools, the docs and release checks, `verify-release-assets.py`. These are
hermetic in the same way the 92 existing test targets are, and the per-target traced
inputs (`tests/inputs.bzl`) already give correct invalidation.

**Moves to Nix, and needs the FreeBSD sandbox first.** Package builds. Upstream Nix has a
jail-based FreeBSD derivation builder, so a package build becomes a derivation whose inputs
are the pinned source and port trees. This depends on NIX-001/002 being demonstrated on a
native FreeBSD worker. (Superseded: 1.7 builds packages natively with Bazel and emits Nix packages from them; no poudriere. The sentence below was the stopgap.) Until then poudriere stays the package builder and Nix would only
wrap it, which is not the goal and is not claimed.

**Stays outside both.** Signing. Keys stay on the key worker; Bazel and Nix may produce the
unsigned bundle and consume the signed result, but must never see key material. The
`key-windows` scripts remain the only signing path, and publishing to GitHub stays an explicit
operator step.

**Cannot be hermetic on Linux.** `makefs`, `mkimg` and the ISO steps need FreeBSD and root.
Bazel can schedule them only on a FreeBSD execution platform, and its host support for FreeBSD
workers must be tested before any promise. This plan does not assume it.

## Proposed order

1. **Checks and planners as Bazel targets** (small, testable on Linux now). Done in part: 92 test targets.
2. **Release graph as a Bazel graph.** Generate `BUILD` files from `release-input-graph.py` output so a unit's inputs are its Bazel deps. Verify by checking that the Bazel input digest and the existing reuse decision agree on a past release.
3. **Package build as Nix derivations**, after NIX-001/002 results from an actual FreeBSD worker, one small package first.
4. **Image assembly as a Bazel action on a FreeBSD platform**, outputting the unsigned ISO and its manifest.
5. **Signing and publish unchanged**, fed by step 4's output.

## Incremental builds (BUILD-002)

The goal: a change rebuilds only what depends on it, from source to image. What that needs, in
order of cost:

- **Package level.** `build-release-packages.sh seed` already hard-links unchanged packages from
  the previous release. Making that decision come from input hashes rather than a hand list is
  step 2.
- **Image level.** Today `make-efi-iso.sh` rebuilds the whole ISO from a tar image. An overlay
  change (the installer scripts, for example) should rebuild only the layer that holds it plus the
  final assembly. This needs the image split into layers, which is a design change to be proposed
  separately; it is not obtainable from build-system choice alone.
- **Source level (kernel and world).** The pinned FreeBSD trees build with their own dependency
  tracking. Per [build performance](build-performance.md), a whole-tree graph with native context
  does not yet exist, so Bazel cannot own it. Until it does, incremental behaviour here is the
  upstream `make` behaviour.

## How completion would be shown

- RELENG-170: a release whose package set, image and manifest were produced by Bazel and Nix
  targets, with the exact artifact digests and the worker that built them, and a release check
  passing on those artifacts.
- BUILD-002: a recorded pair of builds showing that a one-file change rebuilt a stated, small set of
  targets, with timings from the actual workers.

Neither exists yet.

## Fleet-shared Bazel cache trial (2026-12-17, small positive result)

Two FreeBSD workers ran Bazel 9.3.3 on byte-identical source trees (950 files, the same combined
SHA-256) with a plain HTTP remote cache. The first worker (msibsd.local) ran with a fresh output
root and uploaded results. The second (macdaemon.local) ran with a fresh output root and uploads
off.

The first attempt, a full 92-target run, showed no remote hits. The cause was the trial cache
server, not Bazel or the action keys: it answered HTTP/1.0, which Bazel's client rejects
("HTTP version 1.1 is required"), and the full run's script had filtered the warning out. Action
keys were identical on both workers.

After the server was fixed to HTTP/1.1, a two-target run (`docs_lifecycle_py`,
`docs_release_sync_py`) gave `4 remote cache hit` on the second worker, with both tests reported
as cached. This shows that a result built on one FreeBSD worker is reused on another from a shared
cache. It does not yet cover the full suite, a cache that is discovered rather than named, or
authentication. The trial server was unauthenticated and was stopped afterwards.

### Full-suite follow-up (2026-12-17)

With the server fixed, the same two workers ran the whole suite (93 targets, excluding `installer_progress_py` and
`qemu_worker_py`) on byte-identical trees of main at `18d0f9dc`, each with a fresh output root. The first worker
(msibsd.local) built and uploaded: 93 of 93 tests passed natively in 60.6 s, with 186 action entries and 559 content
entries in the cache. The second (macdaemon.local), with uploads off, executed none: `559 processes: 186 remote cache
hit, 466 internal`, 93 of 93 tests passed from the cache, 23.3 s. So a full suite built on one FreeBSD worker is reused
on another. The cache was a plain unauthenticated HTTP server for the trial, was stopped afterwards, and discovery by
name or mDNS and authentication are still untested. These are test results, not package builds: the same reuse for
src and ports package builds (BAZEL-001) is not shown.

### Fanout across five workers (2026-12-17)

The operator asked for proof of fanout at more than two workers. Five FreeBSD workers took part: three physical or
bare-metal hosts on 16.0-CURRENT (24, 16 and 8 CPUs; one with JDK 25, the others JDK 21) and two new 4-vCPU, 4 GB
virtual machines on FreeBSD 15.2-RELEASE, created from the official cloud-init image on a KVM host. Every worker was
set up and verified by the fleet-workers skill (`.claude/skills/fleet-workers/SKILL.md`) (two Bazel tests each).

Method: one source tree on every worker (the same 884 files; the only difference was `MODULE.bazel.lock`, which Bazel
rewrote on the two VMs during verification). The 93 test targets, minus the two excluded ones, were split round-robin
into five disjoint shares of 18 or 19. All five workers ran their share at the same time, each with a fresh output
root, uploading to one shared HTTP cache. Then one 16.0-CURRENT worker ran all 93 with a fresh output root and uploads
off.

Results:

- All five shares ran in parallel. Wall time for the parallel phase was 146 s; per worker the time was 19, 20, 36, 57
  and 146 s (the 8-CPU worker was the slowest). 90 of the 93 tests passed. Three failed natively on the 15.2 VMs
  (`native_package_plan_py`, `native_tree_discovery_py`, `verified_artifact_cache_py`) and passed on 16.0-CURRENT.
  Their causes were not diagnosed.
- The consumer got 112 remote cache hits and executed 37 of the 93 tests locally; all 93 passed. The 37 are exactly
  the two VM shares. Results from the three 16.0-CURRENT workers (56 tests) were reused, including a result built on
  JDK 25 and used on JDK 21. Results from the 15.2 VMs were not: the test-runner action key differs between 15.2 and
  16.0-CURRENT while the printed command line and environment are identical, and the cause was later found to be Bazel itself: the 15.2 package repository ships 9.2.0 and the repository pins 9.3.3 (see [the 1.6.2 plan](release-1.6.2.md)).

So fanout works across five workers in one run and sharing works within one OS release. Sharing across releases did
not. This is static partitioning over a shared cache, not remote execution, and it runs tests, not package builds.
The cache server was unauthenticated, was stopped by its process id and its directory removed; the Bazel servers
started for the trial were shut down. The two VMs were left running.

