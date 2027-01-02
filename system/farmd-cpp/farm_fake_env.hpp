// SPDX-License-Identifier: BSD-2-Clause
// A scripted farm for the driver tests: per worker how much room it reports, whether it answers, what a task's log says when it ends, and what its
// ssh path answers. Nothing here starts a process or opens a socket. Safe to call from several threads (the farm driver runs one per worker).
#pragma once
#include <functional>
#include <map>
#include <mutex>
#include <set>

#include "farm_driver.hpp"
#include "testing.hpp"

namespace tu {
using namespace farmd;
using namespace farmd::drv;

struct FakeEnv : Env {
  std::mutex mu;
  // fanout side
  std::map<std::string, std::function<long long()>> room_fn;        // worker -> room (-1: away)
  std::set<std::string> away;
  std::map<std::string, bool> trees;                               // worker -> has the tree (default true)
  std::map<std::string, std::string> logs;                         // "worker|key without -aN" -> log text
  std::function<std::string(const Worker&, const std::string& id)> log_fn;   // overrides logs
  std::function<TaskInfo(const Worker&, const std::string& id)> state_fn;    // overrides the default state
  std::function<Submitted(const Worker&, const std::string& key)> submit_fn;  // overrides the default submit
  struct Task { std::string worker, script, key; };
  std::map<std::string, Task> tasks;
  std::vector<std::pair<std::string, std::string>> submitted;      // (worker, key)
  int n = 0;
  // ssh side: script -> answer, decided by the test
  std::function<ExecResult(const Worker&, const std::string& script, const std::string* in)> rsh_fn;
  std::vector<std::pair<std::string, std::string>> rsh_calls;      // (worker, script)
  std::function<ExecResult(const std::vector<std::string>&)> git_fn;
  // clock
  double t = 0, tick = 1;                                          // each now() advances the clock by `tick`
  std::vector<std::string> messages;
  std::vector<std::string> archives;   // "worker commit12 script" of every git archive sent
  int archive_rc = 0;

