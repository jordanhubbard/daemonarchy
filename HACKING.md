# Hacking on Daemonarchy

Release status: this is unreleased Daemonarchy 1.7. The documents describe the finished system.
This guide is for `main`, the **Daemonarchy 1.7 monorepo**.
The published release is recorded in
[`release/current.json`](release/current.json). The multi-repository
procedures of the 1.6.x system live on the `release/1.6.x` branches; they are
not part of the development workflow here.

## Developing Daemonarchy 1.7

Clone `jordanhubbard/daemonarchy`. Its `MODULE.bazel` and `BUILD.bazel` define
one workspace for the kernel, base, drivers, desktop and third-party packages.
The sibling Daemonarchy repositories are not additional development checkouts
for this line. `jordanhubbard/omarchy` remains an upstream mirror outside the
monorepo; source provenance and upstream contribution remain important.

All new work lands on `main` first. A release branch receives a change by
cherry-picking the landed commit with `git cherry-pick -x`. Fixes for 1.6.x are
made directly on `release/1.6.x`. Do not discard other contributors' branches,
worktrees, uncommitted files or running jobs.

```sh
git clone https://github.com/jordanhubbard/daemonarchy.git
cd daemonarchy
git fetch origin
git worktree add -b work/my-change .worktrees/my-change origin/main
cd .worktrees/my-change
```

Create linked worktrees under the canonical repository's `.worktrees/` root.
If Literate AI is installed, `litai project worktree location` resolves that
root. Before taking a tracked issue, use the ownership workflow in `SKILL.md`
and `litai project guidance --operation develop`.

## Prerequisites and platforms

- Use the Bazel version in [`.bazelversion`](.bazelversion), selected by
  Bazelisk or installed explicitly. Do not substitute a distribution's older Bazel.
- Use native FreeBSD workers for FreeBSD package, kernel and runtime results.
  `.bazelrc` provides `freebsd-amd64` and `freebsd-aarch64` configurations;
  [platform setup](build/platforms/README.md) describes the JDK and shell requirements.
- Linux and macOS can host a controller and supported portable tests. Success
  there is not native FreeBSD or physical-device acceptance.
- Lua 5.4 runs the repository catalogue checks. Python 3 runs retained
  documentation and other developer tests; it is not required by the base
  world build or shipped base runtime. Individual third-party package build
  tools and desktop runtime dependencies are selected by their package rules.
- Keep large output bases and caches on suitable storage. Configure them
  explicitly and follow host-local workspace instructions.

```sh
# --output_user_root is a startup option, before the Bazel command.
bazel --output_user_root=/big/bazel-output build \
  --disk_cache=/big/bazel-disk-cache //pkgs/archivers/lz4/...
```

## Build and test a component

```sh
bazel build //pkgs/archivers/lz4/...
bazel test //system/farmd-cpp:release_build_test //tools/portgen:portgen_test

# Run on a native worker of the selected architecture:
bazel build --config=freebsd-amd64 //pkgs/core/ls
bazel build --config=freebsd-amd64 //pkgs/kernel/core:kernel
bazel build --config=freebsd-amd64 //:world
# On an arm64 worker, use --config=freebsd-aarch64.
```

`//:world` stages the imported members in `build/world_members.bzl`; it is not
by itself a bootable or qualified release. Select tests for the changed
component instead of starting a cold `//...` build on a controller.
Bazel rules are the build authority. `make` and `pkg` on the development
system are C++ shims, not an independent Makefile or poudriere build path.
The complete mappings are in [make-pkg-shims.md](docs/make-pkg-shims.md).

The default `.bazelrc` suppresses workspace output symlinks. Find artifacts
with `bazel cquery --output=files LABEL` or `bazel info bazel-bin`.
See [building with Bazel](docs/build-with-bazel.md) for the sysroot, native
platforms and troubleshooting.

## Use the farm and caches

`farmd` executes jobs and `farmctl` submits and follows them. Start with
[the farm guide](docs/farm-usage.md) and
[service setup](system/farmd-cpp/README.md). A local daemon is a farm of one;
a larger fleet is opt-in. Keep endpoints, credentials and worker-specific
paths in untracked configuration derived from [fleet templates](fleet/README.md).

```sh
farmctl status
farmctl task list
farmctl build world --report ~/rel/base
farmctl build ports --report ~/rel/everything
farmctl build release --report ~/rel/release --detach
farmctl task attach ID
# After an interruption, reuse the same commit, logs and ledger:
farmctl build release --resume ~/rel/release --detach
```

The build driver selects a committed tree, not uncommitted working files.
It finds workers, distributes the required source shards, schedules
per-architecture dependencies, respects back-pressure and records failures.
Ctrl-C cancels a foreground job; detaching keeps a supervised job running.
See [release builds](docs/release-builds.md) for the exact flags, ledger,
resume rules and exit statuses, and [source shards](docs/source-shards.md)
for source distribution.

Bazel action caching and signed package distribution are separate concerns.
Use `--config=fleet --remote_cache=URL` for a configured development cache;
uploads are opt-in. [Shared build caches](docs/shared-build-cache.md) describes
cache identities and deployment. Never put signing keys in a checkout,
Bazel action, build cache or worker configuration committed to the repository.

## Add or change a package

