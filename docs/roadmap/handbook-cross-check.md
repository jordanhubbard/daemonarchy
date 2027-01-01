# Handbook cross-check: where the system does not yet match its specification

The [handbook](../handbook/README.md) specifies the finished 1.7 system. This lists what the first four chapters describe that the code does not do.
Found by reading the sources on 2026-12-31; nothing here was established by running the commands. Close an item by making the code match, or by
deciding the chapter is wrong and changing it.

## Farm

| Specified | Today |
|---|---|
| A worker detects its own stuck tasks and retries or cancels them by failure mode | Wall, CPU, memory, disk, log and lease limits only; the farm driver reports silence after `stall_after`; nothing on the worker acts on it |
| The shared task pool survives losing the node that hosts it | Not implemented (`docs/farm-pool.md`) |
| Mesh: per-node peer identity, the Azure sink, re-reading the store after a late start | Not done (`docs/roadmap/farm-mesh.md`) |
| Cloud workers reach the shared cache over Tailscale | Works when a worker's `cache_url` is set to the cache host's Tailscale address; not automatic, and one trial only |

## Packages

| Specified | Today |
|---|---|
| `https://` package sources are verified on every platform | The Linux development build refuses them (`docs/roadmap/dnix.md`) |
| `discover` finds peer caches | Accepted and not read (`dnix/repo.cc`) |
| One command upgrades the system | No such verb; a new system generation comes through the installer path |
| Kernel generations have a size and garbage-collection policy | Open (BOOT-001) |

**To decide:** `docs/make-pkg-shims.md` says the shims are resilient without `farmd`; `pkg` mutations have no fallback and need it running. The
packages chapter follows the code.

## Components and manifests

| Specified | Today |
|---|---|
| Manifest roots are the `_nix` wrappers of packages | 633 of 775 `bazel://` roots in `everything.manifest.json` have no `_nix` suffix; `pkgs/archivers/lz4` has no `nix_pkg` |
| `base` is all Nix packages | `base.manifest.json` still has `port:` references and entries noted as not yet packaged |
| `SOURCE.json` kinds agree between checker and fetch rule | `srcref check` accepts `command`; `source_ref.bzl` rejects it |

## Not verified

The `make` shim's behaviour, the release report's per-manifest keys, the `farmctl fleet runner` cloud flows on real hosts, and the test label in the
native-component example were taken from documents or inferred, not run.
