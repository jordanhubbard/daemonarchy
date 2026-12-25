// SPDX-License-Identifier: BSD-2-Clause
#include "safe_reboot.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <regex>
#include <set>
#include <sstream>
#include <thread>

#include "fleet_ops.hpp"
#include "http.hpp"
#include "json.hpp"

extern char** environ;

namespace farmd {

namespace {

const std::map<std::string, std::string>& defaults() {
  static const std::map<std::string, std::string> d = {
      {"USERS", "jkh"},                 // whose agent sessions and fleet registry count
      {"ACTIVE_MINUTES", "10"},         // a transcript written this recently is a live agent
      {"MAX_DEFER_MINUTES", "360"},     // after this long of deferring, reboot anyway (patching must not wait for ever)
      {"MIN_UPTIME_MINUTES", "120"},    // a host that just rebooted is not rebooted again by the next cron run
      {"DRAIN_GRACE", "120"},           // seconds the local farmd gets to finish its running jobs after draining
      {"STATE_DIR", "/var/lib/fleet-safe-reboot"},
      {"REBOOT_CMD", "/sbin/reboot"},
      {"LOCAL_SOCK", "/run/farmd/farmd.sock"},
      {"HOMES_ROOT", "/home"},
      {"FLEET_ENDPOINTS", ""},
      {"FARMD_PROBE_CMD", ""},
  };
  return d;
}

long num(const RebootConfig& c, const char* k) { return atol(c.at(k).c_str()); }

std::string slurp_file(const std::string& p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }

bool exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }

std::vector<std::string> words(const std::string& s) {
  std::vector<std::string> w;
  std::stringstream ss(s);
  std::string x;
  while (ss >> x) w.push_back(x);
  return w;
}

// (running, queued) from a /v1/tasks body; false when it is not one.
bool counts_of(const std::string& body, long* running, long* queued) {
  Json j;
  std::string err;
  if (!Json::parse(body, &j, &err) || !j.is_object()) return false;
  *running = *queued = 0;
  for (const auto& t : j.get("tasks").arr()) {
    std::string st = t.get("state").str();
    if (st == "running") ++*running;
    else if (st == "queued") ++*queued;
  }
  return true;
}

bool fetch(const std::string& endpoint, const std::string& method, const std::string& path, std::string* body) {
  Response r;
  std::string err;
  if (!http_request(endpoint, method, path, {}, "", &r, &err, 4)) return false;
  if (body) *body = r.body;
  return true;
}

void syslog_default(const std::string& msg) { run_argv({"logger", "-t", "fleet-safe-reboot", msg}, "", 5); }

std::vector<std::string> fleet_endpoints(const RebootConfig& cfg) {
  std::set<std::string> eps;
  // the ssh -L forwards to a worker farmd (the supervised fleet tunnels)
  Proc ps = run_argv({"ps", "-eo", "args"}, "", 10);
  std::regex re(" -L (\\d+):127\\.0\\.0\\.1:7391");
  for (auto it = std::sregex_iterator(ps.out.begin(), ps.out.end(), re); it != std::sregex_iterator(); ++it) eps.insert("http://127.0.0.1:" + (*it)[1].str());
  for (const auto& u : words(cfg.at("USERS"))) {
    Json j;
    std::string err;
    if (!Json::parse(slurp_file(cfg.at("HOMES_ROOT") + "/" + u + "/.config/farmd-fleet/farm.json"), &j, &err)) continue;
    for (const auto& w : j.get("workers").arr()) if (!w.get("farmd").str().empty()) eps.insert(w.get("farmd").str());
  }
  for (const auto& x : words(cfg.at("FLEET_ENDPOINTS"))) eps.insert(x);
  return {eps.begin(), eps.end()};
}

void drain_local(const RebootConfig& cfg, long now) {
  std::string ep = "unix:" + cfg.at("LOCAL_SOCK");
  fetch(ep, "POST", "/v1/drain", nullptr);
  long end = now + num(cfg, "DRAIN_GRACE");
  while (static_cast<long>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count()) < end) {
    std::string body;
    long r, q;
    if (!fetch(ep, "GET", "/v1/tasks?limit=400", &body) || !counts_of(body, &r, &q) || r == 0) break;
    std::this_thread::sleep_for(std::chrono::seconds(5));
  }
}

