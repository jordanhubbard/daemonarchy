// SPDX-License-Identifier: BSD-2-Clause
#include "release_graph.hpp"
#include "srcsync.hpp"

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

std::map<std::string, std::set<std::string>> package_closures(const std::map<std::string, std::set<std::string>>& raw, const std::set<std::string>& nodes) {
  // labels as numbers: the closure of 6,000 nodes visits each target of the graph many times
  std::map<std::string, int> id;
  std::vector<const std::string*> name;
  auto num = [&](const std::string& l) { auto r = id.emplace(l, static_cast<int>(name.size())); if (r.second) name.push_back(&r.first->first); return r.first->second; };
  for (const auto& kv : raw) { num(kv.first); for (const auto& d : kv.second) num(d); }
  for (const auto& n : nodes) num(n);
  std::vector<std::vector<int>> adj(name.size());
  for (const auto& kv : raw) { auto& v = adj[static_cast<size_t>(id[kv.first])]; for (const auto& d : kv.second) v.push_back(id[d]); }
  std::vector<int> pkg(name.size(), -1);   // index into `pk`, -1 for a label outside the main repository
  std::vector<std::string> pk;
  std::map<std::string, int> pkid;
  for (size_t i = 0; i < name.size(); i++) {
    std::string p;
    if (!srcsync::package_of_label(*name[i], &p)) continue;
    auto r = pkid.emplace(p, static_cast<int>(pk.size()));
    if (r.second) pk.push_back(p);
    pkg[i] = r.first->second;
  }
  std::map<std::string, std::set<std::string>> out;
  std::vector<int> mark(name.size(), -1), pmark(pk.size(), -1);
  int stamp = 0;
  for (const auto& n : nodes) {
    ++stamp;
    std::vector<int> stack = {id[n]}, got;
    while (!stack.empty()) {
      int x = stack.back();
      stack.pop_back();
      if (mark[static_cast<size_t>(x)] == stamp) continue;
      mark[static_cast<size_t>(x)] = stamp;
      int p = pkg[static_cast<size_t>(x)];
      if (p >= 0 && pmark[static_cast<size_t>(p)] != stamp) { pmark[static_cast<size_t>(p)] = stamp; got.push_back(p); }
      for (int d : adj[static_cast<size_t>(x)]) stack.push_back(d);
    }
    auto& o = out[n];
    for (int p : got) o.insert(pk[static_cast<size_t>(p)]);
  }
  return out;
}

bool load_packages_file(const std::string& path, GraphResult* out) {
  std::ifstream f(path);
  if (!f) return false;
  std::string line;
  while (std::getline(f, line)) {
    size_t p = line.find('\t');
    std::string node = line.substr(0, p);
    if (node.empty()) continue;
    auto& s = out->packages[node];
    while (p != std::string::npos) {
      size_t q = line.find('\t', p + 1);
      s.insert(line.substr(p + 1, q == std::string::npos ? std::string::npos : q - p - 1));   // "" is the root package
      p = q;
    }
  }
  return !out->packages.empty();
}

bool load_graph_file(const std::string& path, GraphResult* out) {
  std::ifstream f(path);
  if (!f) return false;
  std::string line;
  while (std::getline(f, line)) {
    std::vector<std::string> cols;
    size_t p = 0;
    for (;;) { size_t q = line.find('\t', p); cols.push_back(line.substr(p, q == std::string::npos ? std::string::npos : q - p)); if (q == std::string::npos) break; p = q + 1; }
    if (cols.empty() || cols[0].empty()) continue;
    if (cols[0] == "#unresolved") { for (size_t i = 1; i < cols.size(); i++) if (!cols[i].empty()) out->unresolved.insert(cols[i]); continue; }
    auto& d = out->deps[cols[0]];
    for (size_t i = 1; i < cols.size(); i++) if (!cols[i].empty()) { d.insert(cols[i]); out->edges++; }
  }
  return !out->deps.empty();
}

