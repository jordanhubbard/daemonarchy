# Remote execution across the build farm (design)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal CACHE-001 and BUILD-002
- **Completion / archival evidence:** pending; the amd64 trial (scheduler, executors, `--config=remote`, `//:world` speedup, kill-an-executor test) and the arm64 pool are still to run
- **State note:** design only. Nothing in the repository deploys Buildbarn or defines a remote-execution configuration: `.bazelrc` has only `--config=fleet` (a shared remote cache, no executors). The farm builds by static partition or `farmctl fanout` over the shared cache.
- **Method:** Buildbarn (Go) as the Remote Execution API server and executor, driven by farmd; written 2026-12-23
- **Related:** [build farm](build-farm.md), [farm service (farmd)](farm-service.md), [shared build cache](build-farm.md)

The operator's goal: one Bazel build spreads its actions over every worker of the farm (amd64 and arm64), remote execution and the remote cache are part of how the farm builds (not an optional trial), workers join and leave at any time, hardware is unreliable, and a job or an action that was running on a lost worker moves to another eligible one and the operator can see that it did.

## 1. Choice of server and executor: Buildbarn

Buildbarn is `bb-storage` (CAS and action cache), `bb-scheduler` (queues, platform matching), `bb-worker` (pulls actions) and `bb-runner` (runs the command as a separate, unprivileged process). Why it, and what was checked (the sources of `bb-remote-execution` and `bb-storage`, December 2026):

- **FreeBSD:** the worker, runner, process cleaner and credentials code build for `darwin || freebsd || linux` (`cmd/bb_worker/main_unix.go`, `pkg/runner/local_runner_unix.go`, `pkg/cleaner/process_table_cleaner_unix.go`, `pkg/credentials/proc_credentials_unix.go`), and the Bazel files carry `@rules_go//go/platform:freebsd` branches. Go cross-compiles static binaries (`GOOS=freebsd GOARCH=amd64|arm64`) on any host, so executors need no Go toolchain on the workers, and the Mac-hosted arm64 VMs run the same binary as everything else. This is the property the other candidates lack, or cannot be shown to have.
- **No FUSE needed:** the worker's `native` build directory hard-links inputs from a local cache next to the build directories; FUSE (flaky on a VM) is not used.
- **Language policy:** it is third-party infrastructure; Go is allowed there. Nothing of it ships in a Daemonarchy image.
- **Authentication:** gRPC servers support `tls_client_certificate` and JWT policies (`AuthenticationPolicy`), so mutual TLS with files only (section 5).
- **Failure behaviour that matters here:** when a worker stops synchronizing, the scheduler completes its running task with `UNAVAILABLE` ("Worker ... disappeared while task was executing", `in_memory_build_queue.go`), which Bazel retries (`--remote_retries`); a task that keeps crashing workers is abandoned after `WorkerTaskRetryCount` attempts. Workers can be drained (`AddDrain`) and terminated (`TerminateWorkers`) through the scheduler's admin gRPC.

Not chosen, and why (not verified on FreeBSD here, which is the reason): NativeLink (Rust; no FreeBSD target in its CI), Buildfarm (Java; its sandboxing and cgroup use are Linux-oriented), BuildBuddy OSS (Go, but its executor is built around Linux containers and macOS). If one of them is shown to run on FreeBSD it can replace Buildbarn: the contract used here is only the Remote Execution API and platform properties.

## 2. Topology and network

Executors dial **out** to the scheduler. Nothing is opened inward, and no firewall or host network setting changes.

- **Scheduler host:** one always-on host, `SCHEDULER_IP` (an address, never a name: some workers cannot resolve names). It runs `bb-storage` and `bb-scheduler` as farmd services (section 6). The Linux host that already runs the fleet page is the candidate, since the amd64 workers and the Mac hosts reach it. Measured 2026-12-23: the three amd64 workers connect to it by IP; the Mac hosts connect to it; the arm64 VMs behind QEMU user-mode NAT reach the internet and their Mac's gateway but not the LAN.
- **amd64 workers (direct):** `bb-worker` and `bb-runner` dial `SCHEDULER_IP:PORT` over the LAN.
- **arm64 VMs (through the existing ssh route):** the VM cannot reach the LAN, so the scheduler host opens `ssh -R` into each VM through the same jump route the fleet tunnels already use; the VM's executor dials `127.0.0.1:PORT`, which is the scheduler. This is the fleet tunnel supervisor, reversed: one supervised process per VM, owned and stopped by the supervisor.
- **Clients:** Bazel runs on a FreeBSD host of the same architecture as the pool it uses (its repository rules configure toolchains on the host they run on). `--remote_executor` and `--remote_cache` name the same service.

## 3. Platform properties: only matching workers run an action

Native rules read the host sysroot, so an action may only run where that sysroot is the same.

- Each executor advertises `arch` (`amd64`, `aarch64`), `abi` (`freebsd16.0-amd64`), `osreldate` (`uname -U`) and `sysroot`, a digest of the headers and libraries under `/usr/include` and `/usr/lib` computed when the executor starts. The scheduler matches the action's platform exactly on these keys.
- Observed 2026-12-23: the three amd64 workers are all FreeBSD 16.0-CURRENT, two at `osreldate 1600032` and one at `1600026`: they are **different pools** until that one is brought level (the digest would differ; only the same digest may mix).
- `.bazelrc` gets `build:remote` (off by default) with the `--remote_executor`, `--remote_cache`, the TLS file flags and `--remote_default_exec_properties` for the pool the client belongs to; the address is a per-run choice (as the existing `fleet` config does), never committed.
- Identical output: the same sample of targets is built locally and remotely and the output digests compared (section 9).

