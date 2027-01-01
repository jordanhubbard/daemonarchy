# Building with Bazel in the monorepo

Release status: this is unreleased Daemonarchy 1.7; this document describes the finished system.

Daemonarchy 1.7 is one source tree. The `src` and `ports` components are built natively with Bazel, and Bazel emits the Nix packages that `dnix` distributes. Nothing in the build uses `poudriere` or a `pkg` build step; `make` and `pkg` are thin shims over the native commands (see [make and pkg shims](make-pkg-shims.md)). On an installed system the tree is at `/opt/daemonarchy` (see [installing the sources](install-sources.md)); a developer checkout can be anywhere. Each component lives at `pkgs/<category>/<name>` and is a Bazel package `//pkgs/<category>/<name>`. The handbook chapter [Building software, components and releases](handbook/building.md) is the reference for the build model.

## Prerequisites

- Bazel at the version in `.bazelversion`. A Bazel launcher such as Bazelisk selects it for you.
- For a native build (`--config=freebsd-amd64` or `--config=freebsd-aarch64`): a JDK at `/usr/local/openjdk21` (set by `.bazelrc` through `--config=freebsd`), `bash` at `/usr/local/bin/bash`, and `python3`, `lua5.4` and `luac` reachable on the test `PATH`. The header of `.bazelrc` describes the `~/bz/bin` directory of symlinks that provides them.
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

- `--config=freebsd` selects the native platform, and a native build needs it; `--config=freebsd-amd64` and `--config=freebsd-aarch64` also select the host platform so that cache results of the two CPUs stay apart. Without a `--config` the default is the Linux CI run.
- `//:world` is the staged `obj_stage` of every member listed in `build/world_members.bzl`. `lua5.4 build/gen_world_members.lua --check` fails when that list and the tree differ (a native program that is neither a member nor listed with a reason in `build/world_exclusions.txt`).
- `pkgs/INDEX` (generated, do not edit) lists every component as `category/name`, its label and origin.
- The repository's `.bazelrc` sets `--symlink_prefix=/`, so a build creates no `bazel-bin` symlinks in the checkout; find outputs with `bazel cquery --output=files LABEL` or `bazel info bazel-bin`. A developer who wants the shortcuts sets `--symlink_prefix=_build/` in `user.bazelrc`.
- Builds use a hermetic sysroot (`build/sysroot`); `--//build/sysroot:hermetic_link=false` links against the host instead.

## The `make` shim

`make buildworld` runs `bazel build //:world`, and `make` or `make check` in a component directory runs `bazel build :all` or `bazel test :all` as a farmd job on this host; no Makefile is read. The mapping table is in [make-pkg-shims.md](make-pkg-shims.md). In the `/usr/src` and `/usr/ports` views, the shim Makefiles do the same (see [installing the sources](install-sources.md)).

## Troubleshooting

- **A glob matches nothing**: some imported packages carry patterns for source slices that are not in the tree, so `.bazelrc` sets `--noincompatible_disallow_empty_glob` and an empty glob is not an error. Entries in `.bazelignore` are pruned from the build; their packages are not part of the build.
- **A test cannot find `python3` or `lua5.4`**: put them in the directory named in the `.bazelrc` header and pass `--test_env=PATH=DIR:...` after `--config=freebsd`.
- **Out of memory or swap on a small host**: use the farm, or `--jobs` and `--local_resources=memory=...`.
- **Stale Bazel server after an edit to the sysroot**: `bazel shutdown`.
- Manifest builds and their limits are in [release builds](release-builds.md). The handbook chapter [Building software, components and releases](handbook/building.md) describes the build model, and [Managing the build farm](handbook/farm.md) describes the farm.
