# build/

The Bazel machinery of the 1.7 monorepo: rules, toolchain, sysroot, platforms, the closure and distribution tooling.
Bazel is the only build system for src and ports; `make` and `pkg` on a 1.7 system are thin shims over it
([make-pkg-shims](../docs/make-pkg-shims.md)). Version pinned in `.bazelversion`; flags in `.bazelrc`.

| Directory / file | What it is |
|---|---|
| `rules/` | `upstream_build` and `daemonarchy_pkg` (`pkg.bzl`), KBI rules for kernel modules (`kbi.bzl`), `sbom.bzl`, shared build environment scripts (`dep_env.sh`); `upstream_build` compiles through `hermetic-cc` so a worker cannot leak its headers into a package (`docs/hermetic-builds.md`). How a `pkgs/<category>/<name>/BUILD.bazel` is written. |
| `ports/` | The transitional `port()` wrappers and their driver for ports not yet converted to native packages (`ports.bzl`, `driver/`), plus `ports.list`, `ports_index.json`. Being replaced by native packages (see `tools/portgen`). |
| `fetch/` | Source provenance and the records of the monorepo import: `srcref` (C++: `import`, the fetch stage of `source_ref.bzl`), `genindex.lua` (writes `pkgs/INDEX`), the taxonomy and path maps, `provenance/`, `slices/`, `source_ref`. The importer itself is retired (import finished; [python-removal](../docs/roadmap/python-removal.md)). |
| `toolchain/`, `sysroot/` | The C/C++ toolchain and the hermetic sysroot (headers and `libc` from this tree). |
| `platforms/` | One platform per CPU architecture, so caches keep amd64 and aarch64 apart ([README](platforms/README.md)). |
| `abi/` | The ABI fingerprint that partitions shared Bazel and Nix caches. |
| `nix/` | `nix_pkg` and `nix_system_index`: Bazel emits the Nix packages (rules and templates; the work is done by `tools/nixtool`). See `docs/roadmap/nix-installer.md` and the `bazel-nix-package` skill. |
| `dist/` | `dist_set`, the rule that packs a manifest's closure into a distribution set (the work is done by `tools/disttool`). The format: content-defined chunking, manifests, chunk store and peers ([distribution-format](../docs/roadmap/distribution-format.md)). |
| `tools/` | The build-time tools of the Nix and distribution rules, in C++ (Python is not a build-time requirement of `//:world`): `nixtool` (stage, index, port, port-index, abi, kbi, check, gen-components, apply-exports) and `disttool` (pack, stat, measure, mkindex, resolve, closure, set, apps, restricted, catalog, dist-set, serve, discover) plus `daemonarchy-peer-discover`. Rules take them as `executable = True, cfg = "exec"` attributes, so they are built for the machine that runs the build. Tests: `bazel test //build/tools:all`. They reuse the dnix library (`pkgs/sysutils/daemonarchy-pkg/dnix`) for hashes, JSON, canonical manifests, chunk sources and NAR restore. |
| `closure/` | The default-entry check for the `base` and `desktop` manifests (`profiles/`): `check_targets` (C++, a Bazel test: every default entry has a build target, no MTA, tcp_wrappers, Kerberos or Python in the default set) and `check_labels.lua` (every `//pkgs` label resolves). The set builder is `//build/tools:disttool` (its own manifest resolver). |
| `cutover/` | `retire-at-cutover.tsv` and `reviewed.tsv`: the record of the 1.6-only trees removed from `main` (#1131). The removal tool is retired. |
| `world.bzl`, `world_members.bzl`, `world_exclusions.txt`, `gen_world_members.lua` | The world as one target, `//:world`, laid out like `/usr/obj`. `gen_world_members.lua --check` fails when the member list and the tree differ; without `--check` it rewrites the list. |
| `config/`, `deps/`, `tests/` | Build configuration, dependency measurement, and tests of the build tooling (`bazel test //build/tests:all`). |

## Common commands

    bazel build //pkgs/archivers/lz4/...      # one package
    bazel build //:world                      # the whole world; on the farm, not on a laptop
    lua5.4 build/gen_world_members.lua --check   # world membership is current (run from a shell)
    lua5.4 build/fetch/genindex.lua --check      # pkgs/INDEX is current
    lua5.4 build/closure/check_labels.lua        # every //pkgs label resolves
    bazel run //build/closure:check_targets -- --tree .   # every default manifest entry has a target

Cold world builds belong on the farm ([farm-world-build](../docs/roadmap/farm-world-build-2026-12-23.md)).
