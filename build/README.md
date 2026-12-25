# build/

The Bazel machinery of the 1.7 monorepo: rules, toolchain, sysroot, platforms, the closure and distribution tooling.
Bazel is the only build system for src and ports; `make` and `pkg` on a 1.7 system are thin shims over it
([make-pkg-shims](../docs/make-pkg-shims.md)). Version pinned in `.bazelversion`; flags in `.bazelrc`.

| Directory / file | What it is |
|---|---|
| `rules/` | `upstream_build` and `daemonarchy_pkg` (`pkg.bzl`), KBI rules for kernel modules (`kbi.bzl`), `sbom.bzl`, shared build environment scripts (`dep_env.sh`). How a `pkgs/<category>/<name>/BUILD.bazel` is written. |
| `ports/` | The transitional `port()` wrappers and their driver for ports not yet converted to native packages (`ports.bzl`, `driver/`), plus `ports.list`, `ports_index.json`. Being replaced by native packages (see `tools/portgen`). |
| `fetch/` | Source provenance and import tooling: `srcref` (C++: `import`, the fetch stage of `source_ref.bzl`), `genindex.py` (writes `pkgs/INDEX`), taxonomy and path maps, `source_ref`. |
| `toolchain/`, `sysroot/` | The C/C++ toolchain and the hermetic sysroot (headers and `libc` from this tree). |
| `platforms/` | One platform per CPU architecture, so caches keep amd64 and aarch64 apart ([README](platforms/README.md)). |
| `abi/` | The ABI fingerprint that partitions shared Bazel and Nix caches. |
| `nix/` | `nix_pkg` and `nix_system_index`: Bazel emits the Nix packages. See `docs/roadmap/nix-installer.md` and the `bazel-nix-package` skill. |
| `dist/` | The distribution format: content-defined chunking, manifests, chunk store and peers ([distribution-format](../docs/roadmap/distribution-format.md)). |
| `closure/` | Required-closure status for the `base` and `desktop` manifests (`profiles/`). |
| `cutover/` | `retire_cutover.py`: removal of 1.6-only trees (`retire-at-cutover.tsv`) in the change that goes to `release/1.7.x`. |
| `world.bzl`, `world_members.bzl`, `world_exclusions.txt`, `gen_world_members.py`, `check-world.sh` | The world as one target, `//:world`, laid out like `/usr/obj`. `check-world.sh` fails when the member list and the tree differ; `gen_world_members.py` rewrites the list. |
| `config/`, `deps/`, `tests/` | Build configuration, dependency measurement, and tests of the build tooling (`bazel test //build/tests:all`). |

## Common commands

    bazel build //pkgs/archivers/lz4/...      # one package
    bazel build //:world                      # the whole world; on the farm, not on a laptop
    sh build/check-world.sh                   # world membership is current
    python3 build/fetch/genindex.py --check   # pkgs/INDEX is current

Cold world builds belong on the farm ([farm-world-build](../docs/roadmap/farm-world-build-2026-12-23.md)).
