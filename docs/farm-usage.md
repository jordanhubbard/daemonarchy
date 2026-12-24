# Using the build farm (farmd, farmctl, fanout.py)

The farm runs builds and other jobs on a set of worker hosts instead of on your own machine. Every host runs `farmd`, a small job service; `farmctl` is its client. In the unreleased 1.7 series every host is a farm of one, and a host joins a larger farm only when its operator opts in. `make` and `pkg` on such a host are thin shims that submit farmd jobs (see [`make` and `pkg` shims](make-pkg-shims.md)).

This guide is for someone who wants to submit a build or a test run. The design is in [farm-service](roadmap/farm-service.md), [farm-submission-collection](roadmap/farm-submission-collection.md) and [farm-mesh](roadmap/farm-mesh.md).

## Prerequisites

- `farmctl` on your PATH (built from `system/farmd-cpp`; packaged as `//pkgs/core/farmd:farmd_nix`).
- A reachable `farmd`. On a host set up with `system/farmd-cpp/etc/farmd-local-setup.sh` it listens only on the unix socket `/var/run/farmd/farmd.sock` (group `wheel`), and `farmctl` uses that socket by default. For a remote worker, open an ssh tunnel to its `127.0.0.1:7391` and set `FARMD_ENDPOINT=http://127.0.0.1:LOCALPORT` (or pass `--endpoint`).
- For several workers: a registry or farm config listing them. Use your own untracked copy of `fleet/farm.example.json` (for `farm.py` and `fanout.py`) and `fleet/farmd-fleet.example.lua` (for `farmctl fleet`). Host names, jump hosts and key paths never belong in the repository.
- Python 3 on the controller for `scripts/fleet/farm.py` and `scripts/fleet/fanout.py` (fleet tooling only; standard library).

## Submit and watch one job

```sh
farmctl status                                   # utilization, running/max, backlog, accepting or draining
farmctl task run bazel /path/to/tree --output_user_root=/path/out test //pkgs/archivers/gzip/...   # streams the output like a local command
farmctl task submit --label owner=me bazel /path/to/tree --output_user_root=/path/out build //:world   # prints a task id
farmctl task logs ID -f                          # follow the log
farmctl task get ID
farmctl task list --state running
farmctl task cancel ID
```

Notes from `farmctl --help`:

- `task run` and `task attach ID` replay and follow the log. Ctrl-C cancels the job and waits for farmd to settle it (exit 130); the detach key (default Ctrl-]) leaves it running (exit 7), and `task attach ID` reconnects later, even from another terminal.
- Give your own `--output_user_root` so you do not share a Bazel server with another user.
- Use `--json` in scripts.
- Exit codes: 0 ok, 1 error, 2 usage, 3 back-pressure, 4 unreachable, 5 not found, 6 task did not succeed, 7 detached, 130 cancelled.

## Let the farm choose the worker

```sh
farmctl --registry ~/.config/farmctl/fleet.json fleet submit --arch amd64 bazel /path/to/tree --output_user_root=/path/out build //pkgs/core/ls
farmctl fleet status --registry FILE             # one line per worker; exit 4 if any is unreachable
farmctl fleet discover                           # nodes announcing themselves over mDNS
farmctl fleet join NAME ENDPOINT --registry FILE # add a node; `fleet leave NAME` removes it
```

`fleet submit` ranks eligible workers by free slots, then CPU, then memory, skips draining, full, wrong-architecture or low-disk workers (default under 20 GiB free; `--min-disk-gib`), and prints the worker and the task id. `--worker NAME` overrides, `--exclude WORKER` skips one. With `--retries N` it supervises the job and submits it again elsewhere if its worker is lost; `farmctl fleet job JOB` shows the attempts. The job's workspace must exist on the chosen worker, so sync the tree first (see [source shards](source-shards.md)) or exclude workers that lack it.

## Build many targets in parallel: fanout.py

`scripts/fleet/fanout.py` is the 1:n submit-and-collect driver that `make buildworld` and "build all ports" map onto:

```sh
python3 scripts/fleet/fanout.py --config fleet/farm.local.json --commit REF --targets targets.txt \
    --abis amd64,aarch64 --chunk 100 --retries 2 --report report.json
```

- `targets.txt` holds one Bazel label per line. `scripts/fleet/farm.py CONFIG targets COMMIT` prints the sorted target list per ABI; whether its output can be fed to `--targets` unchanged is not verified here.
- The commit's tree is put on every reachable worker first (as shards, see [source shards](source-shards.md)); a worker that cannot get it is not used.
- Each chunk is placed on the worker with the most room. A worker that answers "reject" (its own CPU, memory, disk I/O or queue pressure) is not asked again until it has room. A worker that stops answering is treated as away and its chunks are queued for the others. Infrastructure failures are retried elsewhere up to `--retries`; a real build error is reported as failed and not retried.
- The exit status is 0 only if every chunk built on every ABI. `--report FILE` writes the JSON summary (workers used and excluded, per-ABI counts). `--no-sync` skips the tree distribution.

The older static partitioner is `scripts/fleet/farm.py CONFIG sync|targets|plan|run|stop COMMIT` (`run --mode fill|topup|proof`); see its header for the modes.

## Troubleshooting

- **Exit 3**: the worker refused on purpose (429 queue full, 503 overloaded or draining). Nothing was queued. Submit to another worker or wait the `Retry-After` seconds; do not loop on the same worker.
- **Exit 4 / "unreachable"**: farmd is not running, the tunnel is down, or (for the unix socket) your user is not in the socket's group (`wheel`).
- **`422 exceeds_capacity`**: the job asked for more memory or time than the worker allows. Lower the request; the maximum is 4 GiB and 8 hours, defaults 1 GiB (shipped host configs) and 4 hours, per [farm-service](roadmap/farm-service.md) (limits may differ per kind and per worker config).
- **A chunk fails with "Disc quota exceeded" or a missing tree**: a worker's disk is full. `srcsync.py gc` keeps the two newest trees; remove old trees under the worker's `~/bz/farm`.
- **Do not put secrets in task arguments**: they appear in the job list (the web page redacts by heuristic only).
- See also [the fleet web page and metrics](fleet-ui-and-metrics.md).
