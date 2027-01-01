// SPDX-License-Identifier: BSD-2-Clause
// farmd-fleet: the fleet web service. It follows the dynamic fleet registry and the mesh membership, subscribes to every node's GET /v1/events stream
// (reconnecting and replaying from the last sequence; a snapshot of /v1/status and /v1/tasks on connect and on a gap or restart; polling for a farmd that
// has no stream), keeps a FleetModel, and serves the browser UI over its own SSE (/events) plus JSON (/api/...) and Prometheus text (/metrics).
#pragma once
#include <atomic>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "fleet_model.hpp"
#include "fleet_builds.hpp"
#include "http.hpp"

namespace farmd {

struct FleetServiceOptions {
  std::string registry;                 // JSON or Lua; default ~/.config/farmctl/fleet.json
  std::string listen = "127.0.0.1:8099";
  std::string title = "farm fleet";
  bool controls = false;                // drain and cancel: only with a loopback listener and a token file (checked by the caller)
  std::string controls_token;
  bool allow_publish = false;           // POST /v1/builds/NAME from a build driver; off by default (the page is read-only)
  std::string publish_token;            // when set, publishing needs this bearer token
  std::vector<std::string> progress_dirs;   // where release drivers write RUN_ID.json (empty: the well-known directory)
  std::string graph_dir;                // where release drivers cache their graphs (empty: the well-known directory)
  bool follow_mesh = true;              // add alive mesh members that the registry does not list
  double poll_interval = 5;             // seconds between snapshots of a node without a stream (or whose stream is down)
  double resync_interval = 60;          // a safety snapshot for a node with a live stream
  double registry_interval = 5, mesh_interval = 30;
  int request_timeout = 3;              // connect and read timeout of one snapshot request
  int stream_timeout = 25;              // longest silence tolerated on a stream (farmd pings every 15 s)
  size_t max_sse = 64;                  // browsers on /events at once
  FleetBuildsOptions builds;            // the components page (--repo): browsing is read-only, starting a build needs the controls
};

class FleetService {
 public:
  FleetService(FleetServiceOptions o, FleetModel* model);
  ~FleetService();
  // Reads the registry once (an error when it cannot be read or lists nobody) and starts following. The HTTP side is Handler().
  bool start(std::string* err);
  void stop();
  Response handle(const Request& rq);
  // Number of SSE browser connections now.
  long long sse_clients() const { return sse_.load(); }

 private:
  struct Node;
  void supervise_loop();
  bool load_registry(std::vector<WorkerEntry>* out, std::string* err);
  void reconcile(const std::vector<WorkerEntry>& registry);
  void discover_mesh();
  void node_loop(Node* n);
  void stream_loop(Node* n);
  void start_node(const std::string& name);
  Response stream_response(const Request& rq);
  Json action(const Json& b);
  // The controls token, or a one-use ticket made with it for exactly this path and query (a browser download cannot carry a header).
  bool authorized(const Request& rq);
  Response ticket(const Request& rq);
  Response dag_response(const Request& rq);
  Response task_log(const Request& rq);
  Json runs_json();
  Json builds_view();   // the model's builds, with what each release run says about itself
  Json run_dag(const Json& run, const std::string& abi, const std::string& focus, size_t max_nodes, bool with_built);
  std::shared_ptr<const std::map<std::string, std::set<std::string>>> graph_file(const std::string& path);

  FleetServiceOptions o_;
  FleetModel* model_;
  FleetBuilds builds_;
  std::atomic<bool> stop_{false};
  std::thread sup_;
  std::mutex mu_;
  std::map<std::string, std::unique_ptr<Node>> nodes_;
  std::vector<WorkerEntry> registry_;
  std::map<std::string, WorkerEntry> mesh_found_;   // name -> entry, alive mesh members not in the registry
  std::map<std::string, std::string> source_;
  double registry_mtime_ = 0;
  std::atomic<long long> sse_{0};
  std::mutex tmu_;
  std::map<std::string, std::pair<std::string, double>> tickets_;   // ticket -> (what it opens, when it ends)
  std::mutex gmu_;
  std::map<std::string, std::pair<double, std::shared_ptr<const std::map<std::string, std::set<std::string>>>>> graphs_;   // file -> (mtime, parsed)
};

}  // namespace farmd
