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

## From the rewrite of the guides (2026-12-31)

Found while restating the guides as the specification of 1.7; by reading sources, not by running anything. Each is specified in a guide and absent,
or different, in the tree.

| Area | Specified | Today |
|---|---|---|
| Wi-Fi | Enterprise 802.1X (PEAP, EAP-TLS) in the installer and desktop; `daemonarchy wifi enterprise` | Only the `wpa_supplicant` service; the installer interview has no Wi-Fi step |
| Installer | Pre-disk network checks; Wi-Fi settings carried to the installed system; failure summary and menu; remote debug from the menu; power-off after unattended success | Not in `daemonarchy-install`; the retention hook `daemonarchy-debug` calls is missing |
| Installer answers | `install_cuda` and `sound=` | `answers.cc` lists both as ignored |
| CUDA | Installer offer; `daemonarchy-linux-cuda`; `daemonarchy-cudalab --update/--status` | Only the `daemonarchy-cudalab` launcher |
| Login and install traces | Recorder off switch and installed service; summary and baseline tools | No rc.d service; the trace scripts are not in the tree |
| Extensions | Lua sandbox runner; extensions menu from welcome and progress; suspension behind another window | Not in `system/extensions` |
| Desktop | Shortcuts and menu items, network, sound and Bluetooth panels, hourly home snapshots, jails, virtual machines, tracing, Steam and Windows programs | Not checked against the 1.7 tree (carried from 1.6; no functional regression is required) |
| Windows programs | `daemonarchy-wine`, `daemonarchy-steam` | Not in the tree |
| Hardware | `daemonarchy-graphics` service, `usb-first.lua`, `virtio_gpu_drm_load`, Pi installer payload handling | Not found or not traced |
| Farm | Pool survives its home; `POST /v1/srcsync/gc`, `/v1/mesh/src`, `farmd_src_served_bytes_total` | Pool is lost with its home; endpoints and metric not found |
| Branding | `desktop` media carries the Daemonarchy layer | `profiles/desktop.manifest.json` lists it as `port:`; no Nix package was found for it |

Records left as written (they describe what happened): release notes, post-mortems, `docs/roadmap/`, `verification/`, `source-builds.md`,
`package-dag.md`, `native-package-plan.md`, `native-adoption-steps.md`, `release-input-graph.md`, `verified-artifact-cache.md`,
`signed-package-snapshot.md`, `remote-worker.md`, `native-qemu-worker.md`, `repair-efi-root.md`, `docs/tutorial/EVIDENCE.md`.
