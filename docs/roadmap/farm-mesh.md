# The farmd mesh: peers, no coordinator (design and first increment)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals BUILD-002 and CACHE-001
- **Completion / archival evidence:** `system/farmd-cpp/mesh_test.cpp` (6 scenarios on real nodes over loopback, 6 of 6 on two runs); not yet run across hosts or on FreeBSD; the Azure sink and mDNS seeding below are open; the S3 sink is in (`s3_test`, 8 of 8, and 8 of 8 `mesh_test`)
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
  is enough to join; nobody is special afterwards. `GET /v1/mesh/members`.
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

## Safety, and what it rests on

An attempt is fenced by its lease (`RetryOptions::fence` in `fleet_job.hpp`): a worker kills an attempt nobody heartbeats, so a
partitioned old owner cannot leave a second copy running. Takeover itself uses a no-objection rule, not a majority, so a two-node mesh can
still fail over. The cost is stated: if two replicas cannot see each other but both see the owner dead, both may claim; the tie breaks by
node name only when they can talk. The lease is what keeps that from running a job twice.

## Tested (`mesh_test`)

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
2. **mDNS seeding** of the mesh (seeds are configured endpoints).
3. **Peer authentication:** peers use the configured token and the existing TLS and mutual TLS; there is no per-node identity yet.
4. **`farmctl`** commands over the mesh (`mesh members`, `mesh submit`, `mesh jobs`) and the fleet page's mesh view.
5. **Remote execution (Buildbarn) membership** is still the pool controller of [remote execution](remote-execution.md); it should read the
   mesh member table rather than keep its own registry.
6. Verified on one host over loopback only: not across machines, not on FreeBSD or aarch64 FreeBSD.
