// SPDX-License-Identifier: BSD-2-Clause
#include "release_graph.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <fstream>
#include <sstream>

#include "sha256.hpp"

namespace farmd {
namespace drv {
namespace release {
namespace {
std::string join(const std::vector<std::string>& v, const std::string& sep) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
  return o;
}
void mkdir_p(const std::string& d) {
  for (size_t i = 1; i <= d.size(); i++) if (i == d.size() || d[i] == '/') mkdir(d.substr(0, i).c_str(), 0755);
}
}  // namespace

std::string graph_cache_dir() {
  const char* e = getenv("FARMCTL_CACHE_DIR");
  if (e && *e) return e;
  const char* x = getenv("XDG_CACHE_HOME");
  if (x && *x) return std::string(x) + "/farmctl";
  const char* h = getenv("HOME");
  return std::string(h ? h : ".") + "/.cache/farmctl";
}

std::set<std::string> closure_of(const std::map<std::string, std::set<std::string>>& deps, const std::vector<std::string>& roots) {
  std::set<std::string> seen;
  std::vector<std::string> stack(roots.begin(), roots.end());
  while (!stack.empty()) {
    std::string n = stack.back();
    stack.pop_back();
    if (!seen.insert(n).second) continue;
    auto it = deps.find(n);
    if (it != deps.end()) for (const auto& d : it->second) stack.push_back(d);
  }
  return seen;
}

bool acquire_graph(Env& env, const FarmConfig& cfg, const Profile& prof, const std::string& commit, const std::string& abi, const std::vector<std::string>& wanted,
                   bool closure, GraphResult* out, std::string* err) {
  std::vector<std::string> sorted = wanted;
  std::sort(sorted.begin(), sorted.end());
  sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
  std::string key = sha256_hex(commit + "|" + abi + "|" + prof.config + "|" + (closure ? "closure" : "set") + "|" + join(sorted, "\n"));
  std::string dir = graph_cache_dir(), path = dir + "/graph-" + key.substr(0, 24) + ".tsv";
  {
    std::ifstream f(path);
    if (f) {   // one node per line: label, then its dependencies, tab separated
      std::string line;
      while (std::getline(f, line)) {
        std::vector<std::string> cols;
        size_t p = 0;
        for (;;) { size_t q = line.find('\t', p); cols.push_back(line.substr(p, q == std::string::npos ? std::string::npos : q - p)); if (q == std::string::npos) break; p = q + 1; }
        if (cols.empty() || cols[0].empty()) continue;
        auto& d = out->deps[cols[0]];
        for (size_t i = 1; i < cols.size(); i++) if (!cols[i].empty()) d.insert(cols[i]);
      }
      if (!out->deps.empty()) { out->from_cache = true; return true; }
    }
  }
  const Worker* w = nullptr;
  for (const Worker& x : cfg.workers) if (x.abi == abi) { w = &x; break; }
  if (!w) { *err = "no worker of ABI " + abi; return false; }
  auto d = dirs(cfg, *w, commit);
  // No --config=freebsd-<abi>: `build:` configs are not read by `query`. A query sees every branch of a select(), so the graph of an ABI also holds the
  // nodes only the other one uses; the build skips an incompatible explicit target (--skip_incompatible_explicit_targets).
  std::string startup = "--host_jvm_args=-Dfile.encoding=UTF-8 --host_jvm_args=-Dsun.jnu.encoding=UTF-8 --output_user_root=" + d.second + "/query-" + abi;
  // Loading phase only: the query needs no toolchain and builds nothing. The rule targets (the nodes) and the dependency edges come from two queries on
  // the same server. Edges between two external repositories are dropped on the worker: only the edges that touch `//` matter and the graph is large.
  std::string script =
      "cd " + d.first + " && export PATH=$HOME/bz/bin:$PATH LANG=C.UTF-8 LC_ALL=C.UTF-8 && Q=$(mktemp) && cat > $Q && "
      "{ echo 'kind(\"rule\", deps(set('; cat $Q; echo ')))'; } > $Q.1 && { echo 'deps(set('; cat $Q; echo '))'; } > $Q.2 && "
      "echo '===RULES==='; bazel " + startup + " query --noimplicit_deps --keep_going --query_file=$Q.1 --output=label 2>/dev/null; "
      "echo '===GRAPH==='; bazel " + startup + " query --noimplicit_deps --keep_going --query_file=$Q.2 --output=graph --nograph:factored 2>/dev/null "
      "| grep ' -> ' | grep -v '^ *\"@[^\"]*\" -> \"@'; echo '===END==='; "
      "bazel " + startup + " shutdown >/dev/null 2>&1; rm -f $Q $Q.1 $Q.2";
  std::string in = join(sorted, "\n") + "\n";
  ExecResult r = env.rsh(*w, script, &in, 3600);
  size_t a = r.out.find("===RULES==="), b = r.out.find("===GRAPH==="), e = r.out.find("===END===");
  if (a == std::string::npos || b == std::string::npos || e == std::string::npos) { *err = w->name + ": the bazel query did not finish (" + std::to_string(r.rc) + "): " + r.err.substr(0, 200); return false; }
  std::set<std::string> rules = sched::parse_labels(r.out.substr(a + 10, b - a - 10));
  sched::RawGraph raw;
  sched::parse_graph(r.out.substr(b + 10, e - b - 10), &raw);
  if (rules.empty() && closure) { *err = w->name + ": the bazel query returned no targets"; return false; }
  std::set<std::string> nodes(wanted.begin(), wanted.end());
  if (closure) nodes.insert(rules.begin(), rules.end());
  out->deps = sched::restrict_graph(raw, nodes);
  mkdir_p(dir);
  std::ofstream f(path + ".tmp");
  for (const auto& kv : out->deps) { f << kv.first; for (const auto& x : kv.second) f << '\t' << x; f << '\n'; }
  f.close();
  rename((path + ".tmp").c_str(), path.c_str());
  return true;
}

bool GraphFeed::add_abi(const std::string& abi, const std::map<std::string, std::set<std::string>>& deps, const std::set<std::string>& blocking, std::string* cycle) {
  std::unique_ptr<sched::Scheduler> s(new sched::Scheduler(deps, blocking));
  if (!s->cycle().empty()) { *cycle = abi + ": " + s->cycle(); return false; }
  std::lock_guard<std::mutex> l(mu);
  sched[abi] = std::move(s);
  return true;
}

std::vector<std::string> GraphFeed::abis() {
  std::lock_guard<std::mutex> l(mu);
  std::vector<std::string> out;
  for (const auto& kv : sched) out.push_back(kv.first);
  return out;
}

std::vector<fanout::FedChunk> GraphFeed::pull(const std::string& abi, size_t want) {
  std::lock_guard<std::mutex> l(mu);
  std::vector<fanout::FedChunk> out;
  auto it = sched.find(abi);
  if (it == sched.end()) return out;
  sched::Scheduler& s = *it->second;
  auto& singles = singles_[abi];
  while (want > 0 && !singles.empty()) {   // the suspects of a chunk that failed without naming its culprit, one at a time
    std::string x = singles.front();
    singles.pop_front();
    if (!s.take_one(x)) continue;
    fanout::FedChunk f;
    f.targets = {x};
    f.priority = s.advisory(x) ? advisory_priority_ : 0;
    out.push_back(f);
    want--;
  }
  if (want > 0)
    for (auto& c : s.take(want, chunk_)) {
      fanout::FedChunk f;
      f.priority = s.advisory(c[0]) ? advisory_priority_ : 0;
      f.targets = c;
      out.push_back(f);
    }
  return out;
}

size_t GraphFeed::ready(const std::string& abi) {
  std::lock_guard<std::mutex> l(mu);
  auto it = sched.find(abi);
  return it == sched.end() ? 0 : it->second->ready();
}

void GraphFeed::done(const fanout::Chunk& c) {
  std::lock_guard<std::mutex> l(mu);
  auto it = sched.find(c.abi);
  if (it == sched.end()) return;
  sched::Scheduler& s = *it->second;
  if (c.state == "built") { s.built(c.targets); return; }
  FailInfo f;
  f.worker = c.worker ? c.worker->name : "";
  f.task = c.tid;
  if (c.failed_labels.empty()) {
    if (c.targets.size() > 1) {   // the log does not say which node failed: each is tried alone before any is called failed
      s.requeue(c.targets);
      for (const auto& t : c.targets) singles_[c.abi].push_back(t);
      return;
    }
    f.note = c.failed.empty() ? "build failed" : "build failed: " + c.failed[0];
    failed[c.abi][c.targets[0]] = f;
    s.failed(c.targets[0]);
    return;
  }
  std::set<std::string> bad(c.failed_labels.begin(), c.failed_labels.end());
  std::vector<std::string> ok;
  for (const auto& t : c.targets) if (!bad.count(t)) ok.push_back(t);
  s.built(ok);   // with --keep_going everything in the chunk that did not fail was built: the nodes of a chunk do not depend on each other
  for (const auto& b : bad) { failed[c.abi][b] = f; s.failed(b); }
}

bool GraphFeed::finished() {
  std::lock_guard<std::mutex> l(mu);
  for (const auto& kv : sched) if (!kv.second->finished()) return false;
  return true;
}

void GraphFeed::abandon(const std::string& abi, const std::string& why) {
  std::lock_guard<std::mutex> l(mu);
  auto it = sched.find(abi);
  if (it != sched.end()) it->second->block_all(why);
}

}  // namespace release
}  // namespace drv
}  // namespace farmd