void walk(const std::string& dir, long cutoff, std::set<std::pair<long, long>>* seen, int depth, std::string* hit) {
  if (!hit->empty() || depth > 16) return;
  struct stat ds;
  if (stat(dir.c_str(), &ds) != 0 || !seen->insert({static_cast<long>(ds.st_dev), static_cast<long>(ds.st_ino)}).second) return;   // followlinks, loop-safe
  DIR* d = opendir(dir.c_str());
  if (!d) return;
  std::vector<std::string> names;
  while (auto* e = readdir(d)) if (std::string(e->d_name) != "." && std::string(e->d_name) != "..") names.push_back(e->d_name);
  closedir(d);
  for (const auto& n : names) {
    std::string p = dir + "/" + n;
    struct stat st;
    if (stat(p.c_str(), &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) walk(p, cutoff, seen, depth + 1, hit);
    else if (n.size() > 6 && n.compare(n.size() - 6, 6, ".jsonl") == 0 && st.st_mtime >= cutoff) { *hit = p; return; }
    if (!hit->empty()) return;
  }
}

}  // namespace

RebootConfig load_reboot_config(const std::map<std::string, std::string>& env) {
  RebootConfig cfg(defaults().begin(), defaults().end());
  for (auto& kv : cfg) { auto it = env.find(kv.first); if (it != env.end() && !it->second.empty()) kv.second = it->second; }
  auto c = env.find("SAFE_REBOOT_CONF");
  std::ifstream f(c != env.end() ? c->second : "/etc/fleet-safe-reboot.conf");
  std::string line;
  while (std::getline(f, line)) {
    size_t a = line.find_first_not_of(" \t\r");
    if (a == std::string::npos || line[a] == '#') continue;
    line = line.substr(a);
    if (line.compare(0, 7, "export ") == 0) line = line.substr(7);
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq);
    while (!k.empty() && isspace(static_cast<unsigned char>(k.back()))) k.pop_back();
    if (!cfg.count(k)) continue;
    auto w = shell_split(line.substr(eq + 1));
    cfg[k] = w.empty() ? "" : w[0];   // the file wins
  }
  return cfg;
}

std::vector<std::string> shell_split(const std::string& s) {
  std::vector<std::string> out;
  std::string cur;
  bool have = false;
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (c == '\'') { have = true; for (i++; i < s.size() && s[i] != '\''; i++) cur += s[i]; }
    else if (c == '"') {
      have = true;
      for (i++; i < s.size() && s[i] != '"'; i++) { if (s[i] == '\\' && i + 1 < s.size() && (s[i + 1] == '"' || s[i + 1] == '\\')) i++; cur += s[i]; }
    } else if (c == '\\' && i + 1 < s.size()) { have = true; cur += s[++i]; }
    else if (isspace(static_cast<unsigned char>(c))) { if (have) { out.push_back(cur); cur.clear(); have = false; } }
    else if (c == '#' && !have) break;
    else { have = true; cur += c; }
  }
  if (have) out.push_back(cur);
  return out;
}

