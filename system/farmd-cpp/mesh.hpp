// SPDX-License-Identifier: BSD-2-Clause
// The farmd mesh: 1..n nodes that watch each other and own no coordinator.
//
//  * Membership and failure detection: every node gossips its member table to its peers each interval (push-pull, a heartbeat counter per
//    node). A node is alive, suspect or dead by how long its counter has not advanced in THIS node's view. Seeds start the gossip; nobody is
//    special after that.
//  * A job ledger: `POST /v1/mesh/jobs` on any node makes that node the job's owner. The owner runs the job (placement, retries, leases, see
//    fleet_job.hpp), checkpoints the record after every attempt change and replicates it to R peers. The record lives in the node's state
//    directory and, when configured, in a shared checkpoint directory (a mounted object store), so the view survives losing nodes.
//  * Takeover: when the owner is dead in a replica's view, the highest-priority live replica claims the job with a higher epoch, unless some
//    other replica still sees the owner alive (it objects). The new owner re-attaches to the running attempt; the old owner steps down when it
//    sees the higher epoch. The attempt leases (fleet_job) are the safety net: an attempt nobody heartbeats is killed by its worker.
//
//  * Source shard holders: a node with a source shard cache (`src_dir`) gossips how many shards it holds and a generation that moves when that set
//    changes. A peer that sees a new generation pulls the node's digest list (`GET /v1/src/index`); `POST /v1/mesh/src` then answers, for a list of
//    digests, which live members hold each one, and `GET /v1/src/<sha256>` serves the shard. Digests are verified by the reader, so nothing here is
//    trusted. See docs/roadmap/farm-source-distribution.md.
//
// Not here yet: an Azure sink. See docs/roadmap/farm-mesh.md.
#pragma once
#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <condition_variable>
#include <memory>

#include "checkpoint.hpp"
#include "fleet.hpp"
#include "json.hpp"
#include "mdns.hpp"

namespace farmd {

struct MeshOptions {
  std::string self, endpoint, token_file;
  std::string state_dir;          // the ledger is kept in state_dir/mesh/jobs
  std::string src_dir;            // source shard cache: its files (named by sha256) are announced to the mesh and served to peers
  std::string checkpoint_dir;     // optional second copy, read at start to recover jobs after losing nodes
  std::shared_ptr<CheckpointSink> sink;   // optional object-store copy (S3); written by a background thread, never on the job path
  std::vector<std::string> seeds; // endpoints to gossip with before anyone is known
  bool mdns = false;              // also find seeds by browsing _farmd._tcp (a node needs no configured seed list on a LAN)
  MdnsOptions mdns_opt;
  double mdns_interval = 10;      // seconds between browses
  double interval = 1.0, suspect_after = 5.0, dead_after = 15.0;
  double forget_after = 21600;    // a peer dead this long (and not a seed) is dropped from the table; 0 keeps it forever. Gossip about its old incarnation is then ignored.
  double dead_probe = 5;          // seconds between direct probes of a peer that looks dead (it is never given up on: a reply makes it alive at once)
  int replicas = 2;               // peers that hold each job record besides its owner
  int probe_timeout = 3;          // seconds a gossip or replication call may take (a loaded host answers in seconds: 1 made busy workers look dead)
};

class Mesh {
 public:
  explicit Mesh(MeshOptions o);
  ~Mesh();
  void start();                   // gossip thread
  void stop();                    // stops gossip and hands supervision threads their exit; does not cancel any job
  // Waits until every record handed to the sink has been stored (or the time runs out). For tests and orderly shutdown.
  bool flush_checkpoints(double seconds);
  void tick();                    // one gossip round (calls run in the background, one in flight per peer, waited for at most probe_timeout) and one takeover check; the heartbeat is a thread of its own

  // API v1 (/v1/mesh/...)
  Json members();
  Json gossip(const Json& in);
  Json submit(const Json& body);                 // {spec:{kind,args,...}, key?, retries?, unreachable_after?, arch?}
  Json job(const std::string& key);
  Json jobs(bool local_only);                    // the merged view: this node's ledger, plus every live peer's unless local_only
  Json replicate(const Json& record);
  Json claim(const std::string& key, const Json& body);
  Json cancel(const std::string& key);

  // Source shard holders (the shards themselves are plain files in src_dir)
  // {"gen":N,"inst":ID,"shards":[sha256...]} of this node. With since=G and inst=ID (what a puller last saw) and a change log that reaches back to G:
  // {"gen":N,"inst":ID,"delta":true,"add":[...],"del":[...]}: a node that gained one shard costs its peers a few dozen bytes, not the whole list.
  Json src_index(long long since = -1, const std::string& inst = "", bool packed = false);   // packed: the full list as one string of 64-hex digests, no quotes or commas
  Json src_holders(const Json& body);            // {"sha":[...]} -> {"holders":{sha:[endpoint...]}}, live peers only
  // The file of a shard this node holds, for the server to stream from (nothing is read here), and counted as served; "" when it does not hold it.
  std::string src_path(const std::string& sha);

