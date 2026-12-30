// SPDX-License-Identifier: BSD-2-Clause
// The in-memory model of the farmd-fleet service: workers, tasks and builds, fed by the farmd event streams (and by snapshots and polling for a
// node whose farmd has no stream). Pure data and JSON views: no sockets, no threads of its own, so tests drive it with a fake clock and fake events.
#pragma once
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "fleet.hpp"
#include "json.hpp"

namespace farmd {

struct FleetPolicy {
  double stale_after = 15;         // seconds without news from a node before its row is dimmed "stale"
  double unreachable_after = 30;   // and this long (with fail_polls failures) before it is "unreachable"
  int fail_polls = 3;
  double refuse_after = 60, busy_above = 0.80;
  size_t samples = 180;            // per worker history (one sample per node.status, about 30 minutes at 10 s)
  size_t finished_per_node = 200;  // finished tasks kept per node
  double build_ttl = 86400;        // a published build nobody updated for this long is dropped
};

struct SampleRec { double t = 0, cpu = 0, mem = 0, io = 0; long long running = 0, backlog = 0; };

struct TaskRec {
  std::string id, node, kind, state, client, error;
  std::map<std::string, std::string> labels;
  std::vector<std::string> args;   // redacted
  double created = 0, started = 0, finished = 0, wall = 0, seen = 0;   // seen: when this service first heard of it
  long long exit_code = -1;
  bool detail = false;             // args and created came from GET /v1/tasks (an event carries neither)
};

struct WorkerRec {
  std::string name, endpoint, token_file, note, source = "registry";   // source: registry | mesh
  std::string mode = "unknown";    // events | polling | unknown (not yet probed)
  bool stream_up = false;
  double last_ok = 0, first_fail = 0, added = 0, stream_since = 0;
  int fails = 0;
  std::string last_error;
  double refusing_since = -1;
  Json status;                     // last /v1/status or the node.status sample merged into it
  std::string version, os, arch, abi, node_name;
  Json features, resources;
  long long seq = -1, epoch = 0;
  std::deque<SampleRec> samples;
  long long events = 0, reconnects = 0, resyncs = 0, malformed = 0, gaps = 0, snapshots = 0;
  bool resync = false;             // a snapshot is wanted soon (connect, gap, restart)
};

class FleetModel {
 public:
  explicit FleetModel(FleetPolicy p = FleetPolicy()) : policy_(p) {}
  std::function<double()> clock;   // seconds; wall clock unless a test sets it
  double now() const;
  FleetPolicy policy() const { return policy_; }

  // The nodes that should exist (registry plus mesh-discovered); .note carries nothing secret. Returns the names added and removed.
  void set_nodes(const std::vector<WorkerEntry>& nodes, const std::map<std::string, std::string>& source, std::vector<std::string>* added, std::vector<std::string>* removed);
  std::vector<std::string> names() const;
  bool endpoint_of(const std::string& name, WorkerEntry* out) const;

  // ---- feed ----
  // One SSE message. type is the event name; env the envelope {seq,time,node,type,data}. A malformed one is counted and ignored. Returns false for an event
  // already seen (seq not greater than the last) so the caller can count duplicates.
  bool on_event(const std::string& node, const std::string& type, const Json& env);
  // hello: returns true when the stream is a new process (epoch changed) so the caller resynchronises.
  bool on_hello(const std::string& node, const Json& data);
  void on_gap(const std::string& node, const Json& data);
  void on_stream(const std::string& node, bool up);
  void set_mode(const std::string& node, const std::string& mode);
  // The result of GET /v1/status, /v1/capabilities (may be Null) and the task lists (running, queued and recent finished). Replaces what the lists cover.
  // `taken` is when the requests were sent: a task an event announced after that is not dropped for being absent from the lists.
  void on_snapshot(const std::string& node, const Json& status, const Json& caps, const Json& active, const Json& finished, double taken);
  void on_failure(const std::string& node, const std::string& error);
  void on_task_detail(const std::string& node, const Json& task);
  std::vector<std::string> need_detail(const std::string& node, size_t max) const;
  bool take_resync(const std::string& node);
  void count_malformed(const std::string& node);   // an SSE message that was not JSON or had no event type
  long long seq_of(const std::string& node) const;   // the last sequence applied (-1: none), for `after`
  bool take_mesh_changed() { return mesh_changed_.exchange(false); }   // a mesh.member event arrived: the service re-reads the membership

  // ---- builds ----
  bool publish_build(const std::string& name, const Json& body, std::string* err);
  bool delete_build(const std::string& name);

  // ---- views ----
  Json fleet_json() const;                                  // {workers:[...], summary, time, rev}
  Json worker_json(const std::string& name) const;          // one worker with samples and its tasks; Null when unknown
  Json tasks_json(const std::map<std::string, std::string>& filter) const;   // filter: state, worker, kind, label=k=v, q, limit
  Json builds_json() const;
  Json build_json(const std::string& name) const;
  std::string metrics_text() const;
  long long revision() const { return rev_.load(); }

  // The derived state of a worker for the page: health (connecting live polling stale unreachable) and admission (accepting busy overloaded full draining).
  static std::string health_of(const WorkerRec& w, double now, const FleetPolicy& p);

 private:
  void touch() { rev_++; }
  void put_task(const std::string& node, TaskRec t, bool from_list);
  void trim(const std::string& node);
  void sample(WorkerRec& w, const Json& status, const Json* instantaneous = nullptr);
  Json worker_view(const WorkerRec& w, double now) const;
  Json build_view(const std::string& name, double now) const;
  std::set<std::string> build_names() const;

  FleetPolicy policy_;
  mutable std::mutex mu_;
  std::map<std::string, WorkerRec> w_;
  std::map<std::string, std::map<std::string, TaskRec>> tasks_;   // node -> id -> task
  struct Published { Json body; double updated = 0; };
  std::map<std::string, Published> builds_;
  std::atomic<long long> rev_{1};
  long long dup_events_ = 0;
  std::atomic<bool> mesh_changed_{false};
};

}  // namespace farmd