std::vector<std::string> active_transcripts(const RebootConfig& cfg, long now) {
  std::vector<std::string> found;
  for (const auto& u : words(cfg.at("USERS"))) {
    std::string proj = cfg.at("HOMES_ROOT") + "/" + u + "/.claude/projects";
    struct stat st;
    if (stat(proj.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
    std::string hit;
    std::set<std::pair<long, long>> seen;
    walk(proj, now - num(cfg, "ACTIVE_MINUTES") * 60, &seen, 0, &hit);   // subagent transcripts are symlinks into the session that started them
    if (!hit.empty()) found.push_back("agent transcript written in the last " + cfg.at("ACTIVE_MINUTES") + " min (" + u + "): " + hit);
  }
  return found;
}

std::vector<Farmd> farmd_counts(const RebootConfig& cfg, std::ostream& log) {
  std::vector<Farmd> res;
  if (!cfg.at("FARMD_PROBE_CMD").empty()) {
    Proc p = run_argv({"sh", "-c", cfg.at("FARMD_PROBE_CMD")});
    std::stringstream ss(p.out);
    std::string line;
    while (std::getline(ss, line)) {
      std::stringstream ls(line);
      std::string n, r, q;
      if (ls >> n >> r >> q && r.find_first_not_of("0123456789") == std::string::npos && q.find_first_not_of("0123456789") == std::string::npos)
        res.push_back({n, atol(r.c_str()), atol(q.c_str())});
    }
    return res;
  }
  std::string body;
  long r, q;
  if (exists(cfg.at("LOCAL_SOCK")) && fetch("unix:" + cfg.at("LOCAL_SOCK"), "GET", "/v1/tasks?limit=400", &body) && counts_of(body, &r, &q)) res.push_back({"local", r, q});
  for (const auto& url : fleet_endpoints(cfg)) {
    if (fetch(url, "GET", "/v1/tasks?limit=400", &body) && counts_of(body, &r, &q)) res.push_back({url, r, q});
    else log << "safe-reboot: farmd " << url << " unreachable; its jobs are not counted\n";
  }
  return res;
}

std::vector<std::string> busy_reasons(const RebootConfig& cfg, long now, std::ostream& log) {
  std::vector<std::string> reasons = active_transcripts(cfg, now);
  for (const auto& f : farmd_counts(cfg, log))
    if (f.running > 0 || f.queued > 0) reasons.push_back("farmd " + f.name + ": " + std::to_string(f.running) + " running, " + std::to_string(f.queued) + " queued");
  return reasons;
}

int safe_reboot(const RebootConfig& cfg, RebootMode mode, long now, long uptime_s, std::ostream& out, const RebootHooks& hooks) {
  auto log = [&](const std::string& m) {
    if (hooks.syslog) hooks.syslog(m); else syslog_default(m);
    out << "safe-reboot: " << m << std::endl;
  };
  std::vector<std::string> reasons = busy_reasons(cfg, now, out);
  auto joined = [&](const char* sep) { std::string s; for (const auto& r : reasons) s += (s.empty() ? "" : sep) + r; return s; };
  if (mode == RebootMode::Check) {
    if (!reasons.empty()) { out << "busy\n" << joined("\n") << "\n"; return 1; }
    out << "free\n";
    return 0;
  }
  // do not reboot a host that has only just booted
  if (uptime_s < num(cfg, "MIN_UPTIME_MINUTES") * 60) { log("up only " + std::to_string(uptime_s / 60) + " min; nothing to do"); return 0; }
  const std::string state = cfg.at("STATE_DIR");
  mkdir(state.c_str(), 0755);
  const std::string first = state + "/first-deferred";
  int force = 0;
  if (!reasons.empty()) {
    if (!exists(first)) { std::ofstream(first) << now << "\n"; }
    long began = atol(slurp_file(first).c_str());
    long waited = (now - (began ? began : now)) / 60;
    if (waited < num(cfg, "MAX_DEFER_MINUTES")) {
      log("deferring reboot (busy for " + std::to_string(waited) + " of " + cfg.at("MAX_DEFER_MINUTES") + " min): " + joined(";"));
      return 75;
    }
    log("deferred " + std::to_string(waited) + " min, rebooting anyway; interrupted: " + joined(";"));
    force = 1;
  }
  // drain the local farmd, give its jobs a chance to finish
  if (exists(cfg.at("LOCAL_SOCK"))) {
    if (mode == RebootMode::DryRun) out << "would drain local farmd\n"; else drain_local(cfg, now);
  }
  // leave a note for the next session: what was interrupted
  Json note = Json::object();
  note["at"] = static_cast<long long>(now);
  note["forced"] = force;
  note["reasons"] = joined("\n");
  const std::string path = state + "/last-reboot.json";
  if (mode == RebootMode::DryRun) {
    out << "would write " << path << ": " << note.dump() << "\n";
    out << "would run: " << cfg.at("REBOOT_CMD") << "\n";
    return 0;
  }
  { std::ofstream f(path); f << note.dump() << "\n"; }
  unlink(first.c_str());
  log("rebooting now (forced=" + std::to_string(force) + ")");
  auto argv = shell_split(cfg.at("REBOOT_CMD"));
  if (hooks.reboot) { hooks.reboot(argv); return 0; }
  std::vector<char*> av;
  for (auto& a : argv) av.push_back(const_cast<char*>(a.c_str()));
  av.push_back(nullptr);
  if (!av.empty() && av[0]) execvp(av[0], av.data());
  out << "safe-reboot: cannot run " << cfg.at("REBOOT_CMD") << "\n";
  return 1;
}

int safe_reboot_main(const std::vector<std::string>& args) {
  RebootMode mode = RebootMode::Run;
  if (args.size() == 1 && args[0] == "--check") mode = RebootMode::Check;
  else if (args.size() == 1 && args[0] == "--dry-run") mode = RebootMode::DryRun;
  else if (!args.empty()) { fprintf(stderr, "usage: farmctl safe-reboot [--check|--dry-run]\n"); return 2; }
  std::map<std::string, std::string> env;
  for (char** e = environ; e && *e; ++e) { std::string s = *e; size_t eq = s.find('='); if (eq != std::string::npos) env[s.substr(0, eq)] = s.substr(eq + 1); }
  long up = 999999;
  std::ifstream u("/proc/uptime");
  double d;
  if (u >> d) up = static_cast<long>(d);
  long now = static_cast<long>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
  return safe_reboot(load_reboot_config(env), mode, now, up, std::cout, RebootHooks());
}

}  // namespace farmd
