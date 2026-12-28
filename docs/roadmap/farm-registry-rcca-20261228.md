# RCCA: the fleet registry went stale and never refreshed (2026-12-28)

**Status:** corrective code in this change (`review/farm-registry-supervisor`); nothing deployed yet. Times are Pacific. "Observed" means I measured
it on 2026-12-28 between 09:48 and 10:30 from the coordinator; "read" means it follows from the code at `main` 50eaa632ed; "not verified" says so.

## 1. What happened

1. `farmctl fleet status` on the coordinator showed one worker, or the wrong ones, as `UNREACHABLE`: its registry
   (`~/.config/farmctl/fleet.lua`, plus `fleet-all.lua`) named tunnel endpoints (`127.0.0.1:17499`, `127.0.0.1:2839x`) that PR #1223 retired on
   2026-12-27 20:39.
2. Asked a worker for its own view, `GET /v1/mesh/members` on msibsd showed macdaemon, freebsd.local, cxw, lyf and yowza `dead` (and `suspect`)
   while every one of them answered HTTP.
3. Workers that were rebooted (msibsd, macdaemon, per the operator) came back and were not noticed for a long time by anyone: not by the registry, not
   by the mesh.
4. A farmd on macdaemon stopped working on SIGTERM (mesh stopped, HTTP still up) and had to be killed by hand; nothing restarts a hung farmd.
5. `ubumeh-1` flapped (tunnel to it, 154 `CLOSE_WAIT` sockets under host I/O starvation).

## 2. Evidence

**Registry files** (`ls -l --time-style=full-iso ~/.config/farmctl`): `fleet.lua` written 2026-12-22 11:23, one worker (`amd64-freebsd`,
`127.0.0.1:17499`), comment "perf-analysis registry"; `fleet-all.lua` 2026-12-22 13:30, tunnel ports. Neither was touched in the six days after.
Read: `farmctl` looks for `fleet.lua` first and `fleet.json` second and stops at the first that exists (`farmctl.cpp`, the default-registry loop), so a stale
hand-written `fleet.lua` silently shadows the `fleet.json` that `fleet runner` and `fleet join` write; `Fleet::load` reads the file once and the
worker list is then a `std::vector` nothing changes. `~/.config/farmd-fleet/` holds 38 more hand-maintained files (13 are `.bak-tunnel-20261227`
copies) of farm configs whose workers still carry `ssh -J ... -p 3339x` jump lines for paths that are gone.

**Heartbeat rate.** Each node's own `hb` counter in `/v1/mesh/members`, divided by the seconds since its incarnation (`inc`, the start time in ms):

| Node | farmd | started (inc) | hb | seconds per heartbeat |
|---|---|---|---|---|
| arm64-cxw | 1.7.21 | 12-27 20:40:43 | 510 | 93 |
| arm64-lyf | 1.7.21 | 12-27 20:41:53 | 501 | 94 |
| arm64-yowza (its clock) | 1.7.21 | 12-27 20:42:15 | 181 | 97 |
| amd64-msibsd | 1.7.20 | 12-27 20:45:30 | 500 | 94 |
| amd64-macdaemon | | 12-28 00:19:30 | 380 | 90 |
| amd64-freebsd | 1.7.21 | 12-27 13:25:58 | 836 | 88 |
| amd64-ubumeh-1 | 1.7.21 | 12-25 09:45:41 | 28624 | 9 |

The configured `interval` is 1 s. A peer is `suspect` after 5 s and `dead` after 15 s without a heartbeat advance. A node that beats every ~94 s is
`dead` in every other node's view for about 84 % of the time and `alive` only for the seconds after a heartbeat lands. Three samples of the same
view, 4 s apart, on cxw: msibsd `age` 12 (suspect), 16 (dead), 2 (alive); lyf 12, 16, 20 (dead).