The package home is `pkgs/<category>/<name>/`; see
[pkgs/README.md](pkgs/README.md) and the
[taxonomy](docs/roadmap/monorepo-taxonomy.md).
Keep pinned upstream inputs, patches and their recorded identities in
`SOURCE.json`. Use `upstream_build` or `daemonarchy_pkg` from
`build/rules/pkg.bzl`, with declared dependencies and staged paths under `/usr`.
Sources stay available for review and upstream contribution.

An `upstream_build` recipe runs in a private copy of its source inputs, under a
build path the compilers rewrite (`build/rules/isolate.sh`), and the staged tree
is cleaned of build paths afterwards (`normalise.sh`). A recipe that writes into
its sources (edits, touches, creates or removes a file there) fails the build:
build in a directory under `$TMPDIR`, and copy there whatever must be patched,
touched or built in place (`cp -RL pkgs/x/y/src "$W/src"`). A farm run fails if
Bazel skips a cache upload because an input changed. To check that a component
builds byte for byte the same twice, on a build worker:

```sh
scripts/repro-check.sh //pkgs/print/harfbuzz:harfbuzz
```

```sh
# Read/generate a FreeBSD port from an explicitly selected input tree.
bazel run //tools/portgen -- show audio/lame --ports /path/to/ports
bazel run //tools/portgen -- gen audio/lame --deps --ports /path/to/ports
# A generated package is a draft: review it and build it on the target worker.
bazel build --config=freebsd-amd64 //pkgs/audio/lame/...
```

The ports tree here is an input to the generator, not another authoritative
Daemonarchy development repository. See [portgen](tools/portgen/README.md)
for supported build systems, provenance and manual cases. For a source import,
use the C++ `//build/fetch:srcref` tool and its
[source provenance guide](docs/roadmap/monorepo-import-mechanics.md).

After changing package membership, update the generated catalogues and
manifests in the same change:

```sh
lua5.4 build/fetch/genindex.lua
lua5.4 build/gen_world_members.lua --check
lua5.4 build/closure/check_labels.lua
farmctl build everything-manifest --write
```

`pkgs/INDEX` is generated; do not edit it by hand. Run the world-member
generator from a shell: it calls `bazel query`. Its `--check` mode reports
mismatches; without that flag it rewrites the member list. The generated
`everything` manifest is described in [release builds](docs/release-builds.md).

## Packaging, source views and release gates

Bazel emits Nix packages and unsigned `DIST-001` sets from declared closures.
`dnix` and `daemonarchy-pkg` implement signed acquisition and system generations;
see [the package engine](docs/roadmap/dnix.md) and
[distribution format](docs/roadmap/distribution-format.md).
Optional `/usr/src` and `/usr/ports` are generated views of the checkout at
`/opt/daemonarchy`; they do not restore the old five-repository build.
The [source views guide](docs/install-sources.md) explains safe destinations
and the C++ `mkviews` tool.

The manifests in `profiles/` select distributions:

| Manifest | Release role |
| --- | --- |
| `base` | Blocking: base world, kernel, package/installer machinery and developer tools |
| `desktop` | Blocking: base plus the desktop |
| `everything` | Advisory: all buildable packages, including the blocking distributions |

```sh
# Native worker: build the partial sets defined by the current manifests.
bazel build --config=freebsd-amd64 \
  //build/nix/world:base_set //build/nix/world:desktop_set
# Configured farm: build and report all release manifests.
farmctl build release --report ~/rel/release --detach
```

A manifest build is not a release acceptance record. Missing roots,
unqualified boot/installer paths and failed native or hardware gates stay
explicit. The [release plan](docs/roadmap/release-1.7.0.md) owns completion;
the [BOOT-001 plan](docs/roadmap/boot-path-replacement.md) owns the replacement loader.
Signing and publication require their own exact-artifact evidence and
operator authorization. No development image is implied by this guide.

## Documentation and project authority

Run these portable checks for documentation changes:

```sh
python3 tests/docs-lifecycle.py -v
python3 tests/docs-release-sync.py -v
lua5.4 tests/version-sync.lua
```

Also verify local links and commands in changed root guides. Older procedures stay on their release branches;
[CHANGELOG.md](CHANGELOG.md) preserves released facts.
`release/current.json` owns published release identity, asset names, sizes
and digests. Update it only after verifying a publication; a documentation
rewrite does not change release artifacts or their identity. The development
version in `VERSION` and `literate.project.json` is separate: keep them in sync
with `lua5.4 scripts/version.lua check`; `lua5.4 scripts/version.lua set X.Y.Z`
updates both. A development version does not announce a publication.

[SKILL.md](SKILL.md), [PROJECT.md](PROJECT.md), the
[active queue](docs/roadmap/active-work.md) and
[architecture map](docs/architecture/design-traceability.md) describe authority
and acceptance. The selected controller runtime is published **Literate AI 1.6.0**
(`v1.6.0`, wheel SHA-256 `2de1caffc003773e303c4f1e21eb440ccf623344e74bb3dbe80a35a288284d5b`,
recorded in [literate-ai-1.6-upgrade.md](docs/roadmap/literate-ai-1.6-upgrade.md)).
Literate AI inspects this metadata:

```sh
litai project tracker inspect
litai project guidance --operation develop
litai project validate
litai lock --check
litai verify
```

These commands do not execute a native OS build. Report failed authority,
lock and receipt gates; never fabricate a passing receipt or self-attest
the human documentation-review marker.
