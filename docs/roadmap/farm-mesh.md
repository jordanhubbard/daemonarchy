# The farmd mesh: peers, no coordinator (design and first increment)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals BUILD-002 and CACHE-001
- **Completion / archival evidence:** `system/farmd-cpp/mesh_test.cpp` (6 scenarios on real nodes over loopback, 6 of 6 on two runs); not yet run across hosts or on FreeBSD; the Azure sink and mDNS seeding below are open; the S3 sink is in (`s3_test`, 8 of 8, and `mesh_test` 11 of 11 with mDNS seeding, metrics and `farmctl`)
- **Method:** reading `farm.cpp`, `fleet.cpp`, `fleet_job.cpp` and `mdns.cpp` on 2026-12-23 after the 03:00 reboot of the coding host killed the orchestrator; code in `mesh.hpp`, `mesh.cpp`
- **Related:** [farm service](farm-service.md), [remote execution](remote-execution.md), [build farm](build-farm.md)

## Directive (operator, 2026-12-23)

A resilient, fault-tolerant mesh of 1..n workers with one coherent view of the build and package space. No mandatory orchestrator: farmd
agents talk to each other, notice when a peer stops heartbeating, and another worker takes its jobs over. The global object store and build
cache, together with each node's own messaging and checkpointed state, provide the global view. If the cache and object store must run on
one node, that node is chosen for resilience and may be in the cloud (an AWS and Azure run is planned).

## What was wrong

Before this change farmd nodes did not know about each other. Membership was a JSON registry held by whichever client used it, mDNS only
helped a client find nodes, and the retry supervisor (`farmctl fleet submit --retries`) was a client process. The coding host dying took
the supervisors with it. The only peer-visible liveness was a task lease renewed by that client.

## What the mesh does (`mesh:` in the node config)

