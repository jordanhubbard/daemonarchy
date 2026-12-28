# Building with Bazel in the monorepo

In the unreleased 1.7 series the source is one monorepo, and `src` and `ports` are built natively with Bazel. There is no `poudriere` and no `pkg` build step; `make` and `pkg` are only shims. On an installed system the tree is at `/opt/daemonarchy` (see [installing the sources](install-sources.md)); a developer checkout can be anywhere. Each component lives at `pkgs/<category>/<name>` and is a Bazel package `//pkgs/<category>/<name>`.

## Prerequisites

- Bazel at the version in `.bazelversion` (9.3.3 at the time of writing). A Bazel launcher such as Bazelisk selects it for you.
- On FreeBSD: a JDK at `/usr/local/openjdk21` (set by `.bazelrc` through `--config=freebsd`), `bash` at `/usr/local/bin/bash`, and `python3`, `lua5.4` and `luac` reachable on the test `PATH` (the `.bazelrc` header describes a `~/bz/bin` directory of symlinks). See [the Nix FreeBSD trial](roadmap/nix-freebsd-trial-20261217.md).
- Disk: a world build is large. Put the output base on a big disk with `bazel --output_user_root=DIR ...` (a startup option, before the command).
- Optional: a shared cache, see [the shared build cache](shared-build-cache.md), or run on the farm, see [the farm guide](farm-usage.md).

## Commands

```sh
cd /opt/daemonarchy                      # or your checkout
bazel build --config=freebsd //pkgs/core/ls              # one component
bazel test  --config=freebsd //pkgs/archivers/gzip/...   # a component's tests
bazel build --config=freebsd-amd64 //:world             # the whole world staged for the host CPU
bazel query //pkgs/...                   # list targets
```

- `--config=freebsd` is needed on FreeBSD; `--config=freebsd-amd64` and `--config=freebsd-aarch64` also select the host platform so that cache results of the two CPUs stay apart. Without a `--config` the default is the Linux CI run.
- `//:world` is the staged `obj_stage` of every member listed in `build/world_members.bzl`. `lua5.4 build/gen_world_members.lua --check` fails when that list and the tree differ (a native program that is neither a member nor listed with a reason in `build/world_exclusions.txt`).
- `pkgs/INDEX` (generated, do not edit) lists every component as `category/name`, its label and origin.
- The repository's `.bazelrc` sets `--symlink_prefix=/`, so a build creates no `bazel-bin` symlinks in the checkout; find outputs with `bazel cquery --output=files LABEL` or `bazel info bazel-bin`. A developer who wants the shortcuts sets `--symlink_prefix=_build/` in `user.bazelrc`.
- Builds use a hermetic sysroot (`build/sysroot`); `--//build/sysroot:hermetic_link=false` links against the host instead.

## The `make` shim

If you prefer the old verbs, `make buildworld` runs `bazel build //:world`, and `make` or `make check` in a component directory runs `bazel build :all` or `bazel test :all` as a farmd job on this host; no Makefile is read. The mapping table is in [make-pkg-shims.md](make-pkg-shims.md). In the optional `/usr/src` and `/usr/ports` views, the shim Makefiles do the same (see [installing the sources](install-sources.md)).

## Troubleshooting

- **A glob matches nothing or a package is missing**: some imported packages carry patterns for source slices that arrive later; `.bazelrc` sets `--noincompatible_disallow_empty_glob` for that reason. Entries in `.bazelignore` are components not yet converted.
- **A test cannot find `python3` or `lua5.4`**: put them in the directory named in the `.bazelrc` header and pass `--test_env=PATH=DIR:...` after `--config=freebsd`.
- **Out of memory or swap on a small host**: use the farm, or `--jobs` and `--local_resources=memory=...`.
- **Stale Bazel server after an edit to the sysroot**: `bazel shutdown`.
- Manifest builds and their limits are in [release-builds.md](release-builds.md); [HACKING.md](../HACKING.md) and [the release plan](roadmap/release-1.7.0.md) separate builds from signing, publication and image acceptance.
