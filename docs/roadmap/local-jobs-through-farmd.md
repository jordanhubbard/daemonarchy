# Local build, package and install requests as farmd jobs

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals BUILD-002 and NIX-001 (the make and pkg shims)
- **Completion / archival evidence:** `task run`, `task attach`, cancel-and-wait and the detach key are built and tested (`system/farmd-cpp/attach_test.cpp`, merged with the pull request that added this page). Not done: the default single-node start on every host (gaps 1 and 2), the shims themselves (gap 3) and the installer using it (gap 4).
- **Method:** reading `farm.cpp`, `farmctl.cpp`, `client.hpp` and `etc/` of `system/farmd-cpp` at origin/main on 2026-12-23, then building the missing client pieces.

## Directive (operator, 2026-12-23)

Every 1.7 host is a farmd worker out of the box: a farm of one that can join other farms at any time. A local build, package or
install request, including an install on the host itself, always becomes an asynchronous farmd job. The `make` and `pkg` shims
submit the job, then block and stream its output from farmd as if the command had run interactively. Ctrl-C sends an immediate cancel
request, waits until farmd has processed it, then exits. A separate detach key disconnects while the job keeps running, and the
user can reattach later.

## What exists (before this change)

| Need | State |
| --- | --- |
| Submit | Done: `task submit`, `fleet submit`, idempotency keys, labels, priority. |
| Persisted job output | Done: every task has `tasks/ID/log` under the state directory; `GET /v1/tasks/ID/logs?offset=` reads it at any time, also after the task finished and after a farmd restart (running tasks are re-adopted). |
| Cancel | Done server side: `POST /v1/tasks/ID/cancel`. A queued task is cancelled at once; a running task is signalled and settles a moment later, so "cancelled" is observed by polling `GET /v1/tasks/ID`. |
| Follow output | Partly: `task logs -f` followed output but had no cancel, no detach, no replay-then-follow contract, and polled for ever on a vanished node. |
| Attach, detach, reattach | Missing. |
| Default single-node start | Missing: `etc/farmd.service`, `etc/farmd-run` and `etc/rc.d/farmd` exist, but nothing installs and enables them on a 1.7 host; deployment is `scripts/fleet/farmd-deploy.py` for workers by hand. |

## Design

**One job, one id, one log.** The shim submits `kind` + arguments (label `origin=shim`, optionally an idempotency key derived from
the command line and tree so a repeated command rejoins the running job), prints the task id on stderr, and attaches. stdout carries
only the job's output; the final status line goes to stderr, so `make` output can be piped.

**Attach** (`farmctl task attach ID`, `task run KIND ARG...`, `task submit --attach`, `fleet attach ID [--worker NAME]`,
`fleet submit --attach`): replay the whole persisted log from offset 0, then follow it until the task is terminal, then drain the
tail and exit with the job's outcome: 0 succeeded, 6 failed or cancelled by someone else. An unreachable node is retried for
about three seconds (a restarting farmd does not end the job). Output is the same on a second attach, from another terminal, or after
the job finished.

**Cancel and wait.** SIGINT (Ctrl-C) or SIGTERM sends `POST .../cancel` immediately, then polls until farmd reports a terminal state
(`--cancel-timeout`, default 60 s; a second Ctrl-C changes nothing), drains the log, and exits **130** when the job is cancelled.
If the job finished on its own in the meantime, the normal exit code is used. Exit 1 if farmd has not settled it in time.

**Detach.** The detach key (default Ctrl-], `--detach-key ^X`, `none` disables) is read from the terminal in non-canonical mode with
ISIG left on, so Ctrl-C still interrupts. SIGHUP (terminal closed) also detaches. Detach prints the reattach command and exits **7**; the
job is untouched. `task attach ID` rejoins. Exit codes now: 0 ok, 1 error, 2 usage, 3 back-pressure, 4 unreachable, 5 not found,
6 task did not succeed, 7 detached, 130 cancelled by interrupt.

**Local node.** The shim uses a unix socket (`unix:/run/farmd/farmd.sock`, mode 0600 or a group) so it needs no token, port or
network. A farm of one is the default config (`etc/farmd.worker.json` shape): one node, `max_running` = CPUs, loopback TCP and the
socket, no auth. Joining a farm is then a registry entry on a controller, or `fleet discover` (mDNS), with no change on the host.

**The pkg shim.** `daemonarchy-pkg` (and `pkg`) changes the running system only as a `dinst-pkg` job. `install`, `remove` and `upgrade`
read the catalog and print the plan as the user, ask (or `-y`), then submit `VERB --identity ID NAMES...` and attach; the root helper
re-plans and refuses if the identity changed. `rollback [--to N]` and `gc [--keep N]` submit `rollback N` / `gc N`. Labels `origin=pkg`,
`verb=V`. `pkg attach [ID]` rejoins (the newest `origin=pkg` job without an ID). Ctrl-C cancels and waits, `--detach-key` (Ctrl-] by
default) detaches (exit 7), farmd not running is exit 4 with a hint: there is no local fallback. `--root R` (another tree: the
installer's own, tests) and read-only verbs stay in-process. The hooks live in `main_pkg.cc`; `dnix` itself does not link farmd.


1. **Default start (built: `farmd-local-setup.sh` for rc.d and systemd, see farm-service.md; package: `//pkgs/core/farmd:farmd_nix` in the base manifest; done: the base image boots with it, receipts on aarch64 and amd64 in [farm service](farm-service.md), #1082 and #1092).** Ship farmd in the base closure and enable it on first boot: rc.d `farmd_enable=YES` on FreeBSD, the
   systemd unit on Linux guests, a generated `/etc/farmd/farmd.json` (node name from the hostname, unix socket, loopback listener).
2. **Local kinds (built: `kinds.d/{bazel,dinst-install,dinst-pkg}.json`, per-kind root; built: `run_as: "submitter"` runs ordinary kinds as the unix-socket peer).** The allowlist needs kinds for the shim verbs (`bazel`, `nix-build`, `pkg-install`, `pkg-delete`, `sh` is not
   enough: root installs need `run_as`/a privileged kind with argument patterns).
3. **Shims (make built: `//system/farmd-cpp:make`; pkg built: `daemonarchy-pkg`/`pkg`, see below; built: `pkgs/core/shims` installs the C++ `make` as `usr/bin/make` and `//:world` carries `daemonarchy-pkg` as `usr/bin/pkg`).** `make` and `pkg` become thin wrappers around `farmctl task run --endpoint unix:...`; `pkg install` on the
   host itself runs as a privileged kind so ordinary users need no sudo.
4. **Installer (built: #1061 `job` verb, #1071 interactive install as a farmd job, cancel and resume).** The installer submits its steps as jobs and attaches, so an install is detachable and survives a
   closed terminal.
5. **Interrupt semantics for kinds (open, per kind).** Cancel kills the process group; a kind that must clean up (partial
   package installs) needs a TERM grace period before KILL; set per kind.
6. **Server-side follow (not needed yet).** Polling at 200 ms is cheap on a local socket; a long-poll `logs?wait=` is only worth
   building if attach shows load on busy remote nodes.
7. **Done here:** attach, reattach by job id (also across the registry), cancel-and-wait, detach by key and SIGHUP, replay of the
   persisted log, retry through a farmd restart.
