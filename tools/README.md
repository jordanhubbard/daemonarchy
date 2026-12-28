# tools/

Developer and operator tools; none of them is part of the shipped system image.

| Directory | Purpose | Read |
|---|---|---|
| `portgen/` | Convert a FreeBSD port into a native `pkgs/<category>/<name>` package. | [README](portgen/README.md) |
| `mkviews/` | Build the optional `/usr/src` and `/usr/ports` views of the monorepo. | [README](mkviews/README.md) |
| `linuxabi/` | Audit the Linux ABI surface against `pkgs/kernel/linuxabi` and run a Docker smoke test (`bazel test //tools/linuxabi:audit_test`). | [linux-abi-spec](../docs/roadmap/linux-abi-spec.md) |
| `codegraph/` | `setup.sh` builds or syncs this host's CodeGraph index (`--install`, `--status`); a developer tool, not imported into the monorepo. | `setup.sh` header; AGENTS.md |
| `boottrace/`, `hwtrace/`, `windows/` | Hardware bring-up: stick-based boot-trace experiments, the hwtrace image's rc and hold scripts, and a Windows reader. | [boottrace](../docs/boottrace.md), [HACKING.md](https://github.com/jordanhubbard/daemonarchy/blob/release/1.6.2/HACKING.md#hardware-bring-up-trace-image) |
| `worker/` | Legacy remote worker, superseded by farmd on 1.7. | [README](worker/README.md) |

The farm and fleet tooling is in [scripts/fleet](../scripts/fleet/README.md), not here.