const Worker* query_worker(const FarmConfig& cfg) {
  const Worker* best = nullptr;
  for (const Worker& w : cfg.workers)
    if (!best || w.mem_gib > best->mem_gib || (w.mem_gib == best->mem_gib && w.cpus > best->cpus)) best = &w;
  return best;
}

bool acquire_graph(Env& env, const FarmConfig& cfg, const Profile& prof, const std::string& commit, const std::vector<std::string>& wanted,
                   bool closure, GraphResult* out, std::string* err) {
  std::vector<std::string> sorted = wanted;
  std::sort(sorted.begin(), sorted.end());
  sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
  std::string key = sha256_hex(commit + "|" + prof.config + "|" + (closure ? "closure" : "set") + "|" + join(sorted, "\n"));
  std::string dir = graph_cache_dir(), path = dir + "/graph-" + key.substr(0, 24) + ".tsv";
  if (load_graph_file(path, out) && (!out->want_packages || load_packages_file(path + ".pkgs", out))) { out->from_cache = true; return true; }
  out->deps.clear(); out->edges = 0; out->packages.clear();   // a graph file with no packages next to it is read again when they are wanted
  const Worker* w = query_worker(cfg);
  if (!w) { *err = "no worker to run the query on"; return false; }
  out->worker = w->name;
  if (cfg.lazy_shards) {   // the query reads every package of the closure: that one worker has the whole tree (the others are given what their chunks need)
    std::string why = LazyTrees(env, cfg, commit).ensure(*w, srcsync_all_shards(cfg));
    if (!why.empty()) env.log("graph: cannot give " + w->name + " the whole tree (" + why + "); the query may fail");
  }
  auto d = dirs(cfg, *w, commit);
  // No --config=freebsd-<abi>: `build:` configs are not read by `query`. A query sees every branch of a select(), so the graph holds the nodes of both ABIs;
  // the build skips an incompatible explicit target (--skip_incompatible_explicit_targets).
  std::string startup = "--host_jvm_args=-Dfile.encoding=UTF-8 --host_jvm_args=-Dsun.jnu.encoding=UTF-8 --output_user_root=" + d.second + "/query";
  // The query has an output base of its own, never one a chunk may be using: a `bazel shutdown` there must not end somebody's build.
  // Loading phase only: the query needs no toolchain and builds nothing. The rule targets (the nodes) and the dependency edges come from two queries on
  // the same server. Labels are quoted in the query file: a `+` (libc++) is an operator otherwise. Edges between two external repositories are dropped on
  // the worker (only the edges that touch `//` matter). The queries' stderr is kept and its tail is the error message when they fail.
  std::string script =
      "cd " + d.first + " && export PATH=$HOME/bz/bin:$PATH LANG=C.UTF-8 LC_ALL=C.UTF-8 && Q=$(mktemp) && cat > $Q && "
      "{ echo 'kind(\"rule\", deps(set('; cat $Q; echo ')))'; } > $Q.1 && { echo 'deps(set('; cat $Q; echo '))'; } > $Q.2 && "
      "echo '===RULES==='; bazel " + startup + " query --noimplicit_deps --keep_going --query_file=$Q.1 --output=label 2>$Q.err1; echo \"rc=$?\" >> $Q.err1; "
      "echo '===GRAPH==='; bazel " + startup + " query --noimplicit_deps --keep_going --query_file=$Q.2 --output=graph --nograph:factored 2>$Q.err2 "
      "| grep ' -> ' | grep -v '^ *\"@[^\"]*\" -> \"@'; echo \"rc=$?\" >> $Q.err2; echo '===END==='; "
      "echo '===ERR==='; tail -c 700 $Q.err1; tail -c 700 $Q.err2; "
      "bazel " + startup + " shutdown >/dev/null 2>&1; rm -f $Q $Q.1 $Q.2 $Q.err1 $Q.err2";
  std::string in;
  for (const auto& l : sorted) in += "\"" + l + "\"\n";
  double t0 = env.now();
  ExecResult r = env.rsh(*w, script, &in, 3600);
  out->seconds = env.now() - t0;
  size_t a = r.out.find("===RULES==="), b = r.out.find("===GRAPH==="), e = r.out.find("===END==="), x = r.out.find("===ERR===");
  std::string why = x == std::string::npos ? r.err.substr(0, 300) : r.out.substr(x + 9);
  if (a == std::string::npos || b == std::string::npos || e == std::string::npos) { *err = w->name + ": the bazel query did not finish (exit " + std::to_string(r.rc) + "): " + why; return false; }
  std::set<std::string> rules = sched::parse_labels(r.out.substr(a + 10, b - a - 10));
  sched::RawGraph raw;
  sched::parse_graph(r.out.substr(b + 10, e - b - 10), &raw);
  if (rules.empty() && closure) { *err = w->name + ": the bazel query returned no targets: " + why; return false; }
  if (raw.empty() && rules.size() > 1) { *err = w->name + ": the bazel query returned " + std::to_string(rules.size()) + " targets but no dependency edges (" + std::to_string(r.out.size()) + " bytes of output): " + why; return false; }
  std::set<std::string> nodes(wanted.begin(), wanted.end());
  if (closure) nodes.insert(rules.begin(), rules.end());
  out->deps = sched::restrict_graph(raw, nodes);
  if (closure) for (const auto& l : sorted) if (!rules.count(l)) out->unresolved.insert(l);
  for (const auto& kv : out->deps) out->edges += kv.second.size();
  mkdir_p(dir);
  std::ofstream f(path + ".tmp");
  if (!out->unresolved.empty()) { f << "#unresolved"; for (const auto& l : out->unresolved) f << '\t' << l; f << '\n'; }
  for (const auto& kv : out->deps) { f << kv.first; for (const auto& y : kv.second) f << '\t' << y; f << '\n'; }
  f.close();
  rename((path + ".tmp").c_str(), path.c_str());
  if (out->want_packages) {
    std::set<std::string> ns;
    for (const auto& kv : out->deps) ns.insert(kv.first);
    out->packages = package_closures(raw, ns);
    std::ofstream pf(path + ".pkgs.tmp");
    for (const auto& kv : out->packages) { pf << kv.first; for (const auto& y : kv.second) pf << '\t' << y; pf << '\n'; }
    pf.close();
    rename((path + ".pkgs.tmp").c_str(), (path + ".pkgs").c_str());
  }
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
  FailInfo f;
  f.worker = c.worker ? c.worker->name : "";
  f.task = c.tid;
  auto note = [&](const char* ev, const std::string& label, const FailInfo& w) { if (on_node) on_node(ev, c.abi, label, w); };
  if (c.state == "built") { s.built(c.targets); for (const auto& t : c.targets) note("node_built", t, f); return; }
  if (c.failed_labels.empty()) {
    if (c.targets.size() > 1) {   // the log does not say which node failed: each is tried alone before any is called failed
      s.requeue(c.targets);
      for (const auto& t : c.targets) singles_[c.abi].push_back(t);
      return;
    }
    f.note = c.failed.empty() ? "build failed" : "build failed: " + c.failed[0];
    failed[c.abi][c.targets[0]] = f;
    s.failed(c.targets[0]);
    note("node_failed", c.targets[0], f);
    return;
  }
  std::set<std::string> bad(c.failed_labels.begin(), c.failed_labels.end());
  std::vector<std::string> ok;
  for (const auto& t : c.targets) if (!bad.count(t)) ok.push_back(t);
  s.built(ok);   // with --keep_going everything in the chunk that did not fail was built: the nodes of a chunk do not depend on each other
  for (const auto& t : ok) note("node_built", t, f);
  for (const auto& b : bad) { failed[c.abi][b] = f; s.failed(b); note("node_failed", b, f); }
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
