# Farm service (farmd)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals CACHE-001 and BUILD-002
- **Completion / archival evidence:** deployed on the x86 build workers and an aarch64 VM, with a live rolling update recorded in the pull request that merged the update protocol (#901); test counts per platform are in the pull requests of the series (#787, #877, #879, #882, #886, #889, #892, #893, #901). Not done: nothing of the original list, and the aarch64 VMs that still run the first build.
- **Method:** reading of the former `scripts/fleet/farm.py` (now `farmctl farm`), [the build farm page](build-farm.md) and the former `tests/farm.py`; written in C++17 (no Python ships); developed and tested on Linux aarch64 and FreeBSD amd64.
- **Code:** `system/farmd-cpp/` (library `farmd_core`, daemon `farmd`, client `farmctl`), service files in `system/farmd-cpp/etc/`, deployment by `farmctl fleet deploy`, `fleet rc-install` and `fleet service install-events` (`fleet_ops.cpp`); the fleet page is the `farmd-fleet` service (`fleet_service*.cpp`, `fleet_model.cpp`)

`farmd` is a small service that runs on any Daemonarchy node and does work for requesting agents and services. It
generalizes the static driver in [the build farm page](build-farm.md): `farmctl farm` (formerly `farm.py`) pushes a fixed partition of Bazel targets
to workers over ssh; `farmd` lets each worker decide for itself whether it can take a task, tells the requester plainly
when it cannot, and lets the requester move on to another worker. It is remote code execution infrastructure and is
designed as such for a private LAN under one administrator: tasks run from an allowlist, authentication and TLS are one
configuration line each and off by default, and an update is verified whenever verification material is configured.

## Design principles

These hold for every part of the farm; the sections below are the detail.

1. **A worker owns its queue and measures itself.** Each farmd keeps its own bounded queue, decides how many tasks to run from its own measurement of CPU, memory and disk I/O (a rolling mean, not a spike), and over-commits a little so it stays busy. Nothing outside a worker second-guesses that.
2. **The scheduler pushes; a worker may say no.** A requester places work on a worker, and a worker that cannot take it answers 429 (backlog full) or 503 (overloaded or draining) with `Retry-After`. Back-pressure is the normal answer, not an error: the requester tries another worker or waits. A worker accepts enough work to stay busy, never more than it can finish.
3. **State changes are pushed as events; consumers subscribe.** Task lifecycle, periodic load samples, admission and drain changes and mesh membership are published on each farmd's `GET /v1/events` stream ([Event stream](#event-stream-get-v1events)). Drivers, the fleet UI and scripts subscribe, resume from a sequence number after a disconnect and take a snapshot on a gap; they do not poll for completion and they do not read each other's files. Polling remains only as the fallback for a farmd that has no stream.
4. **The registry is dynamic data.** The list of workers is the fleet registry plus the mesh membership, re-read on change; no consumer carries its own list, and no consumer tunnels around the network.
5. **The fleet UI is a subscribing micro service** (`farmd-fleet`, [Fleet web UI](#fleet-web-ui-as-a-lan-service)): it follows the registry, subscribes to every node and serves a read-only page over its own event stream.
6. **A build is a first-class object.** Tasks carry labels (`build=NAME`, optionally `abi`, `root`); a driver that knows the total also publishes progress to the fleet service's build API. A build is shown from those, never from a file on the driver's disk.
7. **Read-only by default.** Anything that changes the farm (drain, cancel, publish) is off until the operator turns it on, and drain and cancel from the page need a loopback listener and a token file.

## Using the farm (agent quick start)

Every worker runs `farmd` on port 7391, listening on the LAN (`0.0.0.0:7391`), in open mode: **no token is needed** (no
token file is configured, so every caller is admin; the farm is a trusted local LAN, and tokens exist only on a farm whose
operator turns on `enforce_auth`). A worker is addressed by its farmd URL and reached directly from the controller; there is
no tunnel (operator decision, 2026-12-27). The worker list lives in your untracked `fleet/farm.local.json` (template:
`fleet/farm.example.json`) and your untracked `fleet/farmd-fleet.local.lua` (template: `fleet/farmd-fleet.example.lua`), never
in the repository:

    export FARMD_ENDPOINT=http://WORKER.local:7391           # or pass --endpoint to every farmctl call

The one exception is a VM that is not bridged onto the LAN (libvirt or QEMU user-mode NAT only): its farmd is not reachable, so
its farm-config entry keeps a loopback `"farmd"` URL plus an `"ssh"` array and the operator keeps an `ssh -L` tunnel to it up (the registry then lists the tunnel's loopback endpoint). Bridge
the VM instead ([Adding a worker](#adding-a-worker-direct-lan-access)); the tunnel is a stopgap, not a mechanism to design around.

Put your sources on the worker (the same `git archive ... | ssh ... tar -x` that `farmctl farm sync` does), then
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

To see the whole farm, list your workers in the fleet registry (JSON or Lua, no secrets; `farmctl fleet join`, `leave` and `discover` maintain
`~/.config/farmctl/fleet.json`) and run `farmctl fleet status --registry FILE` (one line per worker, exit 4 if any is unreachable), or open the
fleet web service: `farmd-fleet` follows the registry and the mesh, subscribes to every worker's event stream and serves one page (per worker CPU,
memory and disk bars, running jobs against the limit, backlog, back-pressure state, every task, every build) at its LAN URL, announced over mDNS as
`_farmd-fleet._tcp`. It is read-only; see [the fleet page and metrics](../fleet-ui-and-metrics.md). Each farmd also serves its own page at
`http://127.0.0.1:LOCALPORT/ui` (add `?controls=1` for cancel buttons).

Always use `--json` in scripts. Exit codes of `farmctl`: 0 ok, 1 error, 2 usage, **3 back-pressure**, 4 unreachable,
5 not found, 6 task did not succeed.

**Exit 3 means the worker said no, on purpose.** It answered 429 (its backlog is full) or 503 (it is overloaded or
draining) with `Retry-After` and its utilization. Nothing was queued and nothing was lost. Do not retry in a loop on the
same worker: submit to another worker, or wait the `Retry-After` seconds. Exit 4 means the worker is unreachable
(tunnel down or farmd stopped); treat it like exit 3 and move on. Queued tasks run strictly in the order accepted within a
priority, so a task is never starved by one submitted later. `farmctl farm` does all of this for its runs: a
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
refreshing a worker is `farmctl fleet deploy NODE MAXRUN BINDIR -- SSH-COMMAND...`.

## Placing a job on the least loaded worker

Do not pin builds to hand-picked workers: the fast ones then idle while the favourites run at 100%. Let the fleet pick:

    farmctl --registry ~/.config/farmctl/fleet.lua fleet submit [--arch amd64|aarch64] [--exclude WORKER]... [--key K] [--wait] KIND ARG...

`fleet submit` reads the registry (default `~/.config/farmctl/fleet.lua` or `fleet.json`, or `--registry FILE`, or
`--discover`), polls every worker's status and capabilities in parallel, ranks the eligible workers and submits to the
best one. It prints `WORKER TASK-ID` (with `--json`: `{"worker":..,"id":..,"task":{..}}`); `--wait` then blocks as `task submit
--wait` does and exits 6 if the task did not succeed. The ranking is: most free job slots (`max_running - running - queued`,
so waiting jobs count against a worker and the number can be negative), then lower CPU utilization, then lower memory
utilization, then name. A worker is skipped when it is unreachable, draining, not accepting, has a full backlog, has a different
architecture than `--arch` (`x86_64` and `arm64` are accepted spellings), is named by `--exclude`, or reports less free disk than
`--min-disk-gib` (default 20). If nobody is eligible nothing is submitted, the reasons are printed and the exit code is 3. If
the chosen worker answers 429/503 or vanishes in between, the next best worker is tried; any other refusal (bad kind, bad
arguments) is final. `--key` still gives idempotency (the same key re-sent returns the existing task on the worker that took
it, as long as that worker is still the best one; pin with `--worker` for strict repeatability). `--worker NAME` skips the
ranking and submits to that worker, so an agent that has staged a source tree on one worker can still target it.
A job whose workspace directory exists only on some workers needs `--exclude` for the others (or a tree synced to every worker).

## Per-kind root, verbs, kill grace and the unix socket

- **Root kinds.** A kind may say `"run_as": "root"`. It is honoured only when farmd itself runs as root (otherwise a submit gets
  503), and farmd **refuses to load** the configuration unless the kind has a fixed absolute `argv`, a non-empty `verbs` list and
  an `arg_pattern`; an interpreter or wrapper (`sh`, `env`, `sudo`, `python*`, `lua*`, `find`, ...) may not be a root kind. The first
  argument must be one of `verbs` (letters, digits, `-_.`); every later argument must match `arg_pattern` completely (the pattern
  is the only barrier against option injection: anchor it on what the program may take). Ordinary kinds may use `verbs` too.
  Other kinds still run as the node's `run_as` user.
- **Submitter kinds.** A kind may say `"run_as": "submitter"`. When farmd runs as root and the client is a unix-socket peer
  (the kernel-reported uid, never a header) with a uid above 0, the task runs as that user: uid, primary gid and the account's
  supplementary groups (`getgrouplist`; root's group only if the account has it), `USER` and `LOGNAME` set, `HOME` the account's
  real home when it exists and belongs to it (otherwise the task's `work` directory), and the same minimal environment as any
  task (`PATH`, `LANG` and `LC_ALL` (both `C.UTF-8`), `TMPDIR`, `FARMD_*`; nothing is inherited from farmd). The task directory is chowned to that user at
  start and stays mode 0700, so another peer can neither read the output through the API (404, as before) nor open the files on
  disk; the state and `tasks` directories are 0711 (traverse only) whenever a node user or a submitter kind exists. Everyone else
  keeps the node's `run_as`: a TCP or token client, and a root peer (root is never used implicitly). If the node has no `run_as`
  those submits get 503, and a peer with no account gets 403. A non-root farmd runs everything as its own user. A task
  that finds its submitter deleted fails to start. Limits are unchanged, but writes into the real `HOME` are not counted in the task's
  disk quota. The shipped `bazel`, `cp` and `mkdir` kinds are submitter kinds, so a `make` run by alice builds as alice.
- **Who may submit one.** Not an anonymous open-farm client and not a token with `"*"`: a token must list the root kind by name in
  its `kinds`; a unix-socket peer that is root or farmd's own user may; any other peer only if the kind's `allow_unix_groups`
  contains one of the peer's groups. Capabilities hide a root kind from clients that may not run it.
- **`kill_grace_seconds`** (per kind, 0 to 3600; the node's `kill_grace` is the default) is the time between TERM and KILL. The task
  wrapper now waits for the program instead of dying on the group's TERM, so the program really gets the whole grace (an install
  can finish its step and write its journal); before this change the wrapper exited on TERM and the program was killed at once.
- **Unix socket.** `unix_socket` is created `0600` owned by the user farmd runs as (root for a host service), or `0660` with
  `unix_socket_mode: "0660"` and `unix_socket_group`; other modes are refused, and a root farmd refuses a world-writable
  directory. A connection is identified by the kernel's peer credentials (`SO_PEERCRED`, `getpeereid` on FreeBSD), never by a
  header: the client is named `unix:USER`, needs no token, may see only its own tasks unless it is root or farmd's user. TCP
  keeps its tokens (or open mode) and never inherits this.
- **Kind files (`kinds_dir`).** A package that needs a job kind drops `NAME.json` (or `.lua`) with `{"kinds": {NAME: {...}}}` into the
  node's `kinds_dir`; the files are merged with the config's own `kinds` (a name may appear once). A kind may run as root, so the
  directory and every file must be owned by the user farmd runs as and not writable by group or others, or the configuration is
  refused. Shipped in `system/farmd-cpp/etc/kinds.d/`: `bazel` (the make shim's build job), `dinst-install` (the installer engine,
  root, 60 s grace, verbs `install|migrate-source`) and `dinst-pkg` (the pkg shim's helper, root, 30 s grace, verbs
  `install|upgrade|remove|rollback|gc|refresh`, submittable by `wheel` on the unix socket). Their argument patterns allow only
  the listed flags and values that do not start with a dash, so a submitter cannot inject an option.
- **Client library.** `attach_task` (with `AttachOptions` and `AttachResult`) is in `client.hpp`: replay and follow the persisted
  log with a per-chunk callback, a final task, Ctrl-C cancel-and-wait, a detach key, retry through a farmd restart.

## Every host is a farm of one

`system/farmd-cpp/etc/farmd-local-setup.sh --bindir DIR [--root ALTROOT] [--prefix /usr] [--node NAME] [--max-running N]
[--listen HOST:PORT] [--force] [--no-start]` makes a host a farm of one; the image build runs it with `--root` and `--no-start`.
It installs `farmd`, `farmd-run` (`PREFIX/lib/farmd/bin`), `farmctl` and `farmc` (`PREFIX/bin`), the shipped kind files
(`PREFIX/share/farmd/kinds.d`), a config `/etc/farmd/farmd.json` generated from `etc/farmd.system.json` (kept on a second run unless
`--force`), the rc.d script and `/etc/rc.conf.d/farmd` (`farmd_enable=YES`, `farmd_user=root`, `farmd_rundir=/var/run/farmd`).
The service listens only on the unix socket `/var/run/farmd/farmd.sock` (0660, group `wheel`) and does not open a network port:
a local `make`, `pkg` or install shim, or any user in `wheel`, reaches it with `farmctl`, which uses that socket whenever it exists
and no endpoint is given (`FARMD_ENDPOINT` wins; `FARMD_SOCKET` names another socket). **Joining a farm is opt-in:** pass
`--listen HOST:PORT` (or edit `listen`), then list the node in a controller's registry or find it with `fleet discover`; a node
that listens on TCP is in open mode unless tokens are configured. Ordinary kinds (the `bazel` build job) run as the submitting
user when it comes through the socket and as `run_as` (`nobody`) otherwise; the root kinds `dinst-install` and `dinst-pkg` run as root, and `dinst-pkg` can be submitted by `wheel`. Linux hosts get a systemd
unit instead (`--init systemd`, the default there: `/etc/systemd/system/farmd.service` from `etc/farmd-system.service`, enabled through
the `multi-user.target.wants` link, state in `/var/lib/farmd`, `KillMode=process` so running tasks survive a restart, the socket's
group is `--group` or the first of `wheel` and `sudo`, else the socket is root only). The base closure carries it: the package `//pkgs/core/farmd:farmd_nix` (a root of `profiles/base.manifest.json`) ships the daemon, launcher, `farmctl`, the shipped kinds, a static config `etc/farmd.base.json` (node `@hostname`, which farmd resolves to the short host name; installed as `/etc/farmd/farmd.json`), the rc.d script and `/etc/rc.conf.d/farmd` with `farmd_enable="YES"`, so a base image boots with the farm of one running (a package is files only: the script is for live hosts and other layouts). The Linux package is `//pkgs/core/farmd:farmd_linux_nix` (`farmd-linux`, Nix system `x86_64-linux` or `aarch64-linux`): the same daemon, launcher, `farmctl`
and kinds, `etc/farmd.linux.json` (state in `/var/lib/farmd`), `/etc/systemd/system/farmd.service` (the unit the setup script writes, rendered at build time with
`/usr/lib/farmd`), the `multi-user.target.wants` link that enables it, and a `sysusers.d` entry that creates the `wheel` socket group where a distribution lacks it. It is
not in a profile yet: there is no Linux image profile, and the product image is the FreeBSD base image (below).

**Booted in an image (2026-12-22, aarch64).** `//pkgs/core/farmd:farmd_set` packs the farmd package (`farmd_install`) and the make shim (`//pkgs/core/shims:shims_install`, as `usr/local/bin/make` because the e2e base set comes from a host that still has its own `make`) as a set; `installer-e2e mkset --extra-store` adds it to the cxx_set (installer, dnix, `pkg`), `install --firstboot-script scripts/farmd-firstboot-check.sh` installs an rc.d script that runs once at boot and prints `E2E:` lines on the console, and `boot --expect E2E-DONE` waits for them. On the FreeBSD arm64 VM install and QEMU/KVM + AAVMF on Linux aarch64 (8 GiB RAM guest), the image booted to `login:` and the first boot printed: `service farmd status` ok; the socket exists; `farmctl status` over `/var/run/farmd/farmd.sock` ok; `make -C ws buildworld` run by an ordinary `wheel` user ran as a farmd `bazel` job as that user (uid 1001, with a stand-in `bazel`) and succeeded; `daemonarchy-pkg gc` ran as a `dinst-pkg` job and succeeded; `E2E-DONE failures=0`. What it showed: (1) a user outside `wheel` (`nobody`) gets "unreachable: connect: Permission denied", as designed; (2) a guest with 2 GiB of RAM refused the make job with `422 exceeds_capacity` because the shipped `default_limits` asked for 2 GiB: the shipped host configs now default to 1 GiB (a submit may ask for up to the 4 GiB maximum); (3) the `pkg` verbs have no `gc`: use `daemonarchy-pkg gc`. **amd64, 2026-12-22:** the same flow with the image built on the FreeBSD amd64 worker (cold Bazel build of `farmd_set` and `cxx_set`, `mkset`, `install --check` CHECK OK, `--firstboot-script`) and booted on a Linux amd64 host under QEMU/OVMF with TCG (no KVM) and 8 GiB of RAM reached `login:`; the first boot printed the same lines, `E2E-DONE failures=0` (farmd running, `farmctl` over the socket, `make` as an ordinary `wheel` user ran as a farmd job as that user, `daemonarchy-pkg gc` as a `dinst-pkg` job).

### A job that survives the loss of its worker

`farmctl fleet submit --retries N [--unreachable-after S] [--key JOB] KIND ARG...` places the job like any `fleet submit` and then watches it. When its worker is lost, it is submitted again on an eligible worker. Lost means: the node has not answered for S seconds (default 30), or it answers but no longer knows the task (`404`), or it restarted and settled the task as `failed` with `lost: process gone ...`. The new attempt is a new task with `request_id` `JOB-aN` and labels `job=JOB`, `attempt=N`, `retry_of=<previous task id>`, `retry_cause=unreachable|node-restart`, `retry_from=<previous worker>`; the earlier tasks and their logs stay on their nodes. `farmctl fleet job JOB` lists the chain (worker, task, state, and why it moved). Never retried: a job that was cancelled, and a job that ran and failed (its own exit status, a limit). Retries are bounded (`--retries N` extra attempts, then `retries-exhausted`, exit 6). Eligibility is the placement rule (arch, not draining, not full, enough disk): if nobody qualifies the supervisor prints `waiting for an eligible worker: alpha: arch aarch64 ... [needs arch=amd64]` and keeps waiting instead of failing. The operator sees, per transition, one line on stderr (`attempt 1 on alpha: ID`, `worker alpha lost the job (unreachable)`, `attempt 2 on beta: ID (after unreachable of alpha)`), and the labels on the new task in `task get` and the fleet page. The supervision runs in the `farmctl` process that submitted the job (`fleet submit --retries` stays attached); a job submitted without `--retries` is not watched. Tested by `//system/farmd-cpp:fleet_job_test` with a pair of real nodes, one of which disappears (and the restart, cancel, failure, bound and wrong-arch cases). Design: [remote execution](remote-execution.md).

### Joining other farms (and leaving)

A host is a farm of one until it is told otherwise; joining is opt-in on both ends and nothing is announced by default. To make hosts `alpha` and `beta` one farm:

1. **On the node that should be reachable (beta).** Let farmd listen: `sudo sh system/farmd-cpp/etc/farmd-local-setup.sh --bindir /usr/lib/farmd/bin --listen 0.0.0.0:7391 --force` (or set `"listen"` in `/etc/farmd/farmd.json` and restart the service). On a private LAN an open node needs no token; to require one, add `tokens_file` (mode 0600) to the config and give the controller a token file.
2. **On the controller (alpha).** `farmctl fleet join beta http://beta:7391 [--token-file ~/.config/farmctl/beta.token]`. It asks the node for its status first (nothing is written if it does not answer), then adds `{name, endpoint, token_file}` to the JSON registry `~/.config/farmctl/fleet.json` (`--registry FILE` or `FARMD_REGISTRY` picks another; mode 0600; only the path of a token file is recorded, never a token). A Lua registry is refused: edit it by hand. Joining the same name and endpoint again does nothing; the same name with another endpoint is refused.
3. **Use it.** `farmctl fleet status` lists the workers; `farmctl fleet submit [--arch A] KIND ARG...` places a job on the least loaded one; `farmctl fleet serve` serves the web page. Add `alpha` itself the same way if it should take jobs from the registry (its own socket is `unix:/var/run/farmd/farmd.sock`).
4. **Leave.** `farmctl fleet leave beta` removes the entry (the node keeps running its jobs). To stop beta being reachable, rerun the setup script without `--listen` and `--force`. `farmctl fleet discover` still finds nodes that announce themselves over mDNS; it never edits the registry.

Receipt, 2026-12-22: from a controller host with a temporary JSON registry in a scratch directory, `farmctl fleet join` added two real workers (the FreeBSD amd64 hosts msibsd and macdaemon, through the controller's tunnels to their running farmd; neither worker's config was touched or restarted) and wrote the registry with mode 0600; `fleet status` listed both (`util 0.35 running 1/2 accepting`, `util 0.08 running 0/4 accepting`); `fleet submit --worker macdaemon` reached that node, which refused the kind (`422 unknown_kind`: the workers' kind lists have no `echo`, so no job ran); `fleet leave msibsd` left only macdaemon in `fleet status`, and `leave macdaemon` emptied the registry (`{"workers":[]}`), which was then deleted. Joining makes no change on the worker.

Tested by `//system/farmd-cpp:join_test`: a pair of real nodes on loopback joined, used through `fleet status` and `fleet submit`, one left, the unreachable node refused, tokens kept out of the file.

## The make shim

`system/farmd-cpp/make` (Bazel target `//system/farmd-cpp:make`) is the C++ form of the 1.7 `make` shim of
[docs/make-pkg-shims.md](../make-pkg-shims.md): the same static target table (`all`, `check`, `package`, `clean`, `buildworld`,
`installworld`, `buildkernel`, `installkernel`, `install`, `-jN`, `-k`, `DESTDIR`, `MAKEOBJDIRPREFIX`, `-n`; no Makefile is read,
`-f` and `-V` are refused), but every step is a job on the host's farmd (`default_local_endpoint()`): a Bazel verb is a `bazel` job
whose first argument is the current directory (Bazel finds the workspace from it), and the copies of `install*` are `mkdir -p` and
`cp -R` jobs (shipped kinds `cp` and `mkdir`, whose patterns refuse an option-looking path). The shim blocks and streams the job's
output; several targets, and the steps of one target, run in order and stop at the first failure (exit 2, as make does); a missing
kernel target prints the same sentence as the shell shim and exits 1. Ctrl-C cancels the job and waits until farmd has settled it
(exit 130); the detach key (Ctrl-], `--detach-key`) leaves it running (exit 7); `make attach [ID]` rejoins the job (the newest
`origin=make` one without an ID). Jobs carry the labels `origin=make`, `make=TARGET`, `cwd=DIR`. The pkg shim uses the same helpers
(`run_job`, `attach_job`, `last_job_id`, `default_local_endpoint`, `parse_detach_key`, `report_failure` in `client.hpp`). Done since: the
`pkgs/core/shims` package installs this binary as `usr/bin/make` (#1067); the shell script `overlay-1.7/usr/bin/make` is gone, and the
shim's tests are `make_shim_test`. `pkg` is no longer a shell shim either: it is `daemonarchy-pkg` (`//pkgs/sysutils/daemonarchy-pkg`, #1083).

## Requirements as built

| # | Requirement | Where |
|---|---|---|
| 1 | Runs on any node, works remotely | C++17, no dependencies beyond libc (and OpenSSL for the optional TLS); HTTP/JSON over TCP (TLS optional) or a unix socket |
| 2 | Task create, read/list/status, update, delete/cancel, logs, artifacts | [API](#api) |
| 3 | Disk allocation per task, GC, CPU and memory tracking and limits | [Resources](#resource-accounting-and-limits) |
| 4 | Back-pressure with a bounded backlog; explicit rejection | [Scheduler](#scheduler-and-back-pressure) |
| 5 | Backlog first as load drains, FIFO within priority | same |
| 6 | Cancel queued and running tasks (own process group only) | [State machine](#task-state-machine) |
| 7 | Capability discovery | [Capabilities](#capability-schema) |
| 8 | Verified, atomic, rollback-able, off-by-default auto-update | [Update protocol](#update-protocol) |

## Transport and posture

Options weighed: ssh-per-call (what the first `farm.py` did: no state, no queue, every call pays a login and needs a shell account);
gRPC or a message queue (needs packages the product build must not require); a custom framing. The simplest robust choice is
HTTP/1.1 with JSON bodies, implemented in `system/farmd-cpp/http.cpp` (thread per connection, one request per connection;
load is tens of requests a second): `curl` can drive it, and status codes carry the back-pressure signal (429, 503 and
`Retry-After`). Listeners, both optional and at least one required: `listen` (`HOST:PORT`, default `127.0.0.1:7391`) and
`unix_socket` (mode 0600).

**Posture.** A farm is a private LAN under one administrator and is never public-facing, so security is not the first
principle and configuration stays simple:

- **No authentication by default.** With neither `tokens_file` nor `shared_token_file` every caller is admin. The deployed
  workers listen on the LAN and are reached directly; the LAN is the trust boundary (a farm that is not on a trusted LAN
  binds to `127.0.0.1` and is reached through an ssh tunnel instead, so the ssh login is the access control).
- **Optional tokens.** `shared_token_file` holds one shared admin token; `tokens_file` holds per-client tokens (scopes
  `read`, `submit`, `admin`, allowed kinds) stored as SHA-256 only, in a mode 0600 file owned by the service user (a looser file
  is refused and the daemon fails closed). `enforce_auth: true` refuses to start without one of them.
- **Plaintext on a non-loopback address is allowed.** TLS is optional and off by default: set `tls: {cert, key}` (PEM) and the
  TCP listener speaks TLS 1.2 or later (the unix socket stays plaintext); add `tls.client_ca` and a client certificate signed by it
  is required (mutual TLS). `require_tls: true` refuses to start without a certificate. `farmctl` uses `https://` endpoints with
  `--ca-file` (or `FARMD_CA_FILE`, default the system store), `--client-cert`/`--client-key` and `--insecure`
  (`FARMD_TLS_INSECURE=1`). Names are verified, IP literals against the certificate's IP SANs. farmd links the in-tree OpenSSL
  (`//pkgs/security/libssl` and `libcrypto`, the libraries `//pkgs/security/openssl:root` stages) on FreeBSD and the system
  OpenSSL elsewhere. `/v1/capabilities` lists `tls` and `mtls` when active.
- **Still enforced everywhere:** tasks name a configured `kind` (a fixed executable and constrained arguments; no shell unless
  `allow_shell`); a scrubbed task environment; per-task limits; hardened tar extraction and path checks; cancel signals only
  the process group farmd created for that task; GC deletes only directories farmd created; a root daemon drops tasks to
  `run_as` and refuses ordinary tasks when it has none (there is no global root switch: `allow_root_tasks` was removed; see per-kind root below); farmd and builders never hold a signing key.
- **Not a sandbox by default.** A task runs as the service user with rlimits (`runner: process`); `cgroup` and `jail` below confine it further. Do not allow a kind whose arguments let a
  caller reach other users' data. A kind that uses `sudo` (the `nix-build` example) is root-equivalent and is off by default.

## API

Version 1, prefix `/v1`, JSON bodies, UTF-8; additive changes only within v1 (a breaking change ships as /v2 beside it), `X-Farmd-API-Version` on every response. Errors are `{"error": CODE, "message": TEXT, ...}`.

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
| `POST /v1/update/check` | admin | pull: check, verify and (if idle) install now |
| `POST /v1/update/push` | admin | push a bundle (see [Update protocol](#update-protocol)) |
| `POST /v1/drain`, `/v1/undrain` | admin | stop or resume accepting work |
| `POST /v1/tasks/ID/heartbeat` | submit | renew a task's lease |
| `GET /v1/ready` | none | readiness (503 while draining or the state directory is unwritable); `/v1/health` is liveness |
| `GET /v1/metrics` | read | Prometheus text |
| `GET /v1/openapi.json` | none | OpenAPI 3.0.3 description |
| `GET /ui` | none | the monitoring page (its data calls carry the token like any client) |

Scopes on a token: `read`, `submit`, `admin` (admin implies the rest and sees all clients' tasks). Submission body:

    {"kind": "bazel-test", "args": ["//tests:all"], "priority": 0,
     "labels": {"commit": "abc123"},
     "resources": {"cpus": 4, "mem_bytes": 4294967296, "disk_bytes": 2147483648, "wall_seconds": 3600},
     "inputs": {"manifest.json": "BASE64"}, "request_id": "optional idempotency key"}

`request_id` (or the `Idempotency-Key` header) makes a retried submission return the existing task (200 and `Idempotent-Replay: true`) instead of creating a second one. `lease_seconds` makes a task cancel itself if nobody heartbeats it in time. Inputs are small files
(bounded by `limits.max_inputs_bytes`) written under the task's `in/` directory (`FARMD_IN`; keys are names relative to it); a task writes results under the `out/`
directory named by `FARMD_OUT`. A rejected submission is never silent:

    HTTP/1.1 503 Service Unavailable
    Retry-After: 30
    {"error": "overloaded", "state": "rejected", "retry_after": 30, "reason": "utilization (mean over the reject window for cpu and io) >= reject threshold",
     "utilization": {"cpu": 0.97, "mem": 0.41, "disk": 0.12, "max": 0.97}, "thresholds": {"run": 0.8, "reject": 0.95},
     "backlog": {"length": 3, "max": 64}}

`overloaded` (503) means utilization (the gate above) is at or above the reject threshold, `backlog_full` (429) means the bounded backlog is
full, `draining` (503) means the node is preparing an update. All carry `Retry-After` and the utilization object. 401 and
403 are authentication and authorization; 400 a bad request; 422 a request the node can never satisfy (unknown kind,
hints above the node's totals).

## Event stream (`GET /v1/events`)

One general, ordered, replayable stream per farmd. Subscribers: the fan-out and farm drivers (wake on a completion and refill the backlog at once instead of
sleeping `--poll`), the fleet web service, `farmctl`, scripts. It replaces polling `GET /v1/tasks/ID` and the 15 to 30 s sleeps; polling stays available as the
fallback for a farmd that has no `events` capability feature.

### Request

`GET /v1/events` with `Accept: text/event-stream` opens a Server-Sent Events stream; without it the same path answers once as JSON (the long-poll form, below).

| Parameter | Meaning |
|---|---|
| `after=SEQ` | Replay events with a greater sequence, then follow. `after=-1` (the default for a new subscriber) means "from now": only the hello event, then new events. The `Last-Event-ID` header (what an `EventSource` resends on reconnect) is the same as `after`; the parameter wins. |
| `types=a,b` | Only these event types (a prefix ending in `.`, such as `task.`, matches the family). Default: all. `hello` and `stream.gap` are always sent. |
| `wait=S` | JSON form only: block up to S seconds (at most 60) for an event after `after`. |
| `limit=N` | JSON form only: at most N events (default 500, at most 1000). |

### Event

Each event is one SSE message: `id: SEQ`, `event: TYPE`, `data: ENVELOPE` (one line of JSON). The envelope is the same in the JSON form (`{"events":[ENVELOPE...],"last":N,"epoch":E,"oldest":M}`).

```json
{"seq": 4711, "time": 1798578000.25, "node": "amd64-freebsd", "type": "task.finished",
 "client": "jkh", "data": { ... }}
```

* `seq` increases by one for every event of this farmd process, with no gaps in what a subscriber is shown (events it may not see are skipped, so a subscriber can see gaps in `seq`; it must only compare for "greater"). `time` is the node's wall clock, only for display. `client` is the owner of a task event and absent on node events.
* Types and `data`:

| Type | When | `data` |
|---|---|---|
| `hello` | first message of every stream (not in the ring, no `id`) | `{epoch, last, oldest, node, version, features}` |
| `task.queued` | a task was accepted | `{id, kind, created, state:"queued", priority, labels, resources:{cpu_seconds, mem_bytes, disk_bytes, wall_seconds}}` |
| `task.started` | its process was started | `{id, kind, created, labels, pid}` |
| `task.finished` | terminal state reached (once per task, including a cancel while queued and a lost lease) | `{id, kind, state:"succeeded"\|"failed"\|"cancelled", exit_code, error, labels, wall_seconds}` |
| `node.status` | a sample every 10 s, and after a change of `node.accepting` | `{accepting, draining, running, max_running, backlog:{length,max}, utilization:{cpu,mem,disk,io,load,max}}` |
| `node.accepting` | the admission level changed (`run`, `backlog`, `reject`) | `{from, to, utilization}` |
| `node.drain` | drain or undrain was requested | `{draining}` |
| `mesh.member` | a mesh member appeared, changed state (`alive`, `suspect`, `dead`) or left the registry | `{name, endpoint, from, to}` (`from` is `unknown` for a new member, `to` is `gone` for a removed one) |
| `stream.gap` | the subscriber asked for events older than the ring holds, or for a sequence this process never issued (restart) | `{requested, oldest, last, reset}` |

Task events carry labels and resources so that a subscriber (for example the fan-out driver, which labels its chunks) can tell its own tasks from other people's without a lookup.

### Ordering, replay and restart

* The ring holds the last 4096 events (task events, status samples and the rest in one sequence). A subscriber that reconnects with `Last-Event-ID` gets everything after it, in order, then the live stream: no event is lost or repeated across a reconnect while the ring still reaches back that far.
* If `after` is older than the ring (`after + 1 < oldest`), the stream starts with `stream.gap` (`reset: false`) and then replays from `oldest`; the subscriber must resynchronise (for a driver: ask about every task it is waiting for once).
* `epoch` identifies the farmd process. After a restart the sequence starts again; a subscriber that sends an `after` greater than `last` gets `stream.gap` with `reset: true` and the replay from `oldest`. A driver also resynchronises when the `epoch` in `hello` differs from the one it knew. The ring is not persisted; tasks and their states are (`GET /v1/tasks`).
* A task's `queued`, `started` and `finished` events are in that order. `node.status` samples are not task events and only report the sample time.

### Auth

The same bearer token or mTLS identity as every other call; the scope `read` is needed. A client sees `task.*` events of its own tasks only (an admin sees all) and every `node.*` and `mesh.*` event. The hello event does not carry tokens, addresses of clients or anything else a status call would not.

### Back-pressure on slow subscribers

The server never buffers per subscriber: a subscriber is a position in the ring and the connection is written to with a send timeout of 30 s. A subscriber that does not read, or cannot keep up, is disconnected when a write times out (it reconnects with `Last-Event-ID` and gets `stream.gap` if it fell more than 4096 events behind). A comment line (`: ping`) is sent every 15 s on an idle stream so that proxies and the client's read timeout stay quiet. At most 64 streams are open at once; beyond that the answer is 503 with `Retry-After`. An event stream never counts against the task backlog.

### Mesh fan-in

Each farmd streams its own events. A subscriber that wants the whole mesh subscribes to one member, reads `mesh.member` events and `GET /v1/mesh/members` to learn the others, and opens a stream per alive member (the fan-out driver and the fleet web service do exactly this; they merge by `node` and keep one `after` per node). Membership changes arrive as `mesh.member` events, so the set of streams follows the registry without polling. A farmd does not relay other members' events: it would put an unbounded fan-in on a build worker, and a relayed event could not keep the per-node sequence that replay depends on.

### Compatibility

`GET /v1/capabilities` lists `events` (the JSON form, which existed first and now returns the envelope above) and `events-sse` (Server-Sent Events, the lifecycle, status and mesh event types, `hello` and `stream.gap`). A consumer that needs the stream detects `events-sse`; `events` alone only says that the endpoint exists. The same document has `abi` (`amd64` or `aarch64`, the farm's ABI names) next to `arch`. `hello` carries `last`, the newest sequence, so a consumer that took a snapshot and has applied no event yet resumes with `after=` that snapshot's sequence and loses nothing in between; after a farmd restart a subscriber's `after` is ahead of the new process, and the stream answers `stream.gap` with `reset: true` and then replays from the oldest retained event. An earlier revision of the JSON form (only task terminal transitions) used a flat `{seq, id, state}` event; it was never rolled out to a worker.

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

**Admission decides on rolling means, not the instantaneous peak (2026-12-24).** farmd keeps time-weighted rolling means of its own
signals (cpu, mem, disk space, disk io, and load per CPU), sampled on every tick. The reject threshold is compared with the *gate*:
the mean over `reject_window` seconds (default 60) for CPU and disk I/O, which oscillate, and the value *now* for memory and
disk space, which do not (exhausting either still refuses at once). A burst while Bazel starts or a compile spikes does not
503 new work; a CPU that stays at the threshold for a window does. The `run` threshold (starting queued work) and `start_settle`
are unchanged. Keys (top level of the farmd config, seconds, all > 0): `reject_window` (60), `mean_window_1m` (60) and
`mean_window_5m` (300), the windows of the two means `/v1/status` reports. `/v1/status` `utilization` keeps `cpu`, `mem`,
`disk`, `io`, `max` (instantaneous) and adds `load`, `now` (the instantaneous values, with `load`), `mean_1m`, `mean_5m` (each
`cpu`, `mem`, `disk`, `io`, `load`, `max`), `windows` (`1m`, `5m`, `reject`, seconds) and `reject_mean` (the gate). `/v1/metrics`
adds `farmd_utilization_mean{signal="cpu|mem|disk|io|load|max",window="1m|5m"}` and `farmd_utilization_reject_mean`; the
`farmd_utilization{resource=}` gauges stay instantaneous. An older farmd lacks the new fields; readers fall back to `now`.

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
| Memory in use | `/proc/meminfo` MemAvailable | `sysctl hw.physmem` with the `vm.stats.vm` page counts, minus the reclaimable ZFS ARC (`kstat.zfs.misc.arcstats`) | none (reported unknown, counted 0) |
| Disk | `statvfs` on the work root | same | |
| Per-task RSS and CPU | `/proc` per process group; `wait4` rusage at exit | `kinfo_proc` through `sysctl kern.proc` (no `ps(1)`); `wait4` rusage at exit | |

Per-task limits (defaults and maximums in config; a request may only lower them): `wall_seconds` (killed on expiry),
`cpu_seconds` (`RLIMIT_CPU`), `mem_bytes` (the group's RSS is polled; exceeding it kills the group; no `RLIMIT_AS`, which
breaks JVM and mmap-heavy builds), `disk_bytes` (the work directory is measured by walking it without following links, and
`RLIMIT_FSIZE` caps a single file), `log_bytes` (output is redirected to a file; exceeding it kills the task). `rctl` on
FreeBSD, jails and cgroups on Linux are stronger and are a later option (pluggable runners, not built yet).

Garbage collection (every `gc.interval` seconds and at start): farmd removes finished task directories older than
`gc.max_age_seconds`, then oldest-first until the finished tasks' total size is below `gc.max_total_bytes`. It deletes only
what it created: the state directory carries a `.farmd-owned` marker, only direct children of `tasks/` that contain
`task.json` written by farmd are candidates, symbolic links are removed as links and never followed, and a directory
that is not a real directory under the real state path is skipped. Running and queued tasks are never collected.

## Persistence

State directory (`state_dir`, owned by the service user, mode 0700): `.farmd-owned`, `tasks/ID/{task.json,log,in/,out/,work/}`.
`task.json` is written to a temp file, fsynced and renamed (and writes are serialized per task). On start farmd reloads every
`task.json`: queued tasks stay queued in their original order. A task recorded as `running` is **re-adopted** when its recorded
pid is alive with the recorded start time (a zombie counts as dead): farmd watches it without being its parent, and the
exit-status file the task wrapper writes (`$FARMD_EXIT_FILE`) settles a task that finished while farmd was down; a task whose
process is gone with no status is marked failed (`interrupted by restart`). `shutdown_tasks` is `keep` (default: running tasks
continue and are re-adopted by the next farmd, which is what makes updates and restarts safe) or `stop` (they are terminated).

## Auth

Open by default (see [posture](#transport-and-posture)). Tokens file (JSON, mode 0600): `{"tokens": [{"name": "agent-a",
"sha256": "HEX", "scopes": ["read","submit"], "kinds": ["*"]}]}`. `farmd token create NAME --tokens-file FILE [--scopes a,b]
[--kinds x,y]` appends a record and prints the token once; `farmd token shared FILE` writes one shared admin token (mode
0600). The file is re-read when it changes, so revocation is a file edit. Comparison is constant-time. Only `/v1/health`,
`/v1/ready`, `/v1/openapi.json` and `/ui` need no token.

## Update protocol

Implemented in `system/farmd-cpp/update.cpp`. Updates are enabled by `update.install_root` (the worker template sets it to
`~/farmd`). Verification is applied **when configured** and is a plain version check otherwise, which is the posture for a
private LAN with one administrator: `update.allowed_signers` (an ssh allowed-signers file holding the pinned PUBLIC key;
`ssh-keygen -Y verify`, namespace `farmd-update@daemonarchy`, identity `update.identity`) and/or `update.pinned_digests`
(`SHA256-HEX VERSION` per line). farmd and its builders hold no private key; bundles are signed elsewhere.

A bundle is a ustar tar with `VERSION`, `farmd` and (optionally) `farmctl` at its top level; `farmd bundle OUT --version V
--farmd BIN [--farmctl BIN]` writes one, and `farmd bundle-check BUNDLE [--version V] [--pins F | --allowed-signers F --sig F]` runs the
updater's own checks (verification, hardened extraction, VERSION, the new farmd's selftest) without installing. The version a node reports is the installed update's (`install_root/current/VERSION`), else a `VERSION` file beside the executable (`farmd-deploy.py` copies one from BINDIR when present), else the version built in (`version.hpp`, now 1.7.3). Two ways in: **pull** (`update.url`, an `http://` URL or a local directory holding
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
   and `current` is replaced by renaming a temporary link over it. farmd then exits 75 and the supervisor (`farmd supervise`, run by
   rc.d and systemd; see [Boot start and supervision](#boot-start-and-supervision)) restarts it at once. The running version after that is the one in `current/VERSION`.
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

`client.hpp` (`FarmClient`) wraps the v1 API: `submit`, `get`, `list`, `cancel`, `remove`, `logs`, `status`, `capabilities`,
`call`; a `Reply` carries the status, parsed body, `Retry-After` and a transport error. `farmctl` is the command line:

    farmctl [--endpoint URL|unix:/PATH] [--token-file FILE] [--json] COMMAND
    task submit|get|list|wait|logs|cancel|rm       status       capabilities
    task run|attach (stream, Ctrl-C cancels and waits, detach key)      update status|check|push
    fleet status|serve|monitor|update|submit|attach|discover

`--endpoint` defaults to `$FARMD_ENDPOINT` or `http://127.0.0.1:7391`; the token is read from the file named by `--token-file`
or `$FARMD_TOKEN_FILE`, never from the command line. Exit codes: 0 ok, 1 error, 2 usage, 3 back-pressure, 4 unreachable,
5 not found, 6 a waited task did not succeed. The fleet registry is a JSON or Lua file (`{workers = {{name=, endpoint=,
token_file=}}}`, no secrets; template `fleet/farmd-fleet.example.lua`); configs and registries load through one sandboxed Lua
5.4 reader (no `io`, `os`, `require` or `load`, an instruction budget, `env(NAME, DEFAULT)`), and `farmd config check FILE`
prints the normalized JSON, which is how a Lua config is converted to JSON. `farmc` is the same binary under the old name.
The web pages are in [Using the farm](#using-the-farm-agent-quick-start).

## How farm.py became a client

`farm.py` keeps `targets` and `plan` (they only read the repository). Its `run` submits a worker's whole run through farmd
when that worker has a `"farmd"` endpoint in the untracked config, and falls back to the ssh path on `farmctl` exit 3 or 4;
`sync` still goes over ssh. Pulling cost-weighted shares from a queue instead of pre-splitting them is a later change.

## Fleet web UI as a LAN service

`farmd-fleet` (`system/farmd-cpp/fleet_service*.cpp`, Bazel target `//system/farmd-cpp:farmd-fleet`) is the fleet page: a micro service that
**subscribes** to the farm. It reads the dynamic registry (`~/.config/farmctl/fleet.json`, re-read when it changes) and the mesh membership
(alive members the registry lacks are added, dead ones leave), opens `GET /v1/events` on every node and keeps an in-memory model of workers
(health, utilization, running, backlog, version, ABI), tasks (queued, running, recently finished, with redacted arguments and labels) and builds. A
dropped stream is reconnected with backoff and replayed from the last sequence applied; a `stream.gap`, a restarted farmd (new `epoch`) or a
first connect takes a snapshot (`/v1/status`, `/v1/tasks`). A farmd without the stream is polled and marked `polling` on the page. It serves the
page over its own SSE (`/events`), JSON under `/api/` and Prometheus text at `/metrics`. Everything is in [the fleet page and metrics](../fleet-ui-and-metrics.md):
the views, the health words (`connecting`, `live`, `polling`, `stale`, `unreachable`), the build publish API (`POST /v1/builds/NAME`) and the flags.

It is installed as a systemd **user** service by `farmctl fleet service install-events FARMD-FLEET [REGISTRY] [--listen LAN-ADDRESS:8099] [-- ARGS]`
(`farmd-fleet.service`, `Restart=always`, lingering enabled) and announces `_farmd-fleet._tcp.local` (TXT `path=/`, `readonly`, `title`).

**Exposure, plainly.** On the LAN the page is an unauthenticated, read-only view: anyone who can reach the port sees worker names, load, versions and
the task list (kind, redacted arguments, client name, labels). It shows no endpoint, no ssh command or key path, no token file path, and nothing of a
task's environment or inputs. Task arguments, label values and errors are passed through `redact_arg` first: a value after a flag that names a
secret (`--token X`), `KEY=VALUE` with a secret-looking key, `Authorization`/`Bearer`, credentials in a URL, well-known token prefixes and long
opaque letter-and-digit strings become `***` (a heuristic, not a guarantee: do not put secrets in task arguments). There are no drain or cancel
controls unless `--controls` is given, and that is refused unless the listener is loopback and `--controls-token-file FILE` (mode 0600) holds a
token the page sends as a bearer. Publishing build progress is off unless `--allow-publish` or `--publish-token-file`. For more than a trusted LAN,
bind to one interface or put it behind an ssh tunnel; the page does not terminate TLS itself.

`farmctl fleet monitor` and `fleet serve` (the earlier page: it polled every worker and read a farm config and progress snapshot files) are
superseded by this service and are being removed; do not build on them.

## Runners

`runner` in the configuration selects how a task's process tree is confined (`runner.cpp`); `/v1/capabilities` reports it and lists
`runner-cgroup` or `runner-jail` as a feature. A runner the platform cannot provide stops farmd at start with the reason.

- `process` (default, every platform): process group, rlimits, scrubbed environment.
- `cgroup` (Linux, cgroup v2): one cgroup per task, `t-<task id>`, with `memory.max` from the task's memory limit (swap off) and
  `pids.max` (`cgroup.pids`, default 4096); the child joins it before exec; the end of the task, a cancel and the kill deadline
  write `cgroup.kill` (or kill every listed pid), so a process that left the process group does not survive; the group is removed
  with the task; a kernel OOM kill is noted in the task's error. `cgroup.root` is a directory under the cgroup2 mount and by default
  farmd's own cgroup, which needs the memory and pids controllers delegated to the service user (systemd `Delegate=yes`);
  farmd moves itself into a `farmd-main` leaf so its cgroup can pass the controllers on.
- `jail` (FreeBSD, needs root and `run_as`): one jail per task (`farmd-<task id>`) created and entered before the task drops to
  `run_as`; `jail.path` (default `/`, must contain the state directory), `jail.ip4`, `jail.ip6` (`inherit`, `disable`, `new`).
  Ending the task, cancelling it or the kill deadline removes the jail, which kills everything in it. A root daemon with `run_as`
  makes the state and tasks directories traversable (mode 0711); each task directory stays private to the task user.

## Discovery (mDNS)

A static registry works everywhere; mDNS (`mdns.cpp`, RFC 6762, IPv4, no dependencies) finds nodes on a LAN without one. A node
with `mdns: {announce: true}` joins `224.0.0.251:5353` on its interfaces, answers queries for `_farmd._tcp.local` (PTR, SRV, TXT
and A records: port, `api=v1`, `version`, `node`, `tls`), announces at start and every 60 s, and says goodbye (ttl 0) when it stops.
It needs a listen address other hosts can reach (a loopback listener is refused at start unless `mdns.addresses` is given); `name`,
`addresses`, `group` and `port` are optional. `farmctl fleet discover [--seconds S] [--json]` browses (queries from every interface,
unicast replies) and prints the nodes; `--json` prints a registry usable as `--registry`, and `fleet status|serve|update --discover`
adds the discovered nodes to (or stands in for) the registry. A `group` that is not a multicast address makes the exchange unicast,
which is how the tests run without multicast routing. mDNS is link-local: it does not cross routers; bridged VMs are on the
LAN and are reached by their URL from the registry.

## Adding a worker (direct LAN access)

Operator decision, 2026-12-27: the farm is a trusted local LAN. farmd's control port (7391) is used directly, with no extra
authentication and no ssh tunnel, so a runner is described by its farmd URL (`farmctl fleet runner add|update NAME --farmd-url
http://HOST:7391`; registration writes it as the config's `"farmd"`). What it takes to make that URL reachable depends on the host:

- **Physical machine:** nothing. farmd listens on `0.0.0.0:7391` (the `etc/farmd.worker.json` default) and the URL is `http://NAME.local:7391`
  (or its address). Never a tunnel.
- **QEMU guest on a Mac:** give the guest a second NIC bridged onto the Mac's LAN interface with a fixed MAC, and keep the user-mode NIC as
  the ssh management path (the port forward to the guest's port 22):

      sudo qemu-system-aarch64 ... \
        -netdev user,id=n0,hostfwd=tcp:127.0.0.1:PORT-:22 -device virtio-net-pci,netdev=n0 \
        -netdev vmnet-bridged,id=b0,ifname=<wired interface or en0> -device virtio-net-pci,netdev=b0,mac=52:54:00:c4:00:NN

  `vmnet-bridged` needs root, so run it as root under `nohup ... &` (a `sudoers.d` rule limited to the qemu binary, for example
  `/etc/sudoers.d/qemu-vmnet`, is enough). **Do not use `-daemonize`**: QEMU crashes with an Objective-C fork error under vmnet. The FreeBSD guest
  has `ifconfig_DEFAULT="DHCP"`, so `vtnet1` takes a lease; reserve that lease on the DHCP server by MAC so the URL is stable. The provider
  spec `fleet/runner-providers/qemu-mac-freebsd.json` carries this command (`--var mac=... --var bridge_if=...`). Nothing restarts a Mac VM
  after a Mac reboot: start it again by hand (or give it a launchd job that runs the same `sudo` command).
- **libvirt/KVM guest on a Linux host:** add a second virtio NIC on the host's LAN bridge (the one the physical NIC is enslaved to, `br0` on
  ubumeh; check with `ip -br link show type bridge` and `bridge link`), keep the NAT NIC for ssh. A new VM: `virt-install ... --network network=default
  --network bridge=br0,model=virtio` (the `libvirt-freebsd` spec does this). A running VM, hot-plugged and persistent, no reboot:
  `virsh attach-interface DOMAIN --type bridge --source br0 --model virtio --live --config`, then `ifconfig_DEFAULT="DHCP"` makes the guest take
  a lease on the new `vtnet1`. Do not touch the bridge itself or other VMs.
- **Cloud VM (EC2 and similar):** not on the LAN, so no direct URL: a supervised `ssh -L` (`etc/farmd-tunnel-direct@.service`) to `127.0.0.1:PORT`, farmd with no mesh section, no cache or store URL, tree from `git clone` of the public repository and `fanout --no-sync`; root via `doas` where there is no `sudo`. Recipe and measurements: [fleet-runners](../fleet-runners.md#a-cloud-vm-you-were-handed-stock-freebsd-on-ec2-tested-2026-12-29).
- **farmd must listen on a LAN address** (`"listen": "0.0.0.0:7391"`) and **advertise the LAN address to the mesh**. A guest with a NAT NIC first
  has the NAT address (10.0.2.15 under QEMU user networking, 192.168.122.x under libvirt) and peers then see it as dead. With `mesh.endpoint`
  unset and a wildcard `listen`, farmd now advertises the address of the interface that routes to its first mesh seed; an older farmd, or a
  worker with no seeds, needs `"mesh": {"endpoint": "http://LAN-ADDRESS:7391"}` in `farmd.json` (then restart only that farmd, when it is idle).
  Check with `farmctl --endpoint URL mesh members` from two other workers: the new node is `alive` with its LAN address.
- The monitor's cache and the S3 store are reached at their LAN addresses (`cache_url` http://10.11.100.4:9200, store http://10.11.100.4:9100);
  a bridged VM needs no relay. A guest whose farmd.json still names the old NAT relay address (`http://10.0.2.2:9100`) keeps working only while
  the host's relay unit runs; correct that address at the guest's next farmd restart, then retire the relay.

Lessons: Mac VM host names resolve over mDNS, and an unresolvable `.local` name used to drop the tunnels with it; a direct URL does not depend on that
(use the address if a name is flaky). A gossip round used to wait for its slowest call, so a NAT-hidden peer (an address that swallows SYNs) stretched
every node's heartbeat to the 75 s FreeBSD connect wait and the live ones were marked dead; the heartbeat is now its own thread and calls are bounded
(2026-12-28, [RCCA](farm-registry-rcca-20261228.md)). **Never leave a NAT address as a worker's advertised endpoint**: set `mesh.endpoint`.

**Creating a worker: the recipe, with boot start (2026-12-28).** A worker is done when all of these hold; `farmctl fleet rc-install` (or
`farmd-local-setup.sh` for a farm of one) does the first three:

1. `/usr/local/etc/rc.d/farmd` is installed (mode 555) and `/etc/rc.conf` (or `rc.conf.d/farmd`) has `farmd_enable="YES"`, `farmd_user`,
   `farmd_dir` and `farmd_config`. Check: `sysrc -n farmd_enable` prints `YES`. A worker without it does not come back after a reboot.
2. The service runs `farmd supervise` (the rc.d script does), so farmd is restarted when it dies, hangs or must adapt to the host.
   Check: `ps -axo pid,command | grep 'farmd supervise'`, and the supervisor's lines in `$farmd_dir/farmd.log` (`farmd-supervise: started pid N`).
3. The config has `"listen": "0.0.0.0:7391"`, `"shutdown_tasks": "keep"` (a restart keeps the tasks) and, for a guest behind NAT, an explicit
   `mesh.endpoint` with the LAN address. The `supervisor` section (all keys optional) is in the template (`etc/farmd.worker.json`).
4. A VM guest also needs its host to start it after the host reboots (a Mac: a launchd job that runs the qemu `sudo` command; libvirt:
   `virsh autostart DOMAIN`). Nothing in farmd can do that; see the worker table.
5. `farmctl --endpoint http://OTHER:7391 mesh members` lists the new worker `alive` with its LAN address. It needs no edit of any registry
   file: a controller finds it through the mesh of any seed ([The fleet registry](#the-fleet-registry)).

## The fleet registry

The client-side registry is the file `~/.config/farmctl/fleet.json` (#1298): consumers such as `farmd-fleet` re-read it when it changes, so a worker that joins, leaves or moves appears without a restart. The first version of
the seeds-and-overrides registry (union of the seeds' mesh views, endpoint fallback, `pin`, `discover: false`) written for the
[RCCA](farm-registry-rcca-20261228.md) was not carried onto `main` when its branch was merged (2026-12-29): it overlapped #1298 and its client
test was dropped with it. What did land is the worker side of that change: the mesh fixes in [farm-mesh.md](farm-mesh.md) and the supervisor
below. Membership as seen by a controller is `GET /v1/mesh/members` of any node.

## Boot start and supervision

(2026-12-28; [RCCA](farm-registry-rcca-20261228.md).) farmd must run whenever the host runs. The service is `farmd supervise --config CFG --
farmd-run ROOT CFG` (`supervisor.hpp`), started by rc.d through `daemon -r` (which only restarts the supervisor itself) and by systemd
(`Restart=always`). The supervisor restarts farmd:

| When | How | Limits |
|---|---|---|
| it exits or crashes | at once; with a delay doubling from 1 s to 60 s while it keeps dying within 30 s of its start; exit 75 (update) restarts at once | the backoff |
| it hangs: HTTP gives no answer for `hang_after` (120 s), or the mesh heartbeat does not advance for that long | SIGTERM, then SIGKILL after `term_grace` (20 s): a farmd wedged in its own shutdown is killed, not waited for | no verdict in the first `start_grace` (60 s); a probe waits `probe_timeout` (10 s), so a loaded host that answers slowly is not a hang; consecutive hangs with no healthy answer between them wait 4, 8, 16 ... up to 60 s before the restart, so a stalled disk does not make a loop |
| its config file is replaced, the network addresses change, or free disk space returns after it had fallen below `disk_low_pct` (3 %) and is back above `disk_ok_pct` (8 %) | the same, once the change has held for `debounce` (15 s) | at most `max_triggered` (4) per `restart_window` (1 h); held back while farmd would stop tasks it runs (only with `shutdown_tasks: "stop"`) |

Only the child is signalled, never its process group: tasks have their own groups and, with `shutdown_tasks: "keep"` (the worker default), farmd
re-adopts them by pid and start time after any restart, so a supervisor restart does not kill a build. farmd itself exits `shutdown_deadline`
(30 s) after it is asked to stop even if its shutdown hangs. Network changes are found by polling `getifaddrs` every `probe_interval` (5 s), not by a
routing socket or netlink: one portable code path that a fake clock can test, and 5 s of latency is nothing against a 15 s debounce. Every decision is
logged to `farmd.log` as `farmd-supervise: ...`. Tested by `supervisor_test` (fake clock and child: crash loop, hang simulator, triggers, rate
limit) and `supervisor_e2e_test` (a real farmd that is killed, stopped with SIGSTOP and re-configured).

Worker table, 2026-12-27 (addresses are DHCP leases reserved by MAC; names from the farm config):

| Worker | Kind | Control URL | MAC | Host | Started by | Restarted by |
|---|---|---|---|---|---|---|
| amd64-msibsd | physical | http://msibsd.local:7391 | n/a | n/a | rc.d `farmd` | boot |
| amd64-freebsd | physical | http://freebsd.local:7391 | n/a | n/a | rc.d `farmd` | boot |
| amd64-macdaemon | physical (down) | http://macdaemon.local:7391 | n/a | n/a | rc.d `farmd` | boot (host is down; name does not resolve) |
| arm64-cxw | QEMU guest, vmnet-bridged | http://10.11.100.96:7391 | 52:54:00:c4:00:01 | CXWWHGGJX0.local (Mac) | `sudo qemu-system-aarch64` under nohup, ssh forward 33394 | nothing after a Mac reboot; guest rc.d `farmd` after a guest boot |
| arm64-lyf | QEMU guest, vmnet-bridged | http://10.11.100.102:7391 | 52:54:00:c4:00:02 | LYF66Q362M.local (Mac), forward 33395 | same | same |
| arm64-yowza | QEMU guest, vmnet-bridged | http://10.11.100.104:7391 | 52:54:00:c4:00:03 | yowza.local (Mac), forward 33396 | same | same |
| amd64-ubumeh-1 | libvirt guest (NAT only until bridged) | tunnel 127.0.0.1:28398 (fallback); 192.168.122.101 behind ubumeh.local | 52:54:00:fa:12:01 (NAT NIC) | ubumeh.local, libvirt `default` network, bridge `br0` available | libvirt | libvirt autostart not set up by this recipe |

## Service files

- FreeBSD: `system/farmd-cpp/etc/rc.d/farmd` (rc.conf: `farmd_enable`, `farmd_user`, `farmd_dir`, `farmd_config`), runs
  `farmd supervise` (which runs `farmd-run`) under `daemon(8) -r`; installed by `farmctl fleet rc-install` with `sudo -n`.
- Linux: `system/farmd-cpp/etc/farmd.service` (`farmd supervise` under `Restart=always`, `SuccessExitStatus=75`, `KillMode=control-group`, hardening).
- `etc/farmd-run` is the fixed launcher (rollback logic, see the update protocol); `etc/farmd.worker.json` is the per-worker
  template (disk-only back-pressure metric so other agents' CPU load does not reject work; `bazel` and `sh` kinds).

## Build and test

No make. `system/farmd-cpp/BUILD.bazel` has `farmd_core`, `farmd`, `farmctl` and one `cc_test` per area: `scheduler_test`,
`farm_test`, `api_test`, `config_file_test`, `tls_test`, `runner_test`, `mdns_test`, `fleet_ui_test`, `farmctl_test`, `ui_test`, `monitor_test`, `update_test`, `integration_test` and
`rollout_test` (the last four start real processes on loopback and are tagged `no-sandbox`). `bazel test //system/farmd-cpp:all`
on Linux and `bazel test --config=freebsd //system/farmd-cpp:all` on FreeBSD. Lua comes from `//pkgs/lang/lua:lua54_a`.

## Language decision (2026-12-21)

Operator policy: daemonarchy's built-in software is C or C++ (Lua 5.4 where dynamic behavior is needed, and as the
configuration language). farmd was first written in Python as a behavioral reference; that tree has been removed now that the
C++ implementation covers the same scenarios (scheduling, back-pressure, limits, restart re-adoption, GC, leases, drain,
auth, update with rollback, the client and the pages).

## Open design questions

- Results: artifacts are served through the API; an optional shared-store URL (`artifact_base_url`) is only a link.

## The fleet operations are C++ (operator, 2026-12-24; was: Python, 2026-12-23)

Python is not a base build-time or runtime requirement, so the operations run from the controlling host are `farmctl` subcommands in C++
(`system/farmd-cpp/fleet_ops.cpp`, `safe_reboot.cpp`, `cache_tools.cpp`): `fleet deploy` (the restart commands detach their standard streams),
`fleet tune`, `fleet rc-install`, `fleet monitor`, `fleet service`, `cache relay`, `cache serve` and `safe-reboot`, with the C++ tests
`fleet_ops_test`, `safe_reboot_test` and `cache_tools_test`. Every ssh call is a fork/exec with an argument vector, the remote command being its last argument; the
earlier `farmd-*.py`, `cache-relay.py`, `bazel-cache-server.py` and `safe-reboot.py` were removed in the same change. The build farm drivers `farm.py`, `fanout.py` and `o13y-scrape.py` are now `farmctl farm`, `farmctl fanout` and `farmctl scrape`, and `fleetlib.py` was removed (an index is in
[fleet scripts](fleet-scripts.md)). Commands that run on a worker over ssh stay small shell one-liners, because the worker's own shell is what is there. `farmd` and
`farmctl` stay C++, and `etc/rc.d/farmd` stays a shell script because `rc.subr` requires it.
