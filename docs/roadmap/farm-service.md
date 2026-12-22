# Farm service (farmd)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals CACHE-001 and BUILD-002
- **Completion / archival evidence:** pending. The design and a first implementation are in `system/farmd/`; test counts are recorded in the pull request that introduced it. Nothing is deployed on the build workers.
- **Method:** reading of `scripts/fleet/farm.py`, [the build farm page](build-farm.md) and `tests/farm.py`; Python standard library only; developed and tested on Linux and on FreeBSD amd64.
- **Code:** `system/farmd/` (library `farmd`, service `farmd`, client `farmc`), service files in `system/farmd/etc/`

`farmd` is a small service that runs on any Daemonarchy node and does work for requesting agents and services. It
generalizes the static driver in [the build farm page](build-farm.md): `farm.py` pushes a fixed partition of Bazel targets
to workers over ssh; `farmd` lets each worker decide for itself whether it can take a task, tells the requester plainly
when it cannot, and lets the requester move on to another worker. It is remote code execution infrastructure and is
designed as such: every endpoint except a health probe needs authentication, tasks run from an allowlist, and an update is
installed only after a signature or pinned digest check.

## Using the farm (agent quick start)

Every worker runs `farmd` on `127.0.0.1:7391`, in open mode: **no token is needed** (no token file is configured, so
every caller is admin; the ssh login that reaches the tunnel is the access control, and tokens exist only on a farm whose
operator turns on `enforce_auth`). Reach it from your controller through an ssh tunnel that you keep open. The worker
list, jump hosts and key paths live in your untracked `fleet/farm.local.json` (template: `fleet/farm.example.json`) and
your untracked `fleet/farmd-fleet.local.lua` (template: `fleet/farmd-fleet.example.lua`, seven workers as placeholders),
never in the repository:

    ssh -N -L 17391:127.0.0.1:7391 WORKER-SSH-ARGS &        # one tunnel per worker, any free local port
    export FARMD_ENDPOINT=http://127.0.0.1:17391             # or pass --endpoint to every farmctl call

Put your sources on the worker (the same `git archive ... | ssh ... tar -x` that `scripts/fleet/farm.py sync` does), then
submit a Bazel job. The `bazel` kind takes the workspace directory first and Bazel's own arguments after it; give your
own `--output_user_root` so you never share a Bazel server with another agent:

    farmctl task submit --label owner=me bazel /home/USER/bz/mytree \
        --output_user_root=/home/USER/bz/mytree-out test --config=freebsd //pkgs/archivers/gzip/...
    # prints the task id; add --wait to block until it ends (exit 0 succeeded, 6 failed or cancelled)

    farmctl task get ID            # state, exit code, resource usage
    farmctl task logs ID -f        # the build log, following until the task ends
    farmctl task list --state running
    farmctl task cancel ID         # queued or running; kills only that task's own process group
    farmctl status                 # utilization, running/max, backlog length/max, accepting or DRAINING

To see the whole farm, list your workers in the fleet registry (JSON or Lua, no secrets) and run
`farmctl fleet status --registry FILE` (one line per worker, exit 4 if any is unreachable) or
`farmctl fleet serve --registry FILE --listen 127.0.0.1:8099` and open <http://127.0.0.1:8099/>: per worker CPU, memory
and disk bars, running jobs against the limit, backlog length, back-pressure state, and every running or queued job,
refreshing every few seconds. It is read-only; `--controls` adds drain and cancel buttons. Each farmd also serves its
own page at `http://127.0.0.1:LOCALPORT/ui` (add `?controls=1` for cancel buttons).

The one-command version for all workers: `scripts/fleet/farmd-monitor.sh` reads your untracked `fleet/farm.local.json` (the
file `farm.py` uses), opens an ssh tunnel to every worker's farmd (jump hosts and the key path go to ssh as configured and are
never read or printed), serves the fleet page on <http://127.0.0.1:8099/> and prints the URL. A worker whose tunnel does not
come up is skipped with a warning; Ctrl-C stops only the tunnels and the server it started. It is `farmctl fleet monitor
--farm-config FILE`; a worker's optional `"farmd"` endpoint in that file picks the local tunnel port.