**Why ~94 s.** Read: `Mesh::tick()` started one thread per known member and **joined all of them** before it came round again, and `hb++` was the
first line of the tick. `ubumeh-1` advertises `http://192.168.122.101:7391` (its libvirt NAT address; `/v1/mesh/members`), so every other node
gossips to an address its network does not route. Observed on cxw: `nc -z -w 100 192.168.122.101 7391` fails after **75 s exactly**
(`net.inet.tcp.keepinit` 75000); a TCP socket to it sits in `SYN_SENT` in freebsd.local's farmd right now (`sockstat`, fd 18). On FreeBSD
`SO_SNDTIMEO` does not bound `connect()`, so the whole round waits out the SYN retransmits: ~75 s plus the bounded calls (`probe_timeout` 1 s) is the
~93 s measured. PR #1223 (merged 2026-12-27 20:39:58) added `connect_within`, which bounds it, **but no running worker behaves as if it had that code**: the
heartbeat periods above are still 88 to 97 s, which a bounded connect would make impossible, and the binaries predate the merge (cxw's `~/farmd/bin` is
dated Dec 25; the workers report farmd 1.7.20 and 1.7.21; the 20:40-20:45 restarts started those). `ubumeh-1`'s 9 s
is a different, smaller stall of the same kind (not diagnosed further).

**Slow answers on a loaded host.** freebsd.local at load average 24 answered `GET /v1/status` in 1.26 s, 1.90 s and 2.94 s (time to first byte, three
requests in a row, from the coordinator). The gossip call timeout was 1 s (`MeshOptions::probe_timeout`, not configurable) and `Fleet::snapshot` used 3 s for
a request that is made up of five to six calls: a worker that is busy but fine is judged failed.

**How each worker starts and is restarted** (`ssh` read-only, 10:00):

| Worker | Reachable for inspection | Boot start | Supervision | Notes |
|---|---|---|---|---|
| amd64-freebsd (freebsd.local) | ssh | `farmd_enable="YES"`, rc.d `farmd`, up 20:25 at 09:50 | `daemon -r -R 2` around `farmd-run` (pid 611): restarts only if farmd exits | 3 running `bazel` tasks, load 13 to 24 |
| arm64-cxw, lyf, yowza | ssh (key `daemonarchy-worker`) | same | same | each running other agents' `bazel` jobs: not idle |
| amd64-ubumeh-1 | farmd only (tunnel flaps); FreeBSD amd64 guest per its capabilities | not verified | not verified | advertises the libvirt NAT address |
| amd64-msibsd | not verified: the key is refused, a farm task got `503 overloaded` | not verified | not verified | answers HTTP slowly or not at all |
| amd64-macdaemon | not verified: no answer on three attempts (connect succeeds, no reply, 4 s) | not verified | per the operator: hard kill and a wrapper restart | |

**Clocks.** yowza's wall clock was **29,829 s (8 h 17 min) behind** real time (`date +%s` 1798450414 against 1798480243 read back to back) with `ntpd`
running and `ntpd_sync_on_start=YES`; why it does not step is not determined. cxw is in step. The mesh incarnation is the wall clock in ms.

**A farmd that is up and blocked: cause found (11:10, read-only ssh to msibsd and macdaemon).** On both, `GET /v1/health` answers in 0.25 ms and
`/v1/status`, `/v1/capabilities` hung for more than 20 s (msibsd: still 6 s timeouts at 11:10). `procstat -kk` of msibsd's farmd shows threads inside
`sys_fstatat` / `vfs_lookup` (a stat walk) and others in `kern_connectat` (gossip to a blackholed address); no disk stall (`gstat` 2 % busy, pool healthy).
The walk is `Farm::state_size()` -> `tree_size(tasks_dir_)`, which ran **synchronously inside the status handler under `state_mu_`** every 60 s;
msibsd's task store has 1,049,641 files (12 GB: task `work/` trees), and with a cold build and Chromium on the disk the walk takes longer than any client
timeout, so every status and capabilities request queues behind it. macdaemon, freshly rebooted (up 3 min) with a small store, answered `/v1/status` in
0.7 s: the same defect, not yet bitten. `/v1/health` and the mesh never touch it, so neither the mesh heartbeat nor `daemon -r` sees it. Fixed in this
change: the walk runs in a background thread and the handler returns the last figure (only the first call waits, at most 2 s). The supervisor probe reads
`/v1/status` for the same reason `/v1/health` is no liveness probe. Not tested by a unit test (a slow walk cannot be simulated cheaply); `farm_test`
passes (35 of 35, local).

