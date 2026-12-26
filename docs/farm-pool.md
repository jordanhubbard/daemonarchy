# The shared task pool: claims, stealing and verify-before-work

Operator order (2026-12-25): workers may over-commit, but work that a worker has not started stays available to the others. It is a shared task
pool; a worker picks and enqueues a certain number of items, any item not done by its deadline is free to steal, and a worker verifies its claim
before it moves an item to work in progress.

Before this, `farmctl build` pushed chunks to the worker with the most room (placement). A worker that was slow or over-committed held its backlog
hostage while the others went idle. With `--pool` the chunks are items of a pool, and the pool, not the driver, is where the truth about every item
lives. Code: `system/farmd-cpp/pool.{hpp,cpp}` (authority, journal, HTTP face, the worker `Agent`), `pool_gate.{hpp,cpp}` (the farmd side),
`fanout.cpp` (the driver side, `Hooks::pool`). Tests: `pool_test`, `pool_fanout_test`, `scheduler_test`.

## Design

- **One authority per pool, no coordinator for the farm.** A pool is hosted by one farmd (`POST /v1/pool/ID`; `--pool-home NAME`, default the first
  worker with a farmd). The host holds one record per item and changes it only by compare-and-swap on `(owner, epoch)` under one lock, and journals
  every change to `STATE_DIR/pools/ID.jsonl`. The driver is a client of the pool like any worker; **losing the driver loses nothing**: the pool, the
  claims, and the tasks on the workers go on, and the workers' farmds verify, heartbeat and complete their items without it.
- **The mesh decides nothing here.** Gossip and mesh job takeover (docs/roadmap/farm-mesh.md) are for jobs with an owner; the pool needs a linearizable
  compare-and-swap per item, which gossip cannot give. So the pool is deliberately not gossiped: one small authority, fenced by epochs, whose journal
  can be copied to the checkpoint sink and replayed by another farmd (not done yet, see the end).
- **Time is never compared across hosts.** The authority uses its own steady clock only. A claim carries `ttl_s` and `lease_s` as durations, and each
  worker measures them on its own clock. A worker's clock may be decades off, or run at half or twice the speed, and nothing changes (the heartbeat is
  sent every `lease/3`, so a clock up to three times slow still renews in time).
- **Small items.** An item is a chunk of the release graph (what the feed makes for the free slots) and carries its working-set hint, so stealing is
  cheap and a thief can prefetch. `FedChunk::hint` flows into the item's `hint` and back out in the claim (`Claim::hint`); the other agent's
  fine-grained shards and fetch-on-demand fill it with shard digests and need nothing else from the pool.

## States of an item

```
pending --claim--> claimed(W, epoch) --begin: CAS--> running(W, epoch) --complete(ok)--> done
   ^                  |   |                              |
   |                  |   +-- steal by X: epoch+1        +-- lease not renewed for lease_ttl: back to pending (lease_losses+1)
   |                  +-- release (unstarted, given back)    complete(retryable failure): back to pending (attempts+1)
   +------------------+                                     complete(result failure): failed
```

- `epoch` increases by one at every claim or steal. A claim, a begin, a heartbeat and a result all name `(item, worker, epoch)`; the authority checks
  all three.
- `claimed` is a **soft lease**: the claimer holds it for `claim_ttl` (default 120 s). Past that, or sooner when the claimer is saturated and another
  worker is idle, any worker may steal it. The original may still start it if nobody did.
- `running` has a **heartbeat lease** (`lease_ttl`, default 60 s; farmd heartbeats every third of it). It is stolen only when the lease expires (worker
  lost), as adoption works today. After `max_lease_losses` (4) expiries, or `max_attempts` (3) retryable failures, it is `failed`.
- `done` is terminal, and the first success wins whichever epoch ran it (a build is idempotent). Later results of the item are `duplicate`.
- A `failed` item that was given up for lease or attempts (not a real build failure) is still overridden by a late success.

## Protocol (HTTP, `/v1/pool`)

