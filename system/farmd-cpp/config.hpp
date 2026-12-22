// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <map>
#include <string>
#include <vector>

#include "json.hpp"
#include "scheduler.hpp"
#include "task.hpp"
#include "update.hpp"

namespace farmd {

struct Kind {
  std::vector<std::string> argv;
  std::string arg_pattern, description;
  int max_args = 64;
  std::map<std::string, std::string> env;
  bool has_limits = false;  // optional per-kind caps (raise or lower the node-wide maximum for this kind only)
  Limits max, def;
};

struct Config {
  std::string node = "node", listen = "127.0.0.1:7391", unix_socket, state_dir, tokens_file, shared_token_file;
  std::string tls_cert, tls_key, tls_client_ca, run_as, env_path = "/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin";
  std::string shutdown_tasks = "keep", artifact_base_url;
  bool enforce_auth = false, require_tls = false, allow_root_tasks = false, allow_shell = false, log_json = true;
  SchedConfig sched;
  std::vector<std::string> metrics{"cpu", "mem", "disk"};
  Limits max, def;
  long long max_inputs_bytes = 1 << 20, lease_max_seconds = 86400;
  long long gc_max_age = 3 * 86400, gc_max_total = 32LL << 30, gc_interval = 300;
  double tick = 0.5, kill_grace = 5.0, limit_check = 1.0;
  std::map<std::string, Kind> kinds;
  UpdateConfig update;

  // `j` is the configuration object; `env` supplies FARMD_<KEY> overrides (JSON when it parses, else a string).
  static bool from_json(const Json& j, const std::map<std::string, std::string>& env, Config* out, std::string* err);
  static std::map<std::string, std::string> environment();
};

}  // namespace farmd