**SIGTERM wedge.** Not reproduced. I checked the one candidate I could find in the code, the checkpoint writer retrying a failed
put forever when the object store is down, and it is not a cause: the original code already drops the queue when stopping (a regression test,
`stopping_the_mesh_returns_while_the_object_store_is_down`, now guards it). The remaining unbounded waits at shutdown are in `Farm::shutdown`
(`loop_.join()`, `active_waiters_`: `Farm`'s destructor joins the new store-walk thread, bounded by `shutdown_deadline`) and `Mesh::stop` (supervisor-thread joins); a thread blocked in a disk call on a host that was rebooted for
instability would do it. Without a stack from the wedged process this stays a hypothesis. The corrective actions do not depend on it.

**Mesh state at 09:49:45** (msibsd's own view): msibsd alive, `ubumeh-1` alive, freebsd suspect, lyf suspect, macdaemon, cxw, yowza dead. Every
other node's view was different. At no point did any registry record any of this.

## 3. Timeline

| When | Event |
|---|---|
| 12-22 11:23, 13:30 | `fleet.lua`, `fleet-all.lua` written with tunnel endpoints (last edit) |
| 12-25 09:45 | `ubumeh-1` farmd starts; since then it advertises `192.168.122.101` |
| 12-25 10:11 | farmd 1.7.21 installed on cxw (`~/farmd/bin`) |
| 12-27 13:25 | freebsd.local farmd starts |
| 12-27 19:29-19:32 | the arm guests boot after the Mac reboot (nothing started them; started by hand) |
| 12-27 20:39:58 | #1223: direct LAN URLs, tunnels retired, `connect_within` added |
| 12-27 20:40-20:45 | farmd restarts on cxw, lyf, yowza, msibsd with the binaries that predate #1223 |
| 12-28 00:19 | macdaemon farmd restarted by hand (the SIGTERM wedge) |
| 12-28 09:48 | the registry replaced by `fleet.json` with direct URLs (old files kept as `*.stale-20261228`) |
| 12-28 09:49-10:30 | measurements above |

## 4. Root causes, ranked

1. **The registry is a static hand-edited list, read once, that nothing reconciles with the fleet.** Not even a detection of its age. Every
   change of the real fleet (tunnel retirement, a reboot onto another lease, a name that mDNS drops, a worker added, a worker removed) needed a person
   to remember to edit a file on the coordinator. This is the cause of the incident as reported (class 1). It is also why a rebooted worker is
   "not noticed": nothing looks for it. Contributing: two default file names with first-match precedence that favours the older format; no staleness
   signal; 38 further hand-kept farm configs.
2. **The mesh heartbeat shared a thread with blocking I/O.** One peer whose address swallows SYNs (a NAT address advertised by `ubumeh-1`) made every
   node's heartbeat 94 s apart against a 15 s death threshold, so every node was dead in every other node's view most of the time: the mesh was
   unusable as a source of truth, and the transient case (a worker that reboots and returns) is indistinguishable from the permanent one. Dead was
   not terminal (the node went alive again whenever a heartbeat landed); the failure detector was starved by the code that feeds it. The fix existed
   (#1223) and was merged but not deployed: nothing links a merge to the binaries that run, and nothing measures the heartbeat period.
3. **Timeouts assumed an idle host.** A 1 s gossip timeout and a 3 s fleet-status timeout turn a loaded but healthy worker (1 to 3 s per answer) into a
   failed one, in both the mesh and the client. This is the same class of error as 2: "dead" derived from a latency, not from an answer.
4. **Nothing supervises farmd beyond "restart when it exits".** `daemon -r` cannot see a hung process, a process that is wedged in its own shutdown,
   or a host that changed under it (address, config, disk). A hung farmd stays hung until a person kills it; a farmd started with an old address keeps
   advertising it. (This is why the SIGTERM wedge on macdaemon needed a hand kill.)
5. **Guest lifecycle is nobody's job.** Nothing restarts a Mac QEMU guest after a Mac reboot, and libvirt autostart is not set for `ubumeh-1`. Out of
   farmd's reach; it needs launchd and `virsh autostart` (action 9).

Contributing causes:

- The incarnation is the wall clock and `hb` restarts at 0, so a node that comes back with a clock behind its last run is ignored by every peer that holds
  the larger old incarnation (read: `merge_members_locked` takes only `inc >`, or `inc ==` and `hb >`). yowza's clock is 8 h behind and drifting.
- Members were never removed, so a renamed or retired node stayed in every table as `dead` for ever.
- A node that learns of a member only by hearsay took it for alive for `suspect_after` seconds, whatever its sender knew.
- The mesh endpoint a NAT guest advertises is not checked for reachability from anywhere.
- `farmctl fleet status` printed the registry's verdict only: it did not show what the mesh said, or where a worker had last answered.

## 5. What detection was missing

- A comparison of the registry with the mesh (a worker the mesh has and the registry lacks; an endpoint the registry has that does not answer).
- A liveness probe that exercises farmd's core (`/v1/status`), not just its accept loop (`/v1/health`).
- A heartbeat-period metric with an alert: `farmd_mesh_*` had no number that would have shown 94 s against 1 s.
- Any signal that a merged fix is running: `farmd_version` is the only thing a worker reports and it is a release number, not a commit.
- Any record of why farmd restarted or that it was hung: the supervisor now logs every decision, and the worker's own `farmd_mesh_refuted_total`
  and `farmd_mesh_forgotten_total` count the incarnation and pruning events.
- A clock-skew check (yowza ran 8 h behind unnoticed).

## 6. Corrective actions (this change) and preventive actions

| # | Action | Where | Test |
|---|---|---|---|
| 1 | **The registry is seeds and overrides.** Membership is the union of every reachable seed's mesh view; each worker is reached at the first of (registry endpoint, last-good endpoint, mesh endpoint) that answers HTTP; refreshed every 15 s, when the file's mtime changes, and at once on a failed request; a worker known only from the mesh is dropped after `forget_after` (1 h) of silence while the mesh calls it dead; registry entries are never dropped; `pin` and `discover: false` keep the old behaviour. `workers()` returns a copy: long-running `fleet serve` and the job supervisor see changes without a restart | `fleet.cpp`, `fleet.hpp`, `fleet_job.cpp` | `fleet_registry_test` (8 cases: join from one seed, moved worker, dead-in-gossip but answering, ghost and forget, reboot and return, hot add and remove of the file, pin and `discover: false`, file keys) |
| 2 | **A worker that answers HTTP is never stuck dead.** Dead members are still probed (`dead_probe`, 5 s); the first answer makes them alive. Direct probing in the client ignores gossip state | `mesh.cpp`, `fleet.cpp` | `mesh_test`: `a_peer_that_looks_dead_is_probed_and_alive_the_moment_it_answers`; `fleet_registry_test` |
| 3 | **The heartbeat is its own thread.** Gossip calls run in the background, one in flight per peer, bounded by `probe_timeout`; only a job owner that looks dead is waited for (so a healed partition does not steal a job); a blackholed peer no longer delays anyone | `mesh.cpp` | `a_peer_that_never_answers_does_not_stall_the_heartbeat` (a silent port, 2 s per call, heartbeat still every 0.1 s); the job-takeover tests still pass |
| 4 | **Re-join after reboot or an address change.** A node outbids a newer incarnation of itself (SWIM refutation); the incarnation is persisted and never goes back across a restart; a new endpoint is accepted with the new incarnation; hearsay carries an age; members dead for `forget_after` (6 h; seeds excepted) are dropped and a tombstone ignores their old news while a new incarnation is taken back | `mesh.cpp` | `a_node_whose_peers_hold_a_newer_incarnation_of_it_outbids_it`, `the_incarnation_never_goes_back_across_a_restart_even_when_the_clock_does`, `a_long_dead_peer_is_forgotten_and_a_new_incarnation_of_it_is_taken_back` |
| 5 | **Timeouts for a loaded host.** `probe_timeout` 1 s to 3 s and configurable; `fleet status` 3 s to 5 s; job placement 2 s to 5 s | `mesh.hpp`, `config.cpp`, `fleet.hpp`, `fleet_job.cpp` | the same suites |
| 6 | **The supervisor.** `farmd supervise`: restart on exit (backoff), on a hang (HTTP silent or mesh heartbeat stuck for 120 s: SIGTERM, SIGKILL after 20 s), on a config, network or disk-space change (debounced, at most 4 per hour, held back if tasks would be killed); only the child is signalled so kept tasks survive. rc.d, the systemd units and the hand-start (`fleet deploy`) run it; farmd exits by itself 30 s after SIGTERM if its shutdown hangs | `supervisor.{hpp,cpp}`, `rc.d/farmd`, `*.service`, `fleet_ops.cpp`, `main.cpp` | `supervisor_test` (20 cases on a fake clock and child, and one with a real child), `supervisor_e2e_test` (a real farmd killed, SIGSTOPped, re-configured), `local_setup_test` (the units) |
| 7 | **Boot start is part of the worker recipe** and is checkable (`sysrc -n farmd_enable`, `ps`) | `docs/roadmap/farm-service.md` | |
| 8 | `farmctl` names the registry it ignores when both default files exist and uses the newer | `farmctl.cpp` | |

Deliberately not done: a routing socket or netlink watcher (the supervisor polls `getifaddrs` every 5 s: one portable path, testable on a fake clock, and
5 s is nothing against the 15 s debounce); restarting farmd for *any* config change on a host that runs `shutdown_tasks: "stop"` with tasks running
(held back until it is idle); touching the live fleet (nothing was restarted for this change).

Preventive actions still open (owners to be named by the operator):

9. Start the guests at host boot: a launchd job per Mac guest running the documented `sudo qemu-system-aarch64 ...` command; `virsh autostart` for `ubumeh-1`.
10. Bridge `ubumeh-1` and set `mesh.endpoint` to its LAN address; until then its advertised NAT address is the standing cause of cause 2 for every node still on an old farmd.
11. Roll out a farmd with this change to every worker (section 7), the order and risks being the operator's call.
12. Put the commit in `farmd_version` (or a `build` field in `/v1/capabilities`) and have `fleet status` flag a worker that runs an older build than the coordinator's `farmctl`.
13. Fix the clock on yowza (`ntpd -g` or a step at boot) and add a skew check (a worker reporting `now` in `/v1/status`, `fleet status` flagging more than 60 s).
14. Export the heartbeat period and the time since the last answer from each peer as metrics and alert when the period exceeds 3 x `interval`.
15. Retire the stale hand-kept configs in `~/.config/farmd-fleet/` (the `.bak-tunnel-20261227` files, the ssh `-J` lines) or generate them from the mesh.

## 7. Roll-out (for the operator to approve; nothing below has been done)

Per worker, one at a time, when the worker has no `farmd` task that must not be disturbed (with `shutdown_tasks: "keep"`, which every worker has, running
tasks survive a farmd restart; the point is to avoid doing it while a release job is being watched):

1. Build `farmd` and `farmctl` for the worker's ABI on the farm (a Bazel task on that worker's own ABI; do not build on msibsd beyond 26 GiB).
2. `farmctl fleet update` (the in-place updater, which installs when the node is idle, verifies, and keeps the previous release) is the least invasive way
   to get the new farmd onto a worker; the **supervisor** itself only starts with the service, so a second step is needed:
3. `sudo service farmd restart` after `farmctl fleet rc-install` re-installs the rc.d script (`farmd_enable` stays). This stops the old `daemon -r` and its
   farmd (SIGTERM; tasks are kept) and starts `daemon -r` + `farmd supervise` + farmd. Downtime of the control port is a few seconds; kept tasks are
   re-adopted by pid and start time; the mesh sees an incarnation bump.
4. Verify: `farmctl --endpoint URL status`; `ps` shows `farmd supervise`; `$farmd_dir/farmd.log` has `farmd-supervise: started pid N`; the worker is
   `alive` in two other workers' `mesh members`; its heartbeat is about 1 s (`hb` rising by about 1 per second).
5. Rollback: `farmd-run` rolls a never-healthy version back by itself; to go back to the old rc script, `fleet rc-install --etc` of the previous tree and
   `service farmd restart`.

Order and risk: freebsd.local first or a worker with the lightest load (the three arm guests and freebsd.local had running `bazel` tasks on 12-28 and
are kept across a restart; all four had load above 10), `ubumeh-1` last (its farmd is wedge-prone and flaps), msibsd and macdaemon only after the
operator says so (they run the release tasks). Risks: (a) the supervisor's hang verdict could restart a farmd that is merely very slow: it needs
120 s without any answer to a 10 s probe, outside the first 60 s of a start, and a restart keeps the tasks; (b) a config or address change restarts
farmd at most 4 times an hour; (c) a worker started by hand, not by rc.d, must be moved to the service first (`fleet rc-install`); (d) until the
new farmd is on every worker, the registry client already copes (it probes endpoints directly), but the mesh heartbeat stays at ~94 s on workers
that still run the old code, so their `dead` flags in each other's views will persist until they are updated.