  ExecResult rsh(const Worker& w, const std::string& script, const std::string* in, int) override {
    { std::lock_guard<std::mutex> l(mu); rsh_calls.push_back({w.name, script}); }
    if (rsh_fn) return rsh_fn(w, script, in);
    ExecResult r;
    r.rc = 0;
    if (script.rfind("test -f ", 0) == 0 && script.find("/.synced") != std::string::npos) {
      std::lock_guard<std::mutex> l(mu);
      auto it = trees.find(w.name);
      r.rc = (it == trees.end() || it->second) ? 0 : 1;
    }
    return r;
  }
  // the worker's farmd for srcsync: scripted by the test; unreachable by default
  std::function<FarmdReply(const Worker&, const std::string& method, const std::string& path, const std::string& body)> farmd_fn;
  std::vector<std::string> farmd_calls;                            // "worker METHOD path"
  FarmdReply farmd(const Worker& w, const std::string& method, const std::string& path, const std::string& body) override {
    { std::lock_guard<std::mutex> l(mu); farmd_calls.push_back(w.name + " " + method + " " + path); }
    if (farmd_fn) return farmd_fn(w, method, path, body);
    return FarmdReply();
  }
  ExecResult git(const std::vector<std::string>& args, const std::string*) override { if (git_fn) return git_fn(args); ExecResult r; r.rc = 1; return r; }
  ExecResult archive_to(const Worker& w, const std::string& commit, const std::string& script) override {
    std::lock_guard<std::mutex> l(mu);
    archives.push_back(w.name + " " + commit.substr(0, 12) + " " + script);
    ExecResult r; r.rc = archive_rc; return r;
  }
  std::map<std::string, double> disk;                               // worker -> disk utilization (default: unknown)
  std::map<std::string, double> cpu;                                // worker -> cpu utilization (default: unknown)
  std::map<std::string, double> mem;                                // worker -> memory utilization (default: unknown)
  Utilization utilization(const Worker& w) override {
    std::lock_guard<std::mutex> l(mu);
    Utilization u;
    auto d = disk.find(w.name); if (d != disk.end()) u.disk = d->second;
    auto m = mem.find(w.name); if (m != mem.end()) u.mem = m->second;
    auto cp = cpu.find(w.name); if (cp != cpu.end()) u.cpu = cp->second;
    return u;
  }
  long long room(const Worker& w) override {
    std::function<long long()> f;
    { std::lock_guard<std::mutex> l(mu); if (away.count(w.name)) return -1; f = room_fn[w.name]; }
    return f ? f() : 5;
  }
  Submitted submit(const Worker& w, const std::string& key, long long, const std::string&, const std::string&, const std::string& script) override {
    std::lock_guard<std::mutex> l(mu);
    Submitted s;
    if (away.count(w.name)) return s;
    if (submit_fn) return submit_fn(w, key);
    std::string id = "t" + std::to_string(++n);
    tasks[id] = {w.name, script, key};
    submitted.push_back({w.name, key});
    s.kind = Sub::Ok; s.id = id;
    return s;
  }
  std::vector<std::pair<std::string, int>> priorities;             // (key, priority) of every submit_prio
  std::vector<std::string> cancelled;                              // task ids cancelled
  Submitted submit_prio(const Worker& w, const std::string& key, long long wall, const std::string& lk, const std::string& lv, const std::string& script, int prio) override {
    { std::lock_guard<std::mutex> l(mu); priorities.push_back({key, prio}); }
    return submit(w, key, wall, lk, lv, script);
  }
  std::vector<std::map<std::string, std::string>> labelled;        // the extra labels (pool claims) of every submit_labeled, with "worker" and "key" added
  Submitted submit_labeled(const Worker& w, const std::string& key, long long wall, const std::string& lk, const std::string& lv, const std::string& script, int prio,
                           const std::map<std::string, std::string>& labels) override {
    { std::lock_guard<std::mutex> l(mu); auto m = labels; m["worker"] = w.name; m["key"] = key; labelled.push_back(m); }
    return submit_prio(w, key, wall, lk, lv, script, prio);
  }
  void cancel(const Worker&, const std::string& id) override { std::lock_guard<std::mutex> l(mu); cancelled.push_back(id); }
  TaskInfo task(const Worker& w, const std::string& id) override {
    TaskInfo ti;
    { std::lock_guard<std::mutex> l(mu); if (away.count(w.name)) return ti; }
    if (state_fn) return state_fn(w, id);
    std::string text = task_log(w, id);   // a task whose bazel failed or died is a failed task (its exit status is bazel's)
    ti.answered = true;
    bool bad = text.find("ERROR") != std::string::npos || text.find("Server terminated") != std::string::npos;
    ti.state = bad ? "failed" : "succeeded";
    ti.error = bad ? "exit status 1" : "";
    return ti;
  }
  std::string events;                                              // the build event file of every running chunk
  std::string skipped;   // what a chunk's .skipped file holds
  std::string read_from(const Worker&, const std::string& path, long long offset) override {
    if (path.size() > 8 && path.compare(path.size() - 8, 8, ".skipped") == 0) return skipped;
    return offset < static_cast<long long>(events.size()) ? events.substr(static_cast<size_t>(offset)) : "";
  }
  std::string task_log(const Worker& w, const std::string& id) override {
    if (log_fn) return log_fn(w, id);
    std::lock_guard<std::mutex> l(mu);
    const Task& tk = tasks.at(id);
    std::string key = tk.key.substr(0, tk.key.rfind("-a"));
    auto it = logs.find(tk.worker + "|" + key);
    return it == logs.end() ? "INFO: Build completed successfully, 5 total actions" : it->second;
  }
  double now() override { std::lock_guard<std::mutex> l(mu); t += tick; return t; }
  void sleep(double) override {}
  std::function<bool(std::set<std::string>*)> wait_fn;              // completion push: set, the env reports news from the workers' farmds
  bool watching(const Worker&) override { return static_cast<bool>(wait_fn); }
  bool wait(double, std::set<std::string>* finished) override { return wait_fn ? wait_fn(finished) : false; }
  void log(const std::string& line) override { std::lock_guard<std::mutex> l(mu); messages.push_back(line); }
};

inline FarmConfig make_config(std::initializer_list<std::pair<const char*, const char*>> names) {
  FarmConfig c;
  c.cache_url = "http://c";
  for (const auto& n : names) {
    Worker w;
    w.name = n.first; w.abi = n.second; w.farmd = std::string("http://x/") + n.first; w.ssh = {"ssh", n.first};
    c.workers.push_back(w);
  }
  return c;
}

inline Profile make_profile(long long jobs = 4) { Profile p; p.config = "freebsd"; p.jobs = jobs; return p; }

}  // namespace tu
