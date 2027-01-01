# The shared task pool: claims, stealing and verify-before-work

Workers may over-commit, but work that a worker has not started stays available to the others. The release driver's chunks form a shared task pool. A worker claims a bounded number of items, any item not done by its deadline may be stolen, and a worker verifies its claim before it moves an item to work in progress.

Without the pool, `farmctl build` pushes each chunk to the worker with the most room. A slow or over-committed worker then holds its backlog while the others idle. With `--pool` the chunks are items of a pool, and the pool, not the driver, is the record of every item. Code: `system/farmd-cpp/pool.{hpp,cpp}` (authority, journal, HTTP face, the worker `Agent`), `pool_gate.{hpp,cpp}` (the farmd side) and `fanout.cpp` (the driver side, `Hooks::pool`). Tests: `pool_test`, `pool_fanout_test` and `scheduler_test`.

## Design

- **One authority per pool, no coordinator for the farm.** A pool is hosted by one farmd (`POST /v1/pool/ID`; `--pool-home NAME`, default the first worker with a farmd). The host holds one record per item and changes it only by compare-and-swap on `(owner, epoch)` under one lock. It journals every change to `STATE_DIR/pools/ID.jsonl`. The driver is a client of the pool like any worker. Losing the driver loses nothing: the pool, the claims and the tasks on the workers go on, and the workers' farmds verify, heartbeat and complete their items without it.
- **The mesh decides nothing here.** Gossip and mesh job takeover (see [farm-mesh](roadmap/farm-mesh.md)) serve jobs that have an owner. The pool needs a linearizable compare-and-swap per item, which gossip cannot give, so the pool is not gossiped. It is one small authority, fenced by epochs.
- **Time is never compared across hosts.** The authority uses its own steady clock only. A claim carries `ttl_s` and `lease_s` as durations, and each worker measures them on its own clock. A worker's wall clock may be far off, or run at a different speed, without effect. The heartbeat is sent every `lease/3`, so a clock up to three times slow still renews in time.
- **Small items.** An item is a chunk of the release graph, the unit the feed produces for the free slots. It carries its working-set hint, so stealing is cheap and a thief can prefetch. `FedChunk::hint` flows into the item's `hint` and back out in the claim (`Claim::hint`). Fine-grained shards and fetch-on-demand fill it with shard digests.

## States of an item

```
pending --claim--> claimed(W, epoch) --begin: CAS--> running(W, epoch) --complete(ok)--> done
   ^                  |   |                              |
   |                  |   +-- steal by X: epoch+1        +-- lease not renewed for lease_ttl: back to pending (lease_losses+1)
   |                  +-- release (unstarted, given back)    complete(retryable failure): back to pending (attempts+1)
   +------------------+                                     complete(result failure): failed
```

- `epoch` increases by one at every claim or steal. A claim, a begin, a heartbeat and a result all name `(item, worker, epoch)`, and the authority checks all three.
- `claimed` is a **soft lease**. The claimer holds it for `claim_ttl` (default 120 s). Past that, or sooner when the claimer is saturated and another worker is idle, any worker may steal it. The original may still start it if nobody did.
- `running` has a **heartbeat lease** (`lease_ttl`, default 60 s; farmd heartbeats every third of it). It is stolen only when the lease expires, which means the worker is lost. After `max_lease_losses` (4) expiries, or `max_attempts` (3) retryable failures, the item is `failed`.
- `done` is terminal, and the first success wins whichever epoch ran it, because a build is idempotent. Later results of the item are `duplicate`. A `failed` item that was given up for lease or attempts (not for a real build failure) is still overridden by a late success.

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

**Claim.** The authority grants `min(want, slots + overcommit - held)`, where `held` is its own count of the worker's claimed and running items. The cap is the authority's count, not the worker's word. Order: pending items by priority, then age. Steals happen only if the worker has free slots and the backlog is empty: first unstarted claims past `claim_ttl` (oldest first), then unstarted claims of a worker whose running count has reached its slots, at least `min_hold` old, newest first (the tail of its queue, not its head). A steal fills only the thief's real free slots, so it never stacks over-commit on the thief. `holding` lists what the claimer still holds. A claim of its own that it does not list was forgotten (a lost reply, a restart) and goes back to the pool at once.

