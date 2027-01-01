# system/

Native C and C++ programs that ship in the 1.7 system image (no Python ships), each with its own Bazel tests. Build any of
them with `bazel build //system/<dir>/...` and test with `bazel test //system/<dir>/...`.

| Directory | What it is |
|---|---|
| `common/` | Shared zero-dependency C++17 POSIX helpers (`write_file_atomic`, `run_process`, `shell_quote`). |
| [`farmd-cpp/`](farmd-cpp/README.md) | `farmd`, the farm service; `farmctl`, its client; the `make` shim. |
| `extensions/` | `daemonarchy-extensions` (bundles and installs extension packages), `daemonarchy-extension-verify`, and `install-views` (the tmux panes shown during installation: log, diagnostics, remote debug, shell). See [installer-extensions](../docs/installer-extensions.md). |
| `installer-ui/` | The installer's terminal UI: progress model, dashboard, activity, sound, `charm`, full screen view. |
| `visual/` | The terminal visual SDK (`davisual`), the plugin runtime and child, `daemonarchy-window-view`. |
| `platform-boot/` | `platform-boot`: stages and installs the Raspberry Pi UEFI first-stage firmware payload. |
| `gpu-report/` | `daemonarchy-gpu-report`: which GPU the desktop renders on and whether it is accelerated ([gpu-report](../docs/gpu-report.md)). |

Related: the freestanding boot-entry and EFI-loader pieces are in [`boot/`](../boot/README.md).
