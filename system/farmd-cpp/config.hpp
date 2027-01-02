// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <map>
#include <string>
#include <vector>

#include "json.hpp"
#include "package_gate.hpp"
#include "scheduler.hpp"
#include "task.hpp"
#include "update.hpp"

namespace farmd {

struct Kind {
  std::vector<std::string> argv;
  std::string arg_pattern, description;
  int max_args = 64;
  std::map<std::string, std::string> env;
  bool run_as_submitter = false;             // runs as the unix-socket peer that submitted it (farmd root only); other clients get the node run_as
  bool run_as_root = false;                  // runs as root (only when farmd is root); needs verbs + arg_pattern, fixed argv
  std::vector<std::string> verbs;            // when set, the first argument must be one of these words
  std::vector<std::string> allow_unix_groups;  // root kind: unix-socket peers in these groups may submit it (root and farmd's own user always may)
  double kill_grace = -1;                    // seconds between TERM and KILL for this kind; < 0 means the node value
  bool has_limits = false;  // optional per-kind caps (raise or lower the node-wide maximum for this kind only)
  Limits max, def;
};

struct RunnerConfig {
  std::string kind = "process";                // process, cgroup (Linux) or jail (FreeBSD)
  std::string cgroup_root;                     // cgroup: directory under the cgroup2 mount; default: farmd's own cgroup
  long long cgroup_pids = 4096;                // cgroup: pids.max per task
  std::string jail_path = "/", jail_ip4 = "inherit", jail_ip6 = "inherit";   // jail: root path (must contain the task directories) and networking
};

struct MdnsConfig {
  bool announce = false;                       // answer and announce _farmd._tcp.local (needs a listen address others can reach)
  std::string name, group = "224.0.0.251";     // instance name (default: node); group other than a multicast address means unicast, for tests
  int port = 5353;
  std::vector<std::string> addresses;          // advertised IPv4 addresses (default: this host's up, non-loopback ones)
};

struct MeshConfig {
  bool enabled = false;                        // join the peer mesh: gossip, a replicated job ledger, takeover (mesh.hpp)
  std::string endpoint, token_file, checkpoint_dir;   // endpoint other nodes reach this one at (default: http://<listen>); token for peer calls
  // Object-store copy of the ledger (mesh.checkpoint): any S3-compatible server (self-hosted or cloud); nothing here is specific to one. Credentials come
  // from files or the environment, never from the config.
  struct S3Checkpoint {
    bool enabled = false;
    std::string endpoint, bucket, prefix, region = "us-east-1", access_key_file, secret_key_file;
  } checkpoint;
  std::string src_dir;                         // source shard cache (srcsync.cpp; farmd's /v1/srcsync/assemble fills it): the mesh announces what is in it and serves it at /v1/src/<sha256>
  std::vector<std::string> seeds;              // peer endpoints to start gossiping with
  bool mdns = false;                           // also find peers by browsing _farmd._tcp (uses the top-level mdns group and port)
  double mdns_interval = 10;
  double interval = 1.0, suspect_after = 5.0, dead_after = 15.0;
  double forget_after = 21600, dead_probe = 5;   // see MeshOptions
  int probe_timeout = 3;
  int replicas = 2;
};

struct Config {
  std::string node = "node", listen = "127.0.0.1:7391", unix_socket, state_dir, tokens_file, shared_token_file;
  std::string tls_cert, tls_key, tls_client_ca, run_as, unix_socket_group, kinds_dir, env_path = "/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin";
  std::string shutdown_tasks = "keep", artifact_base_url;
  double shutdown_deadline = 30;   // seconds farmd may take to stop on SIGTERM before it exits anyway (0: no limit); tasks are kept (shutdown_tasks)
  bool enforce_auth = false, require_tls = false, allow_shell = false, log_json = true;
  SchedConfig sched;
  std::vector<std::string> metrics{"cpu", "mem", "disk", "io"};
  Limits max, def;
  long long max_inputs_bytes = 1 << 20, lease_max_seconds = 86400;
  long long gc_max_age = 3 * 86400, gc_max_total = 32LL << 30, gc_interval = 300;
  double state_scan_interval = 60.0;   // seconds between measurements of the task store (done off the request path)
  int unix_socket_mode = 0600;   // 0600, or 0660 with unix_socket_group
  double tick = 0.5, kill_grace = 5.0, limit_check = 1.0;
  // A task that has written nothing and used (almost) no CPU for stall_seconds is stuck: it is killed, and run again when its submitter said that is
  // safe (on_stall "retry"), at most stall_retries times. 0 turns the check off. Silence alone is not enough: a long link prints nothing.
  double stall_seconds = 1800, stall_cpu_seconds = 10;
  long long stall_retries = 1;
  std::map<std::string, Kind> kinds;
  PackageConfig packages = default_package_config();   // how a task's host requirements are met ("host_packages")
  UpdateConfig update;
  RunnerConfig runner;
  MdnsConfig mdns;
  MeshConfig mesh;

  // `j` is the configuration object; `env` supplies FARMD_<KEY> overrides (JSON when it parses, else a string).
  static bool from_json(const Json& j, const std::map<std::string, std::string>& env, Config* out, std::string* err);
  static std::map<std::string, std::string> environment();
};

}  // namespace farmd