  std::string metrics();                         // Prometheus text: members by state, jobs, gossip, replication, takeovers, checkpoint queue

  std::string state_of(const std::string& name);   // alive | suspect | dead | unknown
  // Fault injection for tests and chaos runs: a paused node keeps running its jobs but sends no gossip, claims or replication, as if its
  // links to every peer were cut.
  void set_paused(bool p) { paused_ = p; }

 private:
  struct Member { std::string name, endpoint; long long inc = 0, hb = 0; double last_change = 0, next_probe = 0; long long src_gen = 0, src_n = 0; };
  struct Holding { long long gen = -1; std::string inst; std::set<std::string> shards; double tried = 0; };
  struct SrcChange { long long gen = 0; std::vector<std::string> add, del; };
  using Lock = std::lock_guard<std::recursive_mutex>;

  std::string token() const;
  Json member_json(const Member& m) const;
  Json gossip_json(const Member& m) const;
  Json digest_locked();
  void merge_members_locked(const Json& list, const std::string& from);
  std::string state_locked(const Member& m, double t) const;
  std::string state_of_locked(const std::string& name);
  void gossip_one(const std::string& name, const std::string& endpoint);
  void launch_gossip(const std::string& name, const std::string& endpoint);
  long long next_incarnation();
  void pull_job(const std::string& endpoint, const std::string& key);
  std::vector<std::string> pick_replicas_locked(const std::string& key, const std::string& exclude);
  void persist_locked(const Json& rec);
  void load_ledger();
  void writer_loop();
  void discover_loop();
  int replicate_out(const Json& rec);
  void supervise(const std::string& key);
  void spawn_supervisor_locked(const std::string& key);
  bool owns(const std::string& key);
  void record_attempt(const std::string& key, const Json& attempt);
  void takeover_check();
  void try_claim(const std::string& key);
  void refresh_fleet(Fleet* f);
  void scan_src();
  void refresh_holdings();
  static bool terminal(const std::string& s) { return s == "succeeded" || s == "failed" || s == "cancelled" || s == "retries-exhausted" || s == "gave-up" || s == "refused"; }

  MeshOptions o_;
  std::recursive_mutex mu_;
  std::map<std::string, Member> members_;
  std::map<std::string, Json> jobs_;
  std::map<std::string, long long> pending_;      // key -> epoch of a claim this node has in flight
  std::map<std::string, std::thread> sup_;
  std::set<std::string> active_;                  // jobs with a live supervisor thread
  std::set<std::string> resume_;                  // jobs this node owned before a restart; resumed after the first rounds
  // counters for metrics()
  std::atomic<long long> gossip_rounds_{0}, gossip_failures_{0}, repl_acks_{0}, repl_failures_{0}, takeovers_{0}, claims_refused_{0},
      ckpt_ok_{0}, ckpt_fail_{0}, ckpt_bytes_{0};
  std::atomic<double> ckpt_last_ok_{0};
  std::atomic<long long> refuted_{0}, forgotten_{0};
  std::mutex imu_;                                // gossip calls in flight: a slow or unreachable peer delays only its own call, never the heartbeat
  std::condition_variable icv_;
  std::set<std::string> inflight_;
  int inflight_n_ = 0;
  std::map<std::string, std::pair<long long, long long>> tomb_;   // forgotten peer -> its last (inc, hb) (under mu_)
  std::atomic<bool> stopping_{false};
  std::atomic<bool> paused_{false};
  std::thread loop_, hbloop_;
  std::mutex wmu_;                                // checkpoint writer: newest record per job, written in the background
  std::condition_variable wcv_;
  std::map<std::string, std::pair<long long, std::string>> wq_;
  bool wbusy_ = false, wstop_ = false;
  std::thread writer_;
  std::thread disc_;
  std::set<std::string> discovered_;              // endpoints found over mDNS (under mu_)
  std::atomic<long long> discovered_total_{0};
  long long ticks_ = 0;
  std::set<std::string> src_local_;               // digests in src_dir (under mu_)
  long long src_gen_ = 0;
  std::string src_inst_;                          // random per process: generation numbers restart with it, so a delta is only valid against the same one
  std::deque<SrcChange> src_log_;                 // the latest changes of src_local_, newest last (under mu_)
  long long src_dir_stamp_ = -1;
  std::map<std::string, Holding> holdings_;       // member -> the digests it announced (under mu_)
  std::atomic<long long> src_served_{0}, src_served_bytes_{0}, src_index_pulls_{0}, src_index_deltas_{0}, src_index_bytes_{0};
};

}  // namespace farmd