- **Membership by gossip.** Each node sends its member table and a heartbeat counter to every peer each `interval` (push-pull). A peer is
  `alive`, `suspect` (`suspect_after`) or `dead` (`dead_after`) by how long its counter has not advanced in this node's own view. One seed
  is enough to join; nobody is special afterwards. `GET /v1/mesh/members`. Since 2026-12-28 ([RCCA](farm-registry-rcca-20261228.md)):
  the heartbeat is a thread of its own (no gossip call, DNS lookup or slow peer can hold it back); gossip calls run in the background, one in
  flight per peer, each bounded by `probe_timeout` (default 3 s); a peer that looks dead is still probed every `dead_probe` seconds and is
  alive the moment it answers; a node that finds a peer holding a newer incarnation of it outbids that incarnation, and the incarnation is
  persisted (`state_dir/mesh/incarnation`) so it never goes back across a restart even when the clock does; gossip carries each member's age
  so a node does not take hearsay for liveness; a peer dead for `forget_after` (default 6 h; seeds excepted) is dropped and remembered by a
  tombstone, so its old news is ignored and a new incarnation of it is taken back. Clients (`farmctl fleet ...`) can use this view as the
  membership of the fleet, see [farm-service.md](farm-service.md#the-fleet-registry).
- **A replicated job ledger.** `POST /v1/mesh/jobs` on any node makes it the job's owner. The owner runs the job with the existing supervisor
  (placement, retries, attempt leases), writes the record after every attempt change and replicates it to `replicas` peers chosen by a
  hash of job and node. `GET /v1/mesh/jobs` is the merged view; any node answers it.
- **Takeover.** When the owner is dead in a replica's view, the highest-priority live replica claims the job at `epoch + 1`. A replica that
  still sees the owner alive refuses (409) and the claim is dropped. The new owner re-attaches to the attempt that is running instead of
  submitting another. The old owner steps down when it sees the higher epoch (gossip digests carry epochs).
- **Checkpoints.** Records are written to the node's state directory and, with `checkpoint_dir`, to a second directory. A new node started
  on the same checkpoint directory reads the records, finds their owner unknown, and takes the jobs over: the view survives losing every
  node that held it.
- **Object-store checkpoints (S3).** With `mesh.checkpoint` the owner of a job also writes its record to an S3-compatible server, from a
  background thread: a slow or down store never delays a job, gossip or an API call, and the newest record of each job is retried until it
  is stored. Only the owner writes. Each epoch is its own object (`jobs/KEY/EPOCH.json`), so a partitioned old owner still writing epoch
  N cannot overwrite the record a takeover wrote at N+1; a node starting reads the highest epoch of each job, and a write removes the
  epoch it supersedes. The client is path-style SigV4 and knows nothing about which S3 it talks to: point it at a self-hosted server or a cloud
  by changing the endpoint, region and key files. No server product and no vendor command line tool is part of farmd.

  ```lua
  mesh = { enabled = true,
    checkpoint = { endpoint = "https://store.example:9000",  -- required, never guessed
                   bucket = "farm-checkpoints",               -- required
                   region = "us-east-1",                      -- default; self-hosted servers accept any, a cloud needs the bucket's
                   prefix = "",                               -- optional, to share one bucket between deployments
                   access_key_file = "/etc/farmd/s3-access-key",
                   secret_key_file = "/etc/farmd/s3-secret-key" } }
  ```

  Credentials are read from those files or from `FARMD_S3_ACCESS_KEY` and `FARMD_S3_SECRET_KEY` (then `AWS_ACCESS_KEY_ID` and
  `AWS_SECRET_ACCESS_KEY`), never from the config. The bucket and a user limited to it (list on the bucket; get, put and delete on its objects) have to
  exist; creating them is meant to be data too, see [resource provisioning](resource-provisioning.md).

- **Finding peers over mDNS.** With `mesh.mdns = true` a background thread browses `_farmd._tcp` every `mesh.mdns_interval` seconds (default 10)
  and feeds what it finds into the seed list gossip already uses, so on a LAN a node needs no configured seeds; a found peer becomes a full member
  by gossip. It uses the top-level `mdns` group and port. `farmd_mesh_discovered_total` counts what it found.
- **Looking at the mesh.** `farmctl mesh members` (every peer, its state and age as this node sees it), `mesh jobs [--local]` (the merged ledger),
  `mesh job KEY`, `mesh submit [--key K] [--retries N] [--unreachable-after S] [--arch A] [--priority N] [--wall S] [--mem-mib N] [--cpus N] [--disk-mib N] [--cpu-seconds N] [--label K=V]... KIND [ARG...]` and `mesh cancel KEY`.
  The limits go into the job's spec and every attempt runs with them; a request above the node's configured maximum is refused (`exceeds_capacity`), not clamped. Without them the node's defaults apply (2 GiB, 4 GiB disk), which is too little for an unbounded `git archive` of the monorepo (the first build-queue runs, 2026-12-30).

- **Source shard holders.** With `mesh.src_dir` set to the node's shard cache (the directory `farmd`'s `POST /v1/srcsync/assemble` fills, files named by SHA-256), each round gossips
  `src: {gen, n}` for the node: how many shards it holds and a generation that moves when the set changes (the directory is rescanned only when its mtime moves). A peer that sees
  a new generation pulls `GET /v1/src/index` once (at most every 3 s per member) and keeps the digest set. `POST /v1/mesh/src {"sha":[...]}` answers `{"holders":{sha:[endpoint]}}`
  from live members only (never the asking node: its cache is read directly), and `GET /v1/src/<sha256>` serves the file. Both `/v1/src/` routes need no token: the content is
  addressed by digest and the reader verifies it, so a wrong or hostile peer costs a retry, never correctness. Metrics: `farmd_src_shards`, `farmd_src_peer_shards`,
  `farmd_src_served_total`, `farmd_src_served_bytes_total`, `farmd_src_index_pulls_total`. Used by `farmd` itself when it assembles a tree (`/v1/srcsync/assemble` asks this node's own holder table first, then any `mesh` endpoints the request names) and by `farmctl srcsync fetch --mesh` ([source distribution](farm-source-distribution.md)).

## Observability (/v1/metrics)

Live state, as opposed to counters over time, is pushed: each farmd publishes task, load, admission and membership events on `GET /v1/events` ([farm-service](farm-service.md#event-stream-get-v1events)), and the fleet web service ([fleet page and metrics](../fleet-ui-and-metrics.md)) subscribes to every node and follows the mesh membership instead of polling; the Prometheus series below are for scraping.

Prometheus text on every node, with or without the mesh. Per task kind: `farmd_task_run_seconds` and `farmd_task_wait_seconds` histograms
(buckets 1, 10, 60, 300, 900, 3600, 14400 s), `farmd_tasks_finished_total{kind,state}`, `farmd_task_cpu_seconds_total{kind,mode}`,
`farmd_tasks_by_kind{kind,state}` and `farmd_oldest_task_age_seconds{state}` (what is running or waiting now, and how long). Process-wide:
`farmd_lease_expired_total`, `farmd_tasks_adopted_total` (tasks a restart re-adopted) and `farmd_tasks_lost_total`. With the mesh:
`farmd_mesh_members{state}`, `farmd_mesh_jobs{state}`, `farmd_mesh_jobs_owned`, `farmd_mesh_jobs_replicated`, `farmd_mesh_epoch_max`, gossip,
replication, takeover and refused-claim counters, and the checkpoint queue (`..._checkpoint_pending`, `_writes_total`, `_failures_total`,
`_last_success_age_seconds`). Counters are per process, so a restart starts them at zero; tasks already on disk at start are history, not counted.
`farmctl scrape` records every worker's output (and the cache's) over time.

## Rolling updates that keep a build running

`farmctl update push BUNDLE --version V` installs when the node is idle, which on a busy farm means after the build. With `--now` (and
`fleet update --now`, one worker at a time) the release is installed at once and farmd restarts; the running tasks are re-adopted by the new
process (`shutdown_tasks=keep`, verified on FreeBSD workers: `task.adopted`, the build never stopped). It is refused on a node that would
stop its tasks. `fleet update --now` checks, node by node, that as many tasks are running after it comes back as before and stops at the first
that is not. A farmd older than the feature ignores `--now` and drains instead, so the first hop to a farm that lacks it is the idle-install path.


## Safety, and what it rests on

An attempt is fenced by its lease (`RetryOptions::fence` in `fleet_job.hpp`): a worker kills an attempt nobody heartbeats, so a
partitioned old owner cannot leave a second copy running. Takeover itself uses a no-objection rule, not a majority, so a two-node mesh can
still fail over. The cost is stated: if two replicas cannot see each other but both see the owner dead, both may claim; the tie breaks by
node name only when they can talk. The lease is what keeps that from running a job twice.

## Tested (`mesh_test`)

`a_node_announces_the_source_shards_it_holds_and_peers_find_and_fetch_them` covers shard announcement, a shard that arrives later, the 404s and a dead holder.

Nodes find each other from one seed; a partitioned node is dead in every survivor's view and alive again after healing; a job survives its
owner's host dying and runs exactly once; an owner that is alive keeps its job (epoch 1, one attempt); an owner that was only partitioned
steps down on healing and the job still runs once; a job is recovered from the checkpoint directory by a fresh node.

`s3_test` checks the SigV4 signature against both worked examples published in the AWS documentation (GET Object, GET Bucket), HMAC against
RFC 4231, put/get/list/delete with paging and awkward key characters against a server that verifies every signature, a wrong secret and a
down server as errors, the credential sources, and the epoch rule. `mesh_test` adds recovery from the S3 checkpoint alone and an
object-store outage that does not stop a job and is caught up afterwards. With `FARMD_S3_LIVE_ENDPOINT` set, `s3_test` also runs the same
requests against a real server (done once against a self-hosted server).

## Not done

1. **Azure Blob sink**, for the planned Azure run (AWS runs through the S3 sink with its endpoint; untested against AWS itself). A store that
   is down when a node starts leaves it with only its own state directory and its peers' replicas until the next restart; the node does not
   re-read the store later. The same node-choice rule for the build cache host is also open. Finished jobs are never removed from the store.
2. **Peer authentication:** peers use the configured token and the existing TLS and mutual TLS; there is no per-node identity yet.
3. **The fleet page's mesh view** is a one-column summary per worker (members up, suspect and dead, jobs owned; `ui.cpp`), not a member and job table; the command line has `farmctl mesh`.
4. **Remote execution (Buildbarn) membership** is still the pool controller of [remote execution](remote-execution.md); it should read the
   mesh member table rather than keep its own registry.
5. Verified over loopback and on three FreeBSD hosts (membership, failover with two replicas, same-epoch catch-up, restart re-adoption),
   and the rc.d script's `service farmd restart` holds the invoking session open (see [the world-build run](farm-world-build-2026-12-23.md)).