**Verify before work.** Before a worker moves an item from queued to running, it calls `begin`. farmd does this for every queued task that carries pool labels (`pool.home`, `pool.id`, `pool.item`, `pool.epoch`, `pool.worker`). The scheduler asks the start gate, which sends `begin` from a background thread (never under the farm lock) and defers the task meanwhile, so the queue behind it keeps moving. `ok` starts the task. `stolen`, `done` or `unknown` drops it silently (state `cancelled`, error "pool claim lost"). If the authority cannot be reached the task waits. A task is never started blind: the gate fails closed.

**Stealing bumps the epoch.** The late original claimer loses the compare-and-swap at `begin` (`stolen`), its heartbeat (`lost`) and its failure reports (`ignored`).

## Invariants

1. **At most one running grant per (item, epoch).** `begin` moves `claimed` to `running` only for the owner at that exact epoch. A repeated begin of the same grant is idempotent, not a second grant. Running copies under different epochs can overlap only while an old worker is cut off. They end at its next heartbeat (`lost`, task cancelled), so the overlap is bounded by the lease plus the heartbeat period.
2. **Every item completes exactly once effectively.** The first success wins. The rest are `duplicate` and cancelled. A failure from a fenced epoch is ignored.
3. **No starvation.** Forgotten claims return to the pool. Claims of a dead worker expire and are stolen. Leases of a lost worker expire and requeue.

`pool_test` checks the races on real threads: two thieves for one expired claim (exactly one wins, one epoch bump); a thief against the original starting at the same instant (exactly one runs); a renewed lease is never stolen; a partition, in which the original's heartbeat is `lost` and its late failure `ignored`; bounded retries and lease losses; the over-commit cap; priority and ABI filtering; and authority restart from the journal (a torn last line is skipped, timers restart, `done` stays `done`, adding again is idempotent). The simulation (`simulation_every_item_completes_exactly_once_effective_and_none_starves`; `POOL_SIM_SEEDS=N` for more seeds) runs 1 to 8 workers and 60 to 140 items, with per-worker clocks at 0.5x to 2x offset by up to a billion seconds, partitions, workers that die for good (never all), 10% retryable failures and two items that always fail. Every item ends `done` once, the pool drains, nothing starts twice under one epoch, and the run exercises steals, lost leases and fenced runs.

## In the release driver

`farmctl build ... --pool [--pool-home NAME] [--pool-overcommit N] [--pool-claim-ttl S] [--pool-lease-ttl S]` (defaults: overcommit 2, claim TTL 120 s, lease TTL 60 s). Each run has one pool, the blocking and background runs alike. The scheduler wavefront is unchanged. `Feed::pull` makes chunks from READY nodes for the free slots plus `overcommit` per worker, and they enter the pool with their rank as the priority. A completion marks the node BUILT and releases its dependents. Each round the driver claims, for each worker, up to its slots plus over-commit, and submits the claims as farmd tasks labelled with them. A claim stolen from another worker cancels that worker's task. A chunk the pool reports done elsewhere is cancelled here. A lost lease (`pool_requeue`) cancels the task, reaps the Bazel base and puts the chunk back. A worker that does not answer is not requeued by the driver. The pool's deadlines decide. Infrastructure retries use `complete(retry)`. Build failures use `complete(ok=false)`.

The claims are made by the driver on the workers' behalf. The `Agent` in `pool.hpp` holds the same worker-side logic (claim, begin, heartbeat, complete) for a worker that runs without a driver, and the simulation exercises it.

**Ledger.** `release.ledger.jsonl` records every pool event in order with its `pool_seq`: `pool_claim`, `pool_steal` (with `from`), `pool_begin`, `pool_stale_begin`, `pool_done` (with `by`, `late`), `pool_duplicate`, `pool_requeue`, `pool_release` and `pool_failed`. Replay ignores them. A resumed run writes only the events after the highest `pool_seq` the ledger already holds.

**Progress.** The snapshot has `pool` (and `pool_background`): `depth, claimed, running, done, failed, stolen, claims, duplicates, requeued, stale_begins, late_wins, workers`. The fields are optional. `daemonarchy-progress/1` is unchanged, and the fleet page shows one line per pool. Metrics on each farmd: `farmd_pool_claims_verified_total`, `farmd_pool_claims_refused_total`, `farmd_pool_leases_lost_total`.

## Failure of the pool's home

The pool's authority is one farmd at a time. Its journal is copied to the checkpoint sink as it changes, and when that farmd is lost another takes the pool over from the copy at a higher epoch: claims made under the old epoch are verified again before their tasks start, and no item is lost. A restarted driver adopts the pending items of its pool and sees completions. A task whose driver is gone finishes and reports to the pool itself; if it fails, its lease expires and the item is retried within the bounds above.
