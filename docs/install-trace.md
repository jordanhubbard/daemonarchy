# Installer trace

Every installation writes a microsecond-resolution trace of its timed events, so the install can be performance-tuned
and read by a person or an LLM. It records **what happened and how long it took**: phases, storage and filesystem
operations, base-system extraction, package downloads and unpacks, device events, and network, disk and CPU activity.
It never records answers, credentials, network names, addresses, paths or command lines.

- **Where:** `/tmp/daemonarchy-install-trace.jsonl` while the installer runs (the file named by
  `DAEMONARCHY_TRACE_FILE`; without it nothing is written). The installed system keeps the installation's record under
  `/var/db/daemonarchy/install` (mode 0600), written before the pool is exported, including after a failure.
- **Format:** one JSON object per line, schema `daemonarchy/install-trace@1`.
- **Who writes it:** the installer, through the `daemonarchy-trace` library (`pkgs/sysutils/daemonarchy-trace`), and the
  `install-trace-sampler` process (`pkgs/sysutils/install-trace-sampler`), which runs from the start of the installer
  until it exits and samples once a second (`DAEMONARCHY_TRACE_INTERVAL` changes the interval).
- **Reading it:** the trace is JSON lines, so any JSON tool reads it (`jq`, for example). `daemonarchy-debug bundle`
  includes it in the bundle for a failed installation. A summary tool that reports phases, the slowest operations,
  downloads, unpack timings and per-phase totals is `scripts/install-trace-summary.py TRACE [--json]`.

## Common fields

| Field | Meaning |
| --- | --- |
| `t_us` | Microseconds since the Unix epoch (wall clock). Sort by this. |
| `since_start_us` | Microseconds since the installer started. |
| `event` | The event kind, below. |
| `phase` | The installer phase when the line was written: `disk`, `partition`, `base`, `loader`, `config`, `fetch`, `packages`, `install`, `user`, `verify` or `finish`. Lines from helper processes omit it; place them by `t_us`. |

## Events

| Event | Written by | Fields |
| --- | --- | --- |
| `trace_start` | installer | `schema`, `kernel`, `arch` |
| `phase_begin`, `phase_end` | installer | `name`; `phase_end` adds `dur_us` |
| `step` | installer | `name`, a stage marker inside a phase |
| `op_begin`, `op_end` | installer | `op`, a fixed label such as `zpool_create`, `zfs_datasets`, `extract_base`, `newfs_efi`, `pkg_fetch_all`, `pkg_install_all`; `op_end` adds `status` and `dur_us` |
| `install_plan` | parallel fetch | the resolved transaction, once, before the download: `packages`, `archives`, `download_bytes` and `installed_bytes` |
| `fetch_pool_begin`, `fetch_pool_end` | parallel fetch | `workers`, `packages`, `pending`; the end adds `complete`, `missing`, `bytes`, `dur_us` and `mean_concurrency` (how many connections were really busy) |
| `fetch_batch` | parallel fetch | one `pkg fetch` process: `worker`, `packages`, `status`, `dur_us`, and for a failure `error` (`http`, `timeout`, `checksum`, `connection` or `other`) |
| `fetch_retry` | parallel fetch | an archive queued again: `name`, `attempt`, `delay_ms` (exponential backoff) |
| `download` | pkg events or parallel fetch | `name` (archive), `bytes`, `dur_us`: one per finished package archive |
| `pkg_event` | pkg events | `type` (pkg's event name), `name` (package): install and unpack begin and finish events |
| `net_probe` | sampler | `host`, `dns_us`, `connect_us`, `tls_us`, `first_byte_us`, `status` (or `error`): run once before the package fetch against the package hosts |
| `net_sample` | sampler | `name` (interface), cumulative counters (`ibytes`, `obytes`, `ipkts`, `opkts`, `ierrs`, `oerrs`), per-interval `d_*`, `interval_us`; only interfaces that moved |
| `disk_sample` | sampler | `name` (device), `reads`, `writes`, `read_kib`, `write_kib`, `qlen`, `svc_s`, `busy_s`, per-interval `d_*`; only devices that moved |
| `cpu_sample` | sampler | `user`, `nice`, `system`, `interrupt`, `idle` (percent over the interval), `free_mib`, `load1` |
| `device_event` | sampler | `kind` (`attach`, `detach` or `notify`), `device`, or `system`/`subsystem`/`type` for a notification such as link up or down |
| `ext_fetch` | extensions | `name` (the downloaded extension file), compressed `bytes`, `dur_us`, `status` (`ok`, `refused` or an error name); see [extension-feed.md](extension-feed.md) |
| `ext_verify` | extensions | `name` (the index or bundle checked), `dur_us` |
| `exit` | installer | `status`, `dur_us` (the whole installation) |

The sampler's counters are cumulative since boot, as the kernel reports them: use the `d_*` fields for rates.

## Log lines for the progress screen

The installer log, not the trace, carries the `@@plan` line that the progress screen reads to show "X of Y packages, A of
B bytes, ETA". It is printed once, right after the package plan resolves, and its figures are the same as the trace's
`install_plan` event. The `@@fetch` lines carry the bytes fetched so far against that total. See
[the progress page](installer-progress.md).

## What the trace answers

- Where the time goes by phase, and which single operation dominates a phase.
- Download time per archive, aggregate throughput and mean concurrency, so the effect of parallel fetch is measured
  against the same trace.
- Whether the link, the disk or the CPU was the bottleneck in each phase: compare the `net_sample`, `disk_sample` and
  `cpu_sample` totals with the phase duration.
- DNS, connect, TLS and first-byte delay to each package host before the transfer starts.
- When devices attached or detached, and when the link changed state.

## Baselines and comparing runs

`scripts/install-trace-baseline.py build TRACE --context kind=... machine=...` turns a trace into a baseline record
(a digest of the trace, the plain-text context, how far the run got, and the summary). `compare` reports per-phase and
per-operation deltas, throughput and concurrency between two records or raw traces, and warns when the contexts are not
equivalent or a run did not complete. `--fail-on-regression` gates on a slowdown. Curated records live in
`verification/install-baselines/`; they grant no acceptance.

## Rules for adding events

Record a fixed label, a count, a size or a time. Never a command line, a path, an answer, an address or a name the user
chose. Events are written through the `daemonarchy-trace` library, which quotes and bounds string values, but the rule is
the safeguard.