## 4. Membership: join, leave, drain, unreachable

A worker is in exactly one state, shown in the fleet UI and `farmctl fleet status`: `joining`, `active`, `draining`, `unreachable`, `left`.

- **Registry and discovery drive the pool.** The JSON registry (`farmctl fleet join/leave`) and mDNS discovery name the workers. A pool controller (a small farmd service on the scheduler host, C++) reconciles registry against executors: a worker that joins gets an executor started on it as a farmd job (kind `re-executor`, below); a worker that leaves is drained, its executor stopped when idle.
- **Detection.** The executor is a farmd task with a lease (`lease_seconds`, already in the task model) that the controller heartbeats; the scheduler's own worker synchronization is the second signal. A worker is `unreachable` when its farmd does not answer for `unreachable_after` seconds (default 30) and its executor stopped synchronizing; it returns to `active` on its own (the executor re-registers by dialing out again).
- **Drain.** `fleet drain NAME` sets farmd's drain flag (no new jobs) and the scheduler's `AddDrain` for the worker's executor (no new actions); running work finishes. `leave` implies drain.

## 5. Security

- The current shared cache is unauthenticated. Remote execution must not widen that: the scheduler and storage listen only with **mutual TLS**. A private CA is generated on the scheduler host; its key never leaves it. Each executor and each client gets its own certificate, issued by a script that writes files mode 0600; Bazel reads them through `--tls_certificate`, `--tls_client_certificate`, `--tls_client_key` (paths, never contents). Nothing secret is printed, committed or placed on a command line.
- Executors hold only their scoped client certificate, no package-signing key and no credentials of any other kind. The builder-never-signs rule is unchanged.
- Executors run as an unprivileged user (`bbexec`) in their own working directory; `bb-runner` runs as a second unprivileged user and `bb-worker` cleans stray processes between actions. FreeBSD offers no unprivileged sandbox for this; actions are as isolated as the build users are from each other, and the hermetic inputs come from the content-addressed store. A jail runner is a later option on the same interfaces.
- The scheduler's admin port is not exposed; the pool controller talks to it over a unix socket.

## 6. How it fits farmd

farmd stays the job and fleet control plane; every host is a farm of one that can join the pool.

- Kinds (per-kind files in `kinds.d`, shipped in a package): `re-executor` (starts `bb-worker` and `bb-runner` for one pool, long-running, lease-heartbeated, stopped by cancel), `re-scheduler` and `re-storage` on the scheduler host. They are ordinary or `submitter` kinds with fixed argv and no interpreter; the executor kind runs as the `bbexec` user.
- Lifecycle: start, stop and drain are farmd operations (`task submit`, `task cancel`, `fleet drain`), so the existing token, label and attach tools apply and an executor is visible next to the build jobs.

## 7. Failure handling

**Layer 1, farmd jobs.** A job submitted with a retry budget (`fleet submit --retries N`, default 0 for builds, 2 for idempotent kinds) is tracked by the fleet controller. When its worker is lost (lease expires, node unreachable past `unreachable_after`, node restarted and the task is gone) the controller requeues it on an eligible worker:

- the new task carries `request_id` `KEY-aN` (the same key, attempt N), labels `attempt=N`, `retry_of=<previous task id>`, `retry_cause=lost-worker|unreachable|node-restart`, `worker=<name>`;
- the earlier attempt's task and log stay where they were (the log of a lost attempt is fetched once if the node answers, else recorded as unavailable); `farmctl task get ID` and the fleet UI show attempt number, cause and the chain;
- never retried: cancelled, stopped by the user, and permanently failed jobs (the program exited non-zero or was killed by a limit); retries are bounded by the budget and by a minimum interval between attempts; when the budget is spent the job is marked `failed` with cause `retries-exhausted`.

**Layer 2, remote actions.** A lost executor's actions complete with `UNAVAILABLE` and Bazel re-executes them on another executor (`--remote_retries`, `--remote_retry_max_delay`), so a build survives an executor dying. The scheduler abandons an action that kills `WorkerTaskRetryCount` workers.

**Eligibility.** Both layers move work only to a worker with the same `arch`, `abi`, `osreldate` and `sysroot` (an action) or the same arch and ABI properties (a job). When nobody qualifies the work waits, and the fleet UI and `fleet status` say why (`no worker with arch=aarch64 abi=...: 0 of 3 active`); it never fails silently.

## 8. Operator view

When a worker drops: its row turns `unreachable` with the time; jobs that were running on it show `lost`, then reappear as `attempt 2` on another worker with the cause; `task get` lists the chain; the pool controller's log has one line per transition (no addresses in the fleet page, only worker names). When it returns, it is `active` again and its executor re-registers. When one is drained, it shows `draining` until idle and then `left`.

## 9. Plan and verification

1. **This document.**
2. **amd64 trial** (three amd64 workers, pools split by `osreldate`): scheduler and storage on the scheduler host, executors via `re-executor`, `build:remote`; a medium subtree, then `//:world`; speedup against the single-host cold times (cold amd64 `//:world` on one worker is the baseline); output digests of a target sample equal to a local build; **kill an executor mid-build** and show the build succeeds with identical outputs.
3. **farmd layer:** a test with a fake worker that disappears (lease expiry, unreachable, restart) proving requeue to an eligible worker, attempt and cause recorded, no retry of cancelled or failed jobs, retry bound, waiting with a reason when nobody qualifies.
4. **arm64 pool** the same way (reverse tunnels), then both architectures under one registry.

Limits kept throughout: no credentials or private addresses in the repository or in output, no firewall or host network changes, only processes started by this work are stopped (by pid or task id), and no host is used that the operator has not named.