Always use `--json` in scripts. Exit codes of `farmctl`: 0 ok, 1 error, 2 usage, **3 back-pressure**, 4 unreachable,
5 not found, 6 task did not succeed.

**Exit 3 means the worker said no, on purpose.** It answered 429 (its backlog is full) or 503 (it is overloaded or
draining) with `Retry-After` and its utilization. Nothing was queued and nothing was lost. Do not retry in a loop on the
same worker: submit to another worker, or wait the `Retry-After` seconds. Exit 4 means the worker is unreachable
(tunnel down or farmd stopped); treat it like exit 3 and move on. Queued tasks run strictly in the order accepted within a
priority, so a task is never starved by one submitted later. `scripts/fleet/farm.py` does all of this for its runs: a
worker with a `farmd` endpoint in the config gets its run through farmd, and on exit 3 or 4 it falls back to the old
ssh path.

A kind can carry its own `limits` and `default_limits` (same keys as the node-wide ones) that replace the node maximum for
that kind only; `system/farmd-cpp/etc/kind.nix-build.example.json` shows a `nix-build` kind with 12 GiB of memory. That kind
is off unless an operator merges it into a worker's config, restricts its arguments to a file or `-A attr`, and is
root-equivalent because it runs `sudo -n nix-build`; it suits a private LAN with one administrator and farmd bound to
loopback behind ssh, and nothing else.

Tasks have default limits of four hours wall time and 2 GiB of memory (at most eight hours and 4 GiB); a task that
exceeds its limit is killed and marked failed with the reason in `error`. Task directories under the worker's
`~/farmd/state/tasks/` are garbage collected after three days; farmd deletes only directories it created. Deploying or
refreshing a worker is `scripts/fleet/farmd-deploy.sh NODE MAXRUN BINDIR -- SSH-COMMAND...`.

## Requirements as built