| Call | Body | Answer |
|---|---|---|
| `POST /ID` | `{config?}` | status; creates the pool if it is new |
| `POST /ID/items` | `{items:[{id,kind,abi,priority,payload,hint}]}` | `{added}`; idempotent by id, so a restarted driver adds again |
| `POST /ID/claim` | `{worker,slots,running,queued,want,abis?,holding?}` | `{claims:[{item,epoch,ttl_s,payload,hint,stolen?,from?}],lease_s}` |
| `POST /ID/begin` | `{worker,item,epoch}` | `ok` (claimed to running) / `stolen` / `done` / `unknown` |
| `POST /ID/heartbeat` | `{worker,item,epoch}` | `ok` / `lost` |
| `POST /ID/complete` | `{worker,item,epoch,ok,retry?,result?}` | `accepted` / `duplicate` / `ignored` |
| `POST /ID/release` | `{worker,item,epoch}` | `ok` / `ignored` |
| `GET /ID`, `/ID/items?state=S`, `/ID/events?after=N` | | status; items; events |

**Claim.** The authority grants `min(want, slots + overcommit - held)` where `held` is its own count of the worker's claimed and running items: the
cap is not the worker's word. Order: pending items by priority then age; then, only if the worker has free slots and the backlog is empty, steals:
unstarted claims past `claim_ttl` (oldest first), then unstarted claims of a worker whose running count has reached its slots and which are at least
`min_hold` old, newest first (the tail of its queue, not its head), only into the thief's real free slots (so a steal never stacks over-commit on the
thief). `holding` lists what the claimer still holds; a claim of its own that it does not list was forgotten (a lost reply, a restart) and goes back
to the pool at once.

**Verify before work.** Before a worker moves an item from queued to running it calls `begin`. A farmd does this for every queued task that carries
pool labels (`pool.home`, `pool.id`, `pool.item`, `pool.epoch`, `pool.worker`): the scheduler asks the start gate, which sends `begin` from a
background thread (never under the farm lock) and defers the task meanwhile, so the queue behind it keeps moving. `ok` starts the task; `stolen`,
`done` or `unknown` drops it silently (state `cancelled`, error "pool claim lost"). If the authority cannot be reached the task waits: **it is never
started blind** (fail closed). Its claim will have been stolen by the time the link returns, or the verification succeeds then.

**Stealing bumps the epoch**, so the late original claimer loses the compare-and-swap at `begin` (`stolen`), its heartbeat (`lost`) and its failure
reports (`ignored`).

## Invariants and the races that are tested

1. **At most one RUNNING grant per (item, epoch).** `begin` moves `claimed` to `running` only for the owner at that exact epoch; a repeated begin of
   the same grant is idempotent and not a second grant. `Pool::max_begins_per_epoch()` is asserted to be 1 in every test and in 1500 simulated runs.
   Running copies under different epochs can overlap only while an old worker is cut off; they end at its next heartbeat (`lost`, task cancelled), so
   the overlap is bounded by the lease plus the heartbeat period.
2. **Every item completes exactly once-effective.** First success wins; the rest are `duplicate` and cancelled; a failure of a fenced epoch is ignored.
3. **No starvation.** Forgotten claims return to the pool; claims of a dead worker expire and are stolen; leases of a lost worker expire and requeue.

