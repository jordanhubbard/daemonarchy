// SPDX-License-Identifier: BSD-2-Clause
#include "farm_reap.hpp"

#include <algorithm>
#include <map>
#include <sstream>

#include "farm_gc.hpp"
#include "srcsync.hpp"

namespace farmd {
namespace drv {
namespace reap {
namespace {
std::vector<std::string> lines(const std::string& t) {
  std::vector<std::string> out;
  std::istringstream is(t);
  std::string l;
  while (std::getline(is, l)) out.push_back(l);
  return out;
}
}  // namespace

std::string ps_script() { return "echo \"HOME $HOME\"; ps -axww -o pid=,ppid=,args= 2>/dev/null"; }

std::vector<Proc> parse_ps(const std::string& text) {
  std::vector<Proc> out;
  for (const auto& l : lines(text)) {
    std::istringstream is(l);
    Proc p;
    if (!(is >> p.pid >> p.ppid) || p.pid <= 0) continue;
    std::getline(is, p.args);
    size_t a = p.args.find_first_not_of(' ');
    p.args = a == std::string::npos ? "" : p.args.substr(a);
    out.push_back(p);
  }
  return out;
}

std::set<long> processes_of_base(const std::vector<Proc>& all, const std::string& root) {
  std::set<long> v;
  const std::string flag = "--output_user_root=" + root;
  for (const auto& p : all) {
    size_t f = p.args.find(flag);
    bool named = f != std::string::npos && (f + flag.size() == p.args.size() || p.args[f + flag.size()] == ' ' || p.args[f + flag.size()] == '/');
    if (named || p.args.find(root + "/") != std::string::npos) v.insert(p.pid);
  }
  for (bool grew = true; grew;) {   // the descendants of those
    grew = false;
    for (const auto& p : all) if (!v.count(p.pid) && v.count(p.ppid) && p.pid > 1) { v.insert(p.pid); grew = true; }
  }
  return v;
}

bool has_task_wrapper(const std::vector<Proc>& all, const std::string& base_name, const std::set<long>& ignore) {
  for (const auto& p : all) {
    if (ignore.count(p.pid)) continue;
    if (!srcsync::mentions_tree(p.args, base_name)) continue;   // "/BASE" as a path component
    if (p.args.rfind("sh -c", 0) == 0 || p.args.rfind("/bin/sh", 0) == 0) return true;
  }
  return false;
}

std::vector<Server> servers(const std::vector<Proc>& all) {
  std::vector<Server> out;
  for (const auto& p : all) {
    if (p.args.find("A-server.jar") == std::string::npos) continue;
    size_t f = p.args.find("--output_user_root=");
    if (f == std::string::npos) continue;
    f += 19;
    size_t e = p.args.find(' ', f);
    out.push_back({p.pid, p.args.substr(f, e == std::string::npos ? std::string::npos : e - f)});
  }
  return out;
}

Outcome reap_base(Env& env, const FarmConfig& c, const Worker& w, const std::string& base, const std::string& own_tid, bool dry_run) {
  Outcome O;
  O.base = base;
  std::vector<std::string> keep;
  for (const auto& k : c.farm.get("gc_keep").arr()) keep.push_back(k.str());
  if (!gc::valid_name(base) || gc::protected_name(base, keep)) { O.skipped = true; O.note = "protected or invalid base name"; return O; }
  std::string root_unexpanded = tilde_home(w.out_root) + "/" + base;

  // another task that names the base keeps it
  std::string busy_text;
  bool farmd_answered = true;
  for (const char* st : {"running", "queued"}) {
    FarmdReply r = env.farmd(w, "GET", std::string("/v1/tasks?state=") + st + "&limit=1000", "");
    Json j;
    std::string perr;
    if (!r.answered || r.status != 200 || !Json::parse(r.body, &j, &perr)) { farmd_answered = false; break; }
    for (const auto& t : j.get("tasks").arr()) {
      if (t.get("id").str() == own_tid) continue;
      for (const auto& a : t.get("args").arr()) busy_text += a.str() + "\n";
    }
  }
  if (farmd_answered && srcsync::mentions_tree(busy_text, base)) { O.skipped = true; O.note = "another running or queued task builds in it"; return O; }

  if (!dry_run) env.rsh(w, "export PATH=$HOME/bz/bin:$PATH; bazel --output_user_root=\"" + root_unexpanded + "\" shutdown >/dev/null 2>&1; true", nullptr, 90);

  auto list = [&](std::string* home) {
    ExecResult r = env.rsh(w, ps_script(), nullptr, 60);
    std::vector<Proc> procs = parse_ps(r.out);
    for (const auto& l : lines(r.out)) if (l.rfind("HOME ", 0) == 0) *home = l.substr(5);
    return procs;
  };
  std::string home;
  std::vector<Proc> procs = list(&home);
  if (home.empty()) { O.note = "cannot read the worker's processes"; return O; }
  std::string root = root_unexpanded;
  if (root.rfind("$HOME", 0) == 0) root = home + root.substr(5);
  std::set<long> mine = processes_of_base(procs, root);
  if (!farmd_answered && has_task_wrapper(procs, base, mine)) { O.skipped = true; O.note = "a running task's shell names it"; return O; }
  if (mine.empty()) return O;
  auto kill = [&](const char* sig, const std::set<long>& pids) {
    std::string cmd = std::string("kill -") + sig;
    for (long p : pids) cmd += " " + std::to_string(p);   // numbers from ps, nothing else
    cmd += " 2>/dev/null; true";
    env.rsh(w, cmd, nullptr, 60);
  };
  O.killed.assign(mine.begin(), mine.end());
  O.note = "processes of the base were left running";
  if (dry_run) return O;
  kill("TERM", mine);
  env.rsh(w, "sleep 3", nullptr, 30);
  // what is still there after TERM: the same processes (a compiler that was reparented no longer names the base on its command line)
  std::set<long> left;
  { std::vector<Proc> now = list(&home); for (const auto& p : now) if (mine.count(p.pid)) for (const auto& q : procs) if (q.pid == p.pid && q.args == p.args) left.insert(p.pid); }
  if (!left.empty()) { kill("KILL", left); O.note += " (" + std::to_string(left.size()) + " needed KILL)"; }
  return O;
}

}  // namespace reap
}  // namespace drv
}  // namespace farmd