| # | Requirement | Where |
|---|---|---|
| 1 | Runs on any node, works remotely | stdlib Python 3.9+; HTTP/JSON over TCP (TLS optional, mutual TLS supported) or a unix socket |
| 2 | Task create, read/list/status, update, delete/cancel, logs, artifacts | [API](#api) |
| 3 | Disk allocation per task, GC, CPU and memory tracking and limits | [Resources](#resource-accounting-and-limits) |
| 4 | Back-pressure with a bounded backlog; explicit rejection | [Scheduler](#scheduler-and-back-pressure) |
| 5 | Backlog first as load drains, FIFO within priority | same |
| 6 | Cancel queued and running tasks (own process group only) | [State machine](#task-state-machine) |
| 7 | Capability discovery | [Capabilities](#capability-schema) |
| 8 | Verified, atomic, rollback-able, off-by-default auto-update | [Update protocol](#update-protocol) |

## Transport: why HTTP/JSON on the standard library

Options weighed: ssh-per-call (what `farm.py` does: no state, no queue, every call pays a login and needs a shell
account); gRPC or a message queue (not in a stock node, needs packages the product build must not require); a custom
framing. The simplest robust choice is HTTP/1.1 with JSON bodies using `http.server` and `ssl` from the standard library:
`python3` is on every node, `curl` can drive it for debugging, and status codes carry the back-pressure signal (429, 503
and `Retry-After`) that agents already understand. The server is threaded; load is tens of requests a second, not
thousands. Two listeners are supported, both optional and at least one required:

- `listen`: `HOST:PORT` over TCP. Default `127.0.0.1:7391`. A non-loopback address requires TLS; the service refuses to
  start with a plaintext non-loopback listener unless `allow_plaintext_nonloopback` is set, which is meant for a trusted
  overlay such as a WireGuard interface and is named so that it is noticed in review.
- `unix_socket`: a path, mode 0600. Tokens are still required; the socket is a convenience for local agents.

TLS: `tls.cert` and `tls.key` give server authentication. If `tls.client_ca` is set, clients must present a certificate
signed by that CA (mutual TLS) in addition to the bearer token.

## Threat model

Assets: the node (anything a task can do runs on it), the task inputs and results, the update channel.

| Threat | Control |
|---|---|
| Unauthenticated caller runs code | every endpoint except `GET /v1/health` requires `Authorization: Bearer TOKEN`; 401 gives no detail |
| Token theft from disk | tokens are 256 random bits, shown once by `farmd token create`, stored only as SHA-256 in a file that must be mode 0600 and owned by the service user (the service refuses a looser file); the client reads its token from a 0600 file or the environment, never argv |
| Token sniffing | non-loopback needs TLS; mutual TLS is available; tokens never appear in logs, API responses or task environments |
| One client reads or kills another's tasks | tasks record their owning client; non-admin tokens see and change only their own |
| Arbitrary command execution | tasks name a `kind` from a config allowlist; a kind fixes the executable and constrains arguments (count, regular expression). No shell unless the operator sets `allow_shell`. Which kinds each token may use is also configurable |
| Privilege | if started as root the service drops each task to `run_as` (a dedicated unprivileged user) and refuses to run tasks as root unless `allow_root_tasks` is set |
| Environment leakage | tasks get a fixed minimal environment (`PATH`, `HOME`=work dir, `TMPDIR`, `LANG`, `FARMD_*`) plus the kind's explicit `env` entries; nothing is inherited, and the client cannot add variables |
| Resource exhaustion | thresholds and backlog bound, per-task wall/CPU/memory/disk/log limits, request body cap, GC |
| Path traversal | task ids are generated and validated; artifact and input names are validated and never follow symlinks; GC deletes only directories it created |
| Killing the wrong process | cancel signals only the process group farmd created for that task (`start_new_session`), identified by the pid it recorded, and only while the task is `running` in this farmd's memory |
| Malicious update | verified before install ([Update protocol](#update-protocol)); off unless verification material is configured; no signing key is ever on a node or builder |
| Brute force | tokens are not guessable (256 bits); each failure is counted and logged without the secret |

Out of scope and stated plainly: a task is not a sandbox. It runs as the unprivileged user with rlimits and a scrubbed
environment, not in a jail; do not allow a kind whose arguments let a caller reach other users' data. A hostile kernel
exploit in a task is not defended against. The shared build cache on the LAN (see [the build farm page](build-farm.md)) is
unauthenticated and dev-only; farmd does not copy that posture and must not be used to carry secrets through it.

## API

Version 1, prefix `/v1`, JSON bodies, UTF-8. Errors are `{"error": CODE, "message": TEXT, ...}`.

| Method and path | Auth | Purpose |
|---|---|---|
| `GET /v1/health` | none | `{"status":"ok","farmd_version","api_version"}` and nothing else |
| `GET /v1/capabilities` | token | see [Capabilities](#capability-schema) |
| `GET /v1/status` | token | utilization, counts, `accepting` (`run`, `backlog` or `reject`), thresholds |
| `POST /v1/tasks` | submit | create; 201 with the task, or a rejection |
| `GET /v1/tasks` | read | list; filters `state`, `label=K:V`, `limit` |
| `GET /v1/tasks/ID` | read | one task, with measured usage |
| `PATCH /v1/tasks/ID` | submit | change `priority`, `labels`, and while queued `resources` |
| `POST /v1/tasks/ID/cancel` | submit | cancel a queued or running task |
| `DELETE /v1/tasks/ID` | submit | remove a finished task and its files; 409 while active |
| `GET /v1/tasks/ID/logs` | read | combined stdout and stderr; `offset`, `limit` give ranges, `X-Farmd-Log-Size` header |
| `GET /v1/tasks/ID/artifacts` | read | list of result files and sizes |
| `GET /v1/tasks/ID/artifacts/PATH` | read | download one file |
| `GET /v1/update` | admin | update state |
| `POST /v1/update/check` | admin | check, verify and (if idle) install now |

Scopes on a token: `read`, `submit`, `admin` (admin implies the rest and sees all clients' tasks). Submission body:

    {"kind": "bazel-test", "args": ["//tests:all"], "priority": 0,
     "labels": {"commit": "abc123"},
     "resources": {"cpus": 4, "mem_bytes": 4294967296, "disk_bytes": 2147483648, "wall_seconds": 3600},
     "inputs": {"manifest.json": "BASE64"}, "request_id": "optional idempotency key"}

`request_id` makes a retried submission return the existing task instead of creating a second one. Inputs are small files
(bounded by `limits.max_inputs_bytes`) written under the task's `in/` directory (`FARMD_IN`; keys are names relative to it); a task writes results under the `out/`
directory named by `FARMD_OUT`. A rejected submission is never silent:

    HTTP/1.1 503 Service Unavailable
    Retry-After: 30
    {"error": "overloaded", "state": "rejected", "retry_after": 30, "reason": "utilization >= reject threshold",
     "utilization": {"cpu": 0.97, "mem": 0.41, "disk": 0.12, "max": 0.97}, "thresholds": {"run": 0.8, "reject": 0.95},
     "backlog": {"length": 3, "max": 64}}

`overloaded` (503) means utilization is at or above the reject threshold, `backlog_full` (429) means the bounded backlog is
full, `draining` (503) means the node is preparing an update. All carry `Retry-After` and the utilization object. 401 and
403 are authentication and authorization; 400 a bad request; 422 a request the node can never satisfy (unknown kind,
hints above the node's totals).

## Task state machine

    submit ──► queued ──► running ──► succeeded
                 │           ├──────► failed      (non-zero exit, signal, limit exceeded, farmd stopping)
                 └─cancel──► cancelled ◄─cancel─┘ (running: SIGTERM to the task's process group, SIGKILL after grace)
    submit ──► rejected  (refused by back-pressure or policy; returned to the caller, not stored as a task)

`succeeded`, `failed`, `cancelled` are terminal; terminal tasks keep logs and artifacts until deleted or collected.
Every transition is written to the task's `task.json` (write to a temp file, fsync, rename) before it is visible.

## Scheduler and back-pressure

Utilization is the maximum of three measured fractions, each 0 to 1: CPU busy, memory in use, and disk (the larger of the
work file system's used fraction and farmd's use of its optional `disk_budget_bytes`). `metrics` (default all three) chooses which of them count toward back-pressure; all are still reported. Thresholds, both configurable:

- `thresholds.run` (default 0.80): below it, queued work may start.
- `thresholds.reject` (default 0.95): at or above it, new submissions are rejected (503).

On submit: if utilization is at or above `reject`, or the node is draining, reject. Otherwise append to the backlog; if the
backlog already holds `max_backlog` tasks, reject (429). A task is never started directly by `submit`: it is enqueued and
the scheduler pass then starts whatever is first, so a new submission can never overtake the backlog.

Scheduler pass (on every submit, finish, cancel, priority change and every second): while the head of the queue exists and
utilization is below `run` and running tasks are fewer than `max_running` and the head's resource hints fit in what
remains, start the head, then wait `start_settle` seconds before the next start so the measurement can catch up. The queue
is ordered by priority (higher first), then submission order (FIFO). Strict backlog-first: if the head does not fit, no
later task is started in its place (no skipping); hints above the node's totals are rejected at submit so the head cannot
wait forever. Cancelled queued tasks leave the queue at once; priority changes re-sort it.

The requester's side: on 429 or 503 it reads `Retry-After` and the utilization, and the client library's `pick-worker`
walks its worker list, skipping nodes that reject or do not answer. A node in the `backlog` band is chosen only if no
node is in the `run` band.

## Resource accounting and limits

| Quantity | Linux | FreeBSD | Fallback |
|---|---|---|---|
| CPU busy | `/proc/stat` deltas | `sysctl kern.cp_time` deltas | load average / CPU count |
| Memory in use | `/proc/meminfo` MemAvailable | `sysctl hw.physmem` with `vm.stats.vm.v_free_count`, `v_inactive_count`, `v_page_size` | none (reported unknown, counted 0) |
| Disk | `os.statvfs` on the work root | same | |
| Per-task RSS and CPU | `ps -o rss` per process group; `wait4` rusage at exit | same | |

Per-task limits (defaults and maximums in config; a request may only lower them): `wall_seconds` (killed on expiry),
`cpu_seconds` (`RLIMIT_CPU`), `mem_bytes` (the group's RSS is polled; exceeding it kills the group; no `RLIMIT_AS`, which
breaks JVM and mmap-heavy builds), `disk_bytes` (the work directory is measured by walking it without following links, and
`RLIMIT_FSIZE` caps a single file), `log_bytes` (output is redirected to a file; exceeding it kills the task). `rctl` on
FreeBSD (`jail`-less per-user limits) and cgroups on Linux are stronger and are a later option for the `run_as` user.

Garbage collection (every `gc.interval` seconds and at start): farmd removes finished task directories older than
`gc.max_age_seconds`, then oldest-first until the finished tasks' total size is below `gc.max_total_bytes`. It deletes only
what it created: the state directory carries a `.farmd-owned` marker, only direct children of `tasks/` that contain
`task.json` written by farmd are candidates, symbolic links are removed as links and never followed, and a directory
that is not a real directory under the real state path is skipped. Running and queued tasks are never collected.

## Persistence

State directory (`state_dir`, owned by the service user, mode 0700): `.farmd-owned`, `tasks/ID/{task.json,log,in/,out/,work/}`,
`update/`. On start farmd reloads every `task.json`: queued tasks stay queued in their original order; a task recorded as
`running` is marked `failed` with `error: "interrupted by restart"` (farmd does not guess whether a pid is still ours, so
it signals nothing it did not start in this run). On SIGTERM it stops the process groups it started, marks them failed
with `error: "farmd stopping"`, and exits. The service files use control-group kill (systemd) or `daemon -P` so orphans are
reaped.

## Auth

Tokens file (JSON, mode 0600): `{"tokens": [{"name": "agent-a", "sha256": "HEX", "scopes": ["read","submit"], "kinds": ["*"]}]}`.
`farmd token create NAME --scopes read,submit` appends a record and prints the token once; the file is re-read when it
changes, so revocation is a file edit. Comparison is constant-time.

## Update protocol

Implemented in `system/farmd-cpp/update.cpp`. Updates are enabled by `update.install_root` (the worker template sets it to
`~/farmd`). Verification is applied **when configured** and is a plain version check otherwise, which is the posture for a
private LAN with one administrator: `update.allowed_signers` (an ssh allowed-signers file holding the pinned PUBLIC key;
`ssh-keygen -Y verify`, namespace `farmd-update@daemonarchy`, identity `update.identity`) and/or `update.pinned_digests`
(`SHA256-HEX VERSION` per line). farmd and its builders hold no private key; bundles are signed elsewhere.

A bundle is a ustar tar with `VERSION`, `farmd` and (optionally) `farmctl` at its top level; `farmd bundle OUT --version V
--farmd BIN [--farmctl BIN]` writes one. Two ways in: **pull** (`update.url`, an `http://` URL or a local directory holding
`latest.json` `{"version":"V"}`, `farmd-V.tar` and, with signatures, `farmd-V.tar.sig`; checked every `update.interval`
seconds or by `POST /v1/update/check`) and **admin push** (`POST /v1/update/push`, body = the bundle, headers
`X-Farmd-Version` and, with signatures, base64 `X-Farmd-Signature`; admin scope). `GET /v1/update` reports the state.

1. Never downgrade or act on an equal version; a version that failed before is not retried.
2. Verify when configured; a failure leaves the running version untouched.
3. Idle gate and drain: with a task running and `update.drain: true` (default) the node drains (503 to new work, running
   tasks finish, the backlog stays queued) and installs when the last task ends; with `drain: false` it waits for idle.
4. The hardened extractor accepts regular files and directories only: no links or devices, no absolute or `..` names, no
   subdirectories, size and member caps, header checksums checked. The candidate's `farmd selftest` runs in a scratch state
   directory with a scrubbed environment; any failure deletes the candidate and records the version as failed.
5. Atomic switch: `releases/V.new` is renamed to `releases/V`, `update-state` records `pending`, `previous` and `attempts`,
   and `current` is replaced by renaming a temporary link over it. farmd then exits 75 and the supervisor (rc.d `daemon -r`,
   systemd `Restart=always`) restarts it. The running version after that is the one in `current/VERSION`.
6. Rollback: the fixed launcher `farmd-run ROOT CONFIG` (never replaced by an update) counts a start of a not-yet-healthy
   version; farmd marks itself healthy after five seconds of serving. After two unhealthy starts the launcher points
   `current` back at `previous` and records the bad version. The last `update.keep` releases are kept.

`farmctl update status|check|push BUNDLE --version V [--sig FILE]` drives one node, and `farmctl fleet update --bundle FILE
--version V --registry FILE` pushes to every worker in turn, waits for a draining worker to install and for it to answer
as the new version, and stops at the first failure. `update_test` covers versions, hardening, pinned-digest and ssh-signature
verification (with a throwaway key), atomic install and pruning, launcher rollback, drain, pull from a directory and push
through the API; `rollout_test` runs two real farmd processes under the launcher and rolls a bundle through them.

## Capability schema

`GET /v1/capabilities` returns:

    {"farmd_version": "1.7.0", "api_version": 1,
     "features": ["tasks", "priority", "backlog", "cancel", "artifacts", "logs", "update-verify", "mtls", "request-id"],
     "os": "FreeBSD", "os_release": "16.0-CURRENT", "arch": "amd64", "node": "NODE-NAME",
     "kinds": [{"name": "bazel-test", "description": "...", "max_args": 32, "limits": {...}}],
     "limits": {"wall_seconds": 7200, "...": 0},
     "resources": {"cpus": 8, "mem_total": 0, "disk_total": 0, "disk_free": 0},
     "utilization": {"cpu": 0.1, "mem": 0.3, "disk": 0.2, "max": 0.3},
     "thresholds": {"run": 0.8, "reject": 0.95}, "backlog": {"length": 0, "max": 64},
     "update": {"enabled": false, "mode": "off"}}

`kinds` lists only what the calling token may use. The `node` value is a name the operator configures, not a discovered
hostname, and no address or credential appears.

## Client library and CLI

`farmd.client.Client(url, token_file=..., ca_file=..., unix_socket=...)` has `submit`, `list`, `get`, `update`, `cancel`,
`delete`, `capabilities`, `status`, `logs`, `artifacts`, `fetch`; HTTP 429 and 503 raise `BackPressure` carrying
`retry_after` and `utilization`. `pick_worker(workers)` returns the best accepting worker; `submit_any(workers, spec)`
walks the list and fails over on back-pressure or an unreachable node. The CLI `farmc` (`python3 -m farmd.client` or the
Bazel target) wraps these: `submit`, `list`, `get`, `update`, `cancel`, `delete`, `capabilities`, `logs`, `fetch`,
`pick-worker`. A client config file (untracked, mode 0600 for any token file it names) lists workers by name; nothing
about hosts or tokens is committed. See `system/farmd/etc/workers.example.json`.

## How farm.py becomes a client

`farm.py` today shells out over ssh and splits targets statically. Its later form keeps `targets` and `plan` (they only
read the repository) and replaces `sync` and `run` with `farmc submit` of a `bazel-build` kind, one task per share, over the
worker list, using `submit_any` so a busy worker does not stall the run and the report is assembled from task results
(`GET /v1/tasks/ID`, `fetch`). Cost-weighted shares can then be pulled by workers from a queue instead of pre-split. That
conversion is a separate change, not made here, and `farm.py` is unchanged.

## Service files

- FreeBSD: `system/farmd/etc/rc.d/farmd` (rc.conf: `farmd_enable`, `farmd_config`), runs `farmd-run` under `daemon(8)` as the
  `farmd` user.
- Linux: `system/farmd/etc/farmd.service`, `User=farmd`, `Restart=always`, `KillMode=control-group`, hardening options.

## Build and test

No make. `system/farmd/BUILD.bazel` defines one `sh_test` per test module (scheduler, farm, api, update, integration, tls) in the
neighbours' style; the code is Python 3 standard library and runs from source (`python3 -I system/farmd/farmd/__main__.py serve
--config FILE`), so there is no py_binary to build. `bazel test //system/farmd:all` (Linux) and
`bazel test --config=freebsd //system/farmd:all`. The tests use `ssh-keygen` and `openssl` with throwaway keys made in a temp
directory (the TLS test skips without `openssl`). The integration test starts two farmd processes on loopback and checks that
503 and 429 back-pressure on the first makes the client library and CLI fail over to the second.

## Language decision and revised direction (2026-12-21)

Operator policy: daemonarchy's built-in software is written in C or C++ (Lua 5.4 where dynamic behavior is needed, and as the
configuration language). The Python `system/farmd/` merged first is therefore a **reference implementation and behavioral
specification only**: nothing Python ships. Plan:

1. Re-implement the farmd server, the client library and `farmctl` (`farmc` kept as an alias) in C++17 with in-tree or
   base-system dependencies only, native Bazel `cc_binary`, `cc_library` and `cc_test` rules, no make. The daemon core stays
   C++; Lua 5.4 may carry the configuration, the fleet registry and task-kind definitions.
2. Keep API v1, back-pressure, scheduling and the update protocol exactly as specified above. The Python test scenarios
   (78 at merge, 95 on the reference branch) are the behavioral spec and are ported to C++ tests or shell/Lua drivers.
3. Revised posture (trusted LAN under one administrator, never public-facing): authentication optional and off by default
   (a single shared admin token or per-client tokens by configuration; `enforce_auth` and `require_tls` are one line each);
   plaintext non-loopback binds allowed. Updates: pull and admin push, verified whenever verification material is configured,
   otherwise a plain version check with the same self-test, atomic switch and rollback.
4. Operational best practice: OpenAPI description at `/v1/openapi.json`, `Idempotency-Key`, task leases with heartbeats,
   graceful drain, structured JSON logs, Prometheus `/metrics`, `/v1/health` (liveness) versus `/v1/ready`, additive-only
   changes within v1 (a breaking change ships as /v2 beside it), configuration from a file plus `FARMD_*` environment.
5. Restart: running tasks are re-adopted by recorded pid and start time and reconciled (an exit-status file written by the
   task wrapper settles tasks that finished while farmd was down). Runners are pluggable: process group with rlimits (default),
   FreeBSD jail, Linux cgroup v2. Results: artifacts through the API plus an optional shared-store URL. Discovery: static list,
   optional mDNS announce and browse.
6. `farmctl`: `task`, `fleet` and `worker` verbs, `--json` everywhere, distinct exit codes (back-pressure, unreachable,
   not found), a fleet registry file (no inline secrets; tokens by file or environment; import from `fleet/farm.example.json`),
   cordon and drain, rolling updates one node at a time, bulk cancel by label.
7. The Python tree is removed in the same PR series once the C++ implementation passes the same scenarios.

The Python reference with the revised behavior is on branch `farmd-lan` (not for merge).

## Open design questions

- Process isolation beyond rlimits (jail per task on FreeBSD, cgroups or a user namespace on Linux)?
- Should the update channel be pull only as designed, or may an admin push a bundle through the API (still verified)?
- Discovery: a static worker list now; mDNS later, in step with the package cache design?
- Result transport to a shared store rather than through the API for large artifacts?
