// SPDX-License-Identifier: BSD-2-Clause
#include "config.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <regex>

#include "config_file.hpp"

extern char** environ;

namespace farmd {
namespace {

void apply_env_overrides(Json& j, const std::map<std::string, std::string>& env) {
  static const char* known[] = {
      "node", "listen", "unix_socket", "state_dir", "tokens_file", "shared_token_file", "enforce_auth", "require_tls",
      "max_backlog", "backlog_ratio", "max_running", "build_slots", "build_reserve", "share_settle", "retry_after", "start_settle", "reject_window", "mean_window_1m",
      "mean_window_5m", "thresholds", "metrics", "shutdown_tasks", "artifact_base_url", "tick", "log_json", "run_as",
      "runner", "stall_seconds", "stall_cpu_seconds", "stall_retries"};
  for (const auto& kv : env) {  // FARMD_LISTEN=..., FARMD_THRESHOLDS='{"run":0.5,"reject":0.9}'
    if (kv.first.rfind("FARMD_", 0) != 0) continue;
    std::string key = kv.first.substr(6);
    for (auto& ch : key) ch = static_cast<char>(tolower(ch));
    bool ok = false;
    for (const char* k : known) ok = ok || key == k;
    if (!ok) continue;
    Json v;
    std::string e;
    if (!Json::parse(kv.second, &v, &e)) v = Json(kv.second);
    j[key] = v;
  }
}

void parse_limits(const Json& o, Limits* L) {
  L->wall_seconds = o.get("wall_seconds").as_int(L->wall_seconds);
  L->cpu_seconds = o.get("cpu_seconds").as_int(L->cpu_seconds);
  L->mem_bytes = o.get("mem_bytes").as_int(L->mem_bytes);
  L->disk_bytes = o.get("disk_bytes").as_int(L->disk_bytes);
  L->log_bytes = o.get("log_bytes").as_int(L->log_bytes);
}

bool parse_mdns_and_mesh(const Json& j, Config* c, std::string* err) {
  auto boolean_in = [](const Json& o, const char* k, bool* v) {
    if (o.get(k).is_bool()) *v = o.get(k).as_bool();
  };
  const Json& md = j.get("mdns");
  if (md.is_object()) {
    boolean_in(md, "announce", &c->mdns.announce);
    if (md.get("name").is_string()) c->mdns.name = md.get("name").str();
    if (md.get("group").is_string()) c->mdns.group = md.get("group").str();
    if (md.has("port")) c->mdns.port = static_cast<int>(md.get("port").as_int());
    if (md.get("addresses").is_array())
      for (const auto& a : md.get("addresses").arr()) c->mdns.addresses.push_back(a.str());
  }
  const Json& ms = j.get("mesh");
  if (!ms.is_object()) return true;
  boolean_in(ms, "enabled", &c->mesh.enabled);
  if (ms.get("endpoint").is_string()) c->mesh.endpoint = ms.get("endpoint").str();
  if (ms.get("token_file").is_string()) c->mesh.token_file = ms.get("token_file").str();
  if (ms.get("checkpoint_dir").is_string()) c->mesh.checkpoint_dir = ms.get("checkpoint_dir").str();
  if (ms.get("src_dir").is_string()) c->mesh.src_dir = ms.get("src_dir").str();
  const Json& ck = ms.get("checkpoint");
  if (ck.is_object()) {
    std::string kind = ck.get("kind").is_string() ? ck.get("kind").str() : "s3";
    if (kind != "s3") { if (err) *err = "mesh.checkpoint.kind must be \"s3\""; return false; }
    auto& k = c->mesh.checkpoint;
    k.enabled = true;
    if (ck.get("endpoint").is_string()) k.endpoint = ck.get("endpoint").str();
    if (ck.get("bucket").is_string()) k.bucket = ck.get("bucket").str();
    if (ck.get("prefix").is_string()) k.prefix = ck.get("prefix").str();
    if (ck.get("region").is_string()) k.region = ck.get("region").str();
    if (ck.get("access_key_file").is_string()) k.access_key_file = ck.get("access_key_file").str();
    if (ck.get("secret_key_file").is_string()) k.secret_key_file = ck.get("secret_key_file").str();
    if (k.bucket.empty()) { if (err) *err = "mesh.checkpoint.bucket is required"; return false; }
    if (k.endpoint.empty()) { if (err) *err = "mesh.checkpoint.endpoint is required (the S3 server's URL)"; return false; }
  }
  if (ms.get("seeds").is_array())
    for (const auto& s : ms.get("seeds").arr()) c->mesh.seeds.push_back(s.str());
  boolean_in(ms, "mdns", &c->mesh.mdns);
  if (ms.has("mdns_interval")) c->mesh.mdns_interval = ms.get("mdns_interval").as_double(10);
  if (ms.has("interval")) c->mesh.interval = ms.get("interval").as_double(1.0);
  if (ms.has("suspect_after")) c->mesh.suspect_after = ms.get("suspect_after").as_double(5.0);
  if (ms.has("dead_after")) c->mesh.dead_after = ms.get("dead_after").as_double(15.0);
  if (ms.has("forget_after")) c->mesh.forget_after = ms.get("forget_after").as_double(21600);
  if (ms.has("probe_timeout")) c->mesh.probe_timeout = static_cast<int>(ms.get("probe_timeout").as_int(3));
  if (ms.has("dead_probe")) c->mesh.dead_probe = ms.get("dead_probe").as_double(5);
  if (ms.has("replicas")) c->mesh.replicas = static_cast<int>(ms.get("replicas").as_int(2));
  return true;
}

bool parse_runner_and_limits(const Json& j, Config* c, std::string* err) {
  if (j.get("runner").is_string()) c->runner.kind = j.get("runner").as_string();
  const Json& cg = j.get("cgroup");
  if (cg.is_object()) {
    c->runner.cgroup_root = cg.get("root").str();
    if (cg.has("pids")) c->runner.cgroup_pids = cg.get("pids").as_int();
  }
  const Json& hp = j.get("host_packages");
  if (hp.is_object()) {
    auto argv = [&](const char* k, std::vector<std::string>* out) {
      if (!hp.has(k)) return;
      out->clear();
      for (const auto& a : hp.get(k).arr()) out->push_back(a.str());
    };
    argv("check", &c->packages.check); argv("plan", &c->packages.plan); argv("install", &c->packages.install);
    if (hp.has("failure_ttl_seconds")) c->packages.failure_ttl = hp.get("failure_ttl_seconds").as_double(600);
  }
  const Json& jl = j.get("jail");
  if (jl.is_object()) {
    if (jl.get("path").is_string()) c->runner.jail_path = jl.get("path").str();
    if (jl.get("ip4").is_string()) c->runner.jail_ip4 = jl.get("ip4").str();
    if (jl.get("ip6").is_string()) c->runner.jail_ip6 = jl.get("ip6").str();
  }
  if (c->runner.kind != "process" && c->runner.kind != "cgroup" && c->runner.kind != "jail") {
    if (err) *err = "runner must be process, cgroup or jail";
    return false;
  }
  for (const std::string& v : {c->runner.jail_ip4, c->runner.jail_ip6})
    if (v != "inherit" && v != "disable" && v != "new") {
      if (err) *err = "jail ip4/ip6 must be inherit, disable or new";
      return false;
    }
  const Json& th = j.get("thresholds");
  if (th.is_object()) {
    c->sched.run = th.get("run").as_double(c->sched.run);
    c->sched.reject = th.get("reject").as_double(c->sched.reject);
  }
  if (j.has("max_backlog")) c->sched.max_backlog = static_cast<int>(j.get("max_backlog").as_int());
  if (j.has("backlog_ratio")) c->sched.backlog_ratio = j.get("backlog_ratio").as_double();
  c->sched.max_running = j.has("max_running") ? static_cast<int>(j.get("max_running").as_int())
                                              : std::max<long>(1, sysconf(_SC_NPROCESSORS_ONLN));
  if (j.has("retry_after")) c->sched.retry_after = static_cast<int>(j.get("retry_after").as_int());
  if (j.has("start_settle")) c->sched.start_settle = j.get("start_settle").as_double();
  if (j.has("build_slots")) c->sched.build_slots = static_cast<int>(j.get("build_slots").as_int());
  if (j.has("build_reserve")) c->sched.build_reserve = static_cast<int>(j.get("build_reserve").as_int());
  if (j.has("share_settle")) c->sched.share_settle = j.get("share_settle").as_double();
  if (j.has("reject_window")) c->sched.reject_window = j.get("reject_window").as_double();
  if (j.has("mean_window_1m")) c->sched.mean_window_1m = j.get("mean_window_1m").as_double();
  if (j.has("mean_window_5m")) c->sched.mean_window_5m = j.get("mean_window_5m").as_double();
  if (j.has("tick")) c->tick = j.get("tick").as_double();
  if (j.has("kill_grace")) c->kill_grace = j.get("kill_grace").as_double();
  if (j.has("limit_check")) c->limit_check = j.get("limit_check").as_double();
  if (j.has("stall_seconds")) c->stall_seconds = j.get("stall_seconds").as_double();
  if (j.has("stall_cpu_seconds")) c->stall_cpu_seconds = j.get("stall_cpu_seconds").as_double();
  if (j.has("stall_retries")) c->stall_retries = j.get("stall_retries").as_int();
  if (j.has("lease_max_seconds")) c->lease_max_seconds = j.get("lease_max_seconds").as_int();
  if (j.get("metrics").is_array()) {
    c->metrics.clear();
    for (const auto& m : j.get("metrics").arr()) c->metrics.push_back(m.str());
  }
  c->max.wall_seconds = 7200; c->max.cpu_seconds = 7200;
  c->max.mem_bytes = 8LL << 30; c->max.disk_bytes = 8LL << 30; c->max.log_bytes = 16LL << 20;
  const Json& lim = j.get("limits");
  parse_limits(lim, &c->max);
  c->max_inputs_bytes = lim.get("max_inputs_bytes").as_int(c->max_inputs_bytes);
  parse_limits(j.get("default_limits"), &c->def);
  const Json& up = j.get("update");
  c->update.install_root = up.get("install_root").str(getenv("FARMD_INSTALL_ROOT") ? getenv("FARMD_INSTALL_ROOT") : "");
  c->update.url = up.get("url").str();
  c->update.allowed_signers = up.get("allowed_signers").str();
  c->update.pinned_digests = up.get("pinned_digests").str();
  c->update.identity = up.get("identity").str("farmd-release");
  c->update.interval = static_cast<int>(up.get("interval").as_int(3600));
  c->update.keep = static_cast<int>(up.get("keep").as_int(3));
  c->update.drain = up.get("drain").as_bool(true);
  const Json& gc = j.get("gc");
  c->gc_max_age = gc.get("max_age_seconds").as_int(c->gc_max_age);
  c->gc_max_total = gc.get("max_total_bytes").as_int(c->gc_max_total);
  c->gc_interval = gc.get("interval").as_int(c->gc_interval);
  c->state_scan_interval = gc.get("state_scan_interval").as_double(c->state_scan_interval);
  return true;
}

bool load_kinds_dir(const std::string& kinds_dir, Json* all_kinds, std::string* err) {
  auto safe = [&](const std::string& p, const char* what) {
    struct stat st;
    if (stat(p.c_str(), &st) != 0) { if (err) *err = std::string(what) + " " + p + " cannot be read"; return false; }
    if (st.st_uid != geteuid() || (st.st_mode & (S_IWGRP | S_IWOTH))) {
      if (err) *err = std::string(what) + " " + p + " must be owned by the farmd user and not writable by group or others";
      return false;
    }
    return true;
  };
  if (!safe(kinds_dir, "kinds_dir")) return false;
  std::vector<std::string> names;
  if (DIR* d = opendir(kinds_dir.c_str())) {
    while (auto* e = readdir(d)) {
      std::string n = e->d_name;
      if (n.size() > 5 && (n.compare(n.size() - 5, 5, ".json") == 0 ||
                           (n.size() > 4 && n.compare(n.size() - 4, 4, ".lua") == 0)))
        names.push_back(n);
    }
    closedir(d);
  }
  std::sort(names.begin(), names.end());
  for (const auto& n : names) {
    std::string p = kinds_dir + "/" + n;
    if (!safe(p, "kind file")) return false;
    Json frag;
    std::string ferr;
    if (!load_config_file(p, &frag, &ferr)) { if (err) *err = "kind file " + n + ": " + ferr; return false; }
    for (const auto& kv : frag.get("kinds").obj()) {
      if (all_kinds->has(kv.first)) { if (err) *err = "kind " + kv.first + " is defined twice (" + n + ")"; return false; }
      (*all_kinds)[kv.first] = kv.second;
    }
  }
  return true;
}

bool parse_one_kind(const std::string& name, const Json& val, const Config& c, Kind* out, std::string* err) {
  Kind k;
  for (const auto& a : val.get("argv").arr()) k.argv.push_back(a.str());
  if (k.argv.empty() || k.argv[0].empty() || k.argv[0][0] != '/') {
    if (err) *err = "kind " + name + " needs an absolute argv[0]";
    return false;
  }
  for (char ch : name)
    if (!isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_' && ch != '.') {
      if (err) *err = "bad kind name";
      return false;
    }
  k.arg_pattern = val.get("arg_pattern").str();
  k.description = val.get("description").str();
  k.max_args = static_cast<int>(val.get("max_args").as_int(64));
  for (const auto& e : val.get("env").obj()) k.env[e.first] = e.second.str();
  k.max = c.max;
  k.def = c.def;
  if (val.get("limits").is_object() || val.get("default_limits").is_object()) {
    k.has_limits = true;
    parse_limits(val.get("limits"), &k.max);
    parse_limits(val.get("default_limits"), &k.def);
    if (k.def.mem_bytes > k.max.mem_bytes) k.def.mem_bytes = k.max.mem_bytes;
    if (k.def.disk_bytes > k.max.disk_bytes) k.def.disk_bytes = k.max.disk_bytes;
    if (k.def.wall_seconds > k.max.wall_seconds) k.def.wall_seconds = k.max.wall_seconds;
  }
  for (const auto& v : val.get("verbs").arr()) k.verbs.push_back(v.str());
  for (const auto& v : val.get("allow_unix_groups").arr()) k.allow_unix_groups.push_back(v.str());
  if (val.has("kill_grace_seconds")) {
    k.kill_grace = val.get("kill_grace_seconds").as_double(-1);
    if (k.kill_grace < 0 || k.kill_grace > 3600) {
      if (err) *err = "kind " + name + ": kill_grace_seconds must be 0 to 3600";
      return false;
    }
  }
  std::string ra = val.get("run_as").str();
  if (!ra.empty() && ra != "root" && ra != "submitter") {
    if (err) *err = "kind " + name + ": run_as may only be \"root\" or \"submitter\" (the node's run_as sets the ordinary task user)";
    return false;
  }
  k.run_as_submitter = ra == "submitter";
  k.run_as_root = ra == "root";
  for (const auto& v : k.verbs) {
    bool good = !v.empty() && v.size() <= 64;
    for (char ch : v)
      if (!isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_' && ch != '.') good = false;
    if (!good) { if (err) *err = "kind " + name + ": bad verb"; return false; }
  }
  if (!k.arg_pattern.empty()) {
    try { std::regex re(k.arg_pattern); }
    catch (const std::regex_error&) {
      if (err) *err = "kind " + name + ": arg_pattern is not a valid regular expression";
      return false;
    }
  }
  if (k.run_as_root) {
    // Fail closed: a root kind is a fixed program with a closed set of verbs and a pattern every other argument must match.
    if (k.verbs.empty() || k.arg_pattern.empty()) {
      if (err) *err = "kind " + name + ": run_as root needs verbs and arg_pattern";
      return false;
    }
    std::string base = k.argv[0].substr(k.argv[0].rfind('/') + 1);
    static const char* wrappers[] = {
        "sh", "bash", "dash", "zsh", "csh", "tcsh", "ksh", "ash", "env", "sudo", "doas", "su", "xargs", "find",
        "nice", "nohup", "time", "timeout", "python", "python3", "perl", "ruby", "lua", "node", "awk", "ssh",
        "busybox", "chroot", "eval", "exec"};
    for (const char* w : wrappers)
      if (base == w || base.rfind("python", 0) == 0 || base.rfind("lua", 0) == 0) {
        if (err) *err = "kind " + name + ": a root kind may not run an interpreter or wrapper (" + base + ")";
        return false;
      }
  }
  *out = std::move(k);
  return true;
}

bool validate_config(const Config& c, std::string* err) {
  if (!(c.sched.run > 0 && c.sched.run <= c.sched.reject && c.sched.reject <= 1.0)) {
    if (err) *err = "need 0 < thresholds.run <= thresholds.reject <= 1";
    return false;
  }
  if (!(c.sched.reject_window > 0 && c.sched.mean_window_1m > 0 && c.sched.mean_window_5m > 0)) {
    if (err) *err = "reject_window, mean_window_1m and mean_window_5m must be > 0 seconds";
    return false;
  }
  if (c.shutdown_tasks != "keep" && c.shutdown_tasks != "stop") {
    if (err) *err = "bad shutdown_tasks";
    return false;
  }
  if (c.metrics.empty()) { if (err) *err = "metrics must not be empty"; return false; }
  for (const auto& m : c.metrics)
    if (m != "cpu" && m != "mem" && m != "disk" && m != "io") {
      if (err) *err = "bad metric";
      return false;
    }
  if (c.sched.build_slots < 0 || c.sched.build_reserve < 0) { if (err) *err = "build_slots and build_reserve must be >= 0"; return false; }
  if (c.sched.max_backlog < 0) { if (err) *err = "max_backlog must be >= 0"; return false; }
  return true;
}

}  // namespace

std::map<std::string, std::string> Config::environment() {
  std::map<std::string, std::string> m;
  for (char** e = environ; e && *e; ++e) {
    std::string kv = *e;
    size_t eq = kv.find('=');
    if (eq != std::string::npos) m[kv.substr(0, eq)] = kv.substr(eq + 1);
  }
  return m;
}

bool Config::from_json(const Json& in, const std::map<std::string, std::string>& env, Config* c, std::string* err) {
  Json j = in.is_object() ? in : Json::object();
  apply_env_overrides(j, env);

  *c = Config{};
  auto str = [&](const char* k, std::string* o) { if (j.get(k).is_string()) *o = j.get(k).as_string(); };
  auto boolean = [&](const char* k, bool* o) { if (j.get(k).is_bool()) *o = j.get(k).as_bool(); };

  str("node", &c->node);
  if (c->node == "@hostname") {   // a package ships one config for every host: the node is named after the host
    char h[256] = "node";
    gethostname(h, sizeof h - 1);
    h[sizeof h - 1] = 0;
    c->node = std::string(h).substr(0, std::string(h).find('.'));
    if (c->node.empty()) c->node = "node";
  }
  str("listen", &c->listen); str("unix_socket", &c->unix_socket); str("state_dir", &c->state_dir);
  str("tokens_file", &c->tokens_file); str("shared_token_file", &c->shared_token_file); str("run_as", &c->run_as);
  if (j.has("shutdown_deadline")) c->shutdown_deadline = j.get("shutdown_deadline").as_double(30);
  str("env_path", &c->env_path); str("shutdown_tasks", &c->shutdown_tasks); str("artifact_base_url", &c->artifact_base_url);
  boolean("enforce_auth", &c->enforce_auth); boolean("require_tls", &c->require_tls);
  str("unix_socket_group", &c->unix_socket_group); str("kinds_dir", &c->kinds_dir);
  if (j.has("allow_root_tasks")) {
    if (err) *err = "allow_root_tasks was removed; give a kind run_as: \"root\" with verbs and arg_pattern instead";
    return false;
  }
  if (j.has("unix_socket_mode")) {
    long long m = j.get("unix_socket_mode").is_string()
                      ? strtoll(j.get("unix_socket_mode").as_string().c_str(), nullptr, 8)
                      : j.get("unix_socket_mode").as_int();
    if (m != 0600 && m != 0660) {
      if (err) *err = "unix_socket_mode must be 0600 or 0660 (give it as the string \"0660\")";
      return false;
    }
    c->unix_socket_mode = static_cast<int>(m);
  }
  if (c->unix_socket_mode == 0660 && c->unix_socket_group.empty()) {
    if (err) *err = "unix_socket_mode 0660 needs unix_socket_group";
    return false;
  }
  boolean("allow_shell", &c->allow_shell); boolean("log_json", &c->log_json);
  const Json& tls = j.get("tls");
  if (tls.is_object()) {
    c->tls_cert = tls.get("cert").str();
    c->tls_key = tls.get("key").str();
    c->tls_client_ca = tls.get("client_ca").str();
  }

  if (!parse_mdns_and_mesh(j, c, err)) return false;
  if (!parse_runner_and_limits(j, c, err)) return false;

  // kinds_dir: one file (*.json or *.lua) per package, each {"kinds": {NAME: {...}}}. Because a kind may run as root, a fragment
  // must be owned by the user farmd runs as and not writable by group or others, like the directory itself; a name may appear once.
  Json all_kinds = j.get("kinds").is_object() ? j.get("kinds") : Json::object();
  if (!c->kinds_dir.empty() && !load_kinds_dir(c->kinds_dir, &all_kinds, err)) return false;
  for (const auto& kv : all_kinds.obj()) {
    Kind k;
    if (!parse_one_kind(kv.first, kv.second, *c, &k, err)) return false;
    c->kinds[kv.first] = std::move(k);
  }
  if (c->allow_shell && !c->kinds.count("shell")) {
    Kind k;
    k.argv = {"/bin/sh", "-c"};
    k.max_args = 1;
    k.description = "arbitrary shell (operator enabled)";
    c->kinds["shell"] = std::move(k);
  }
  if (c->state_dir.empty()) {
    const char* home = getenv("HOME");
    c->state_dir = geteuid() == 0 ? "/var/db/farmd" : std::string(home ? home : "/tmp") + "/.local/state/farmd";
  }
  return validate_config(*c, err);
}

}  // namespace farmd