`pool_test` (deterministic; the races use real threads): two thieves for one expired claim (200 rounds: exactly one wins, one epoch bump); thief
against the original starting at the same instant (500 rounds: exactly one of them runs, never both, never neither); a renewed lease is never
stolen; a partition (lease expiry, thief runs, the original's heartbeat is `lost`, its late failure `ignored`, its late success a `duplicate`); the
late success of a fenced epoch winning once; bounded retries and lease losses; the over-commit cap; priority and ABI filtering; authority
(driver) restart replaying the journal (a torn last line is skipped, timers restart so nothing expires early because the authority was down, the
running item's lease and an unstarted claim survive, `done` stays done, adding again is idempotent); the HTTP face and an unreachable authority;
`Agent` dropping a stolen item at verification without starting it, and keeping a result it could not deliver until it can.

The **simulation** (`simulation_every_item_completes_exactly_once_effective_and_none_starves`, `POOL_SIM_SEEDS=N` for more seeds; default 60, 1500
run clean): 1 to 8 workers, 60 to 140 items, per worker a clock that runs at 0.5x to 2x and is offset by up to a billion seconds, speeds from 0.3x to
2.3x, some partitioned for a while, some dying for good (never all), 10% retryable failures, two items that always fail for real. Every item ends
`done` once with a winner (the failing ones `failed`), the pool always drains, nothing is started twice under one epoch, and at no time are two
executions of one item live under the epoch the authority holds. It also asserts that the run really stole, lost leases, cancelled fenced runs,
dropped stolen items at verification, and had partitions block heartbeats. A second case shows a worker 80x slower than the other no longer holds its
backlog (long claim deadline, so only the saturated-owner rule moves work), and a third that clock skew changes nothing.

The simulation found one real bug on its first run with partitions: a release lost to a partition left an item owned by a worker that had forgotten it
and, with the other workers dead, nobody could steal it. The `holding` list is the fix (`a_claim_its_claimant_does_not_report_is_forgotten_and_goes_back`).

## In the release driver

`farmctl build ... --pool [--pool-home NAME] [--pool-overcommit N] [--pool-claim-ttl S] [--pool-lease-ttl S]`. The blocking run and the background
run have a pool each (`RUN` and `RUNe`). The scheduler wavefront is unchanged: `Feed::pull` still makes chunks from READY nodes, now for the free
slots plus `overcommit` per worker (a backlog to steal from), and they enter the pool with their rank as the priority; a completion marks the node
BUILT and releases its dependents as before. Per round the driver, for each worker, claims up to slots + over-commit and submits the claims as farmd
tasks labelled with them; a claim stolen from another worker cancels that worker's task; a chunk the pool reports done elsewhere is cancelled here;
`pool_requeue` (a lost lease) cancels, reaps the Bazel base and puts the chunk back. A worker that does not answer is not requeued by the driver: the
pool's deadlines decide. Infrastructure retries use `complete(retry)`, build failures `complete(ok=false)`.

**Ledger.** `release.ledger.jsonl` gets every pool event in order with its `pool_seq`: `pool_claim`, `pool_steal` (with `from`), `pool_begin`,
`pool_stale_begin`, `pool_done` (with `by`, `late`), `pool_duplicate`, `pool_requeue`, `pool_release`, `pool_failed`. Replay ignores them (unknown
events), and a resumed run writes only the events after the highest `pool_seq` the ledger already has.

**Progress.** The snapshot has `pool` (and `pool_background`): `depth, claimed, running, done, failed, stolen, claims, duplicates, requeued,
stale_begins, late_wins, workers`. The fields are new and optional, `daemonarchy-progress/1` is unchanged, and the fleet page shows one line.
Metrics on each farmd: `farmd_pool_claims_verified_total`, `farmd_pool_claims_refused_total`, `farmd_pool_leases_lost_total`.

## Verified on real farmds

Two local farmd instances (ports 38601 and 38602, `sh` tasks): B claimed three items for one slot, started one and queued two; A (two slots) claimed
the backlog item and stole B's newest unstarted one; B's farmd verified the stolen task at its turn, got `stolen`, and dropped it
(`state cancelled`, "pool claim lost"); the farmd completed the others in the pool by itself with no driver running; the pool ended with 4 done, 1
stolen. `pool_stale_begin` and `farmd_pool_claims_refused_total 1` showed on B.

## Not done

- The pool authority is one farmd. Its journal is local; copying it to the checkpoint sink and having another farmd take it over (with an epoch
  fence on the pool itself) is not implemented, so losing the pool's home loses the pool (the driver and workers then wait; a driver restart makes a
  new pool from the graph). The `JsonAuthority` and `Pool::open` replay are what that needs.
- A restarted driver adopts the pending items of its pool and sees completions, but does not re-adopt the tasks it had on the workers; those finish
  and report to the pool themselves.
- Workers do not yet run the `Agent` by themselves inside farmd (the driver claims on their behalf). The `Agent` is the same logic, tested with the
  simulation, and is the step to a driver-less pool.
- A task that fails on a worker whose driver is gone is not reported as failed: its lease expires and the item is retried, up to the bounds.
