// SPDX-License-Identifier: BSD-2-Clause
#include "release_graph.hpp"
#include "srcsync.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>

#include "release_verify.hpp"
#include "sha256.hpp"
#include "system/common/posix.hpp"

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

std::map<std::string, std::set<std::string>> shard_closures(const std::map<std::string, std::set<std::string>>& raw, const std::set<std::string>& nodes,
                                                            const srcsync::ShardMap& map, const std::set<std::string>* rules,
                                                            const std::map<std::string, std::set<std::string>>* loads) {
  // labels as numbers: the closure of 6,000 nodes visits each target of the graph many times
  std::map<std::string, int> id;
  std::vector<const std::string*> name;
  auto num = [&](const std::string& l) { auto r = id.emplace(l, static_cast<int>(name.size())); if (r.second) name.push_back(&r.first->first); return r.first->second; };
  for (const auto& kv : raw) { num(kv.first); for (const auto& d : kv.second) num(d); }
  for (const auto& n : nodes) num(n);
  std::vector<std::vector<int>> adj(name.size());
  for (const auto& kv : raw) { auto& v = adj[static_cast<size_t>(id[kv.first])]; for (const auto& d : kv.second) v.push_back(id[d]); }
  std::vector<std::string> sh;   // shard numbers
  std::map<std::string, int> shid;
  auto shard_no = [&](const std::string& s) { auto r = shid.emplace(s, static_cast<int>(sh.size())); if (r.second) sh.push_back(s); return r.first->second; };
  std::vector<std::vector<int>> own(name.size());   // the shard of the package's BUILD file, of the file the label names, and of the .bzl files the BUILD file loads
  for (size_t i = 0; i < name.size(); i++) {
    std::string p;
    const std::string& l = *name[i];
    if (!srcsync::package_of_label(l, &p)) continue;   // outside the main repository
    own[i].push_back(shard_no(map.shard_of_dir(p)));
    size_t colon = l.find(':');
    if (rules && colon != std::string::npos && !rules->count(l)) own[i].push_back(shard_no(map.shard_of(p.empty() ? l.substr(colon + 1) : p + "/" + l.substr(colon + 1))));
    if (loads) {
      auto lo = loads->find(p);
      if (lo != loads->end()) for (const auto& bz : lo->second) {
        std::string bp;
        size_t c = bz.find(':');
        if (!srcsync::package_of_label(bz, &bp) || c == std::string::npos) continue;   // @repo//...: not in this tree
        own[i].push_back(shard_no(map.shard_of(bp.empty() ? bz.substr(c + 1) : bp + "/" + bz.substr(c + 1))));
      }
    }
  }
  std::map<std::string, std::set<std::string>> out;
  std::vector<int> mark(name.size(), -1), smark(sh.size(), -1);
  int stamp = 0;
  for (const auto& n : nodes) {
    ++stamp;
    std::vector<int> stack = {id[n]}, got;
    while (!stack.empty()) {
      int x = stack.back();
      stack.pop_back();
      if (mark[static_cast<size_t>(x)] == stamp) continue;
      mark[static_cast<size_t>(x)] = stamp;
      for (int s : own[static_cast<size_t>(x)]) if (smark[static_cast<size_t>(s)] != stamp) { smark[static_cast<size_t>(s)] = stamp; got.push_back(s); }
      for (int d : adj[static_cast<size_t>(x)]) stack.push_back(d);
    }
    auto& o = out[n];
    for (int s : got) o.insert(sh[static_cast<size_t>(s)]);
  }
  return out;
}

std::map<std::string, std::set<std::string>> parse_loads(const std::string& text) {
  std::map<std::string, std::set<std::string>> out;
  std::istringstream is(text);
  std::string line, pkg;
  bool have = false;
  while (std::getline(is, line)) {
    if (line.size() < 3) continue;
    if (line[0] == 'B' && line[1] == ' ') {   // "B //pkgs/ftp/curl:BUILD.bazel"
      have = srcsync::package_of_label(line.substr(2), &pkg);
      if (have) out[pkg];
    } else if (line[0] == 'L' && line[1] == ' ' && have) out[pkg].insert(line.substr(2));
  }
  return out;
}

std::vector<std::string> extract_query_errors(const std::string& text, size_t max) {
  std::vector<std::string> out;
  std::set<std::string> seen;
  std::istringstream is(text);
  std::string l;
  while (std::getline(is, l) && out.size() < max) {
    size_t a = l.find("ERROR:");
    if (a == std::string::npos) continue;
    std::string e = l.substr(a + 6);
    size_t b = e.find_first_not_of(" \t"), c = e.find_last_not_of(" \t\r");
    if (b == std::string::npos) continue;
    e = e.substr(b, c - b + 1);
    for (char& ch : e) if (ch == '\t') ch = ' ';
    if (seen.insert(e).second) out.push_back(e);
  }
  return out;
}

std::string shards_file_for(const std::string& graph_path, const srcsync::ShardMap& map) {
  std::string j;
  for (const auto& p : map.paths()) j += p + "\n";
  return graph_path + ".shards-" + sha256_hex(j).substr(0, 12);   // another plan (another commit's shards) has other shards: its own file
}

bool load_shards_file(const std::string& path, GraphResult* out) {
  std::ifstream f(path);
  if (!f) return false;
  std::string line;
  while (std::getline(f, line)) {
    size_t p = line.find('\t');
    std::string node = line.substr(0, p);
    if (node.empty()) continue;
    auto& s = out->shards[node];
    while (p != std::string::npos) {
      size_t q = line.find('\t', p + 1);
      s.insert(line.substr(p + 1, q == std::string::npos ? std::string::npos : q - p - 1));
      p = q;
    }
  }
  return !out->shards.empty();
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
    if (cols[0] == "#error") { for (size_t i = 1; i < cols.size(); i++) if (!cols[i].empty()) out->query_errors.push_back(cols[i]); continue; }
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
                   bool closure, GraphResult* out, std::string* err, const std::string& abi) {
  std::vector<std::string> sorted = wanted;
  std::sort(sorted.begin(), sorted.end());
  sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
  std::string key = sha256_hex(commit + "|" + prof.config + "|" + (closure ? "closure" : "set") + "|" + join(sorted, "\n") + (abi.empty() ? "" : "|cquery2|" + abi));
  std::string dir = graph_cache_dir(), path = dir + "/graph-" + key.substr(0, 24) + ".tsv";
  const std::string shards_path = out->shard_map ? shards_file_for(path, *out->shard_map) : "";
  if (load_graph_file(path, out) && (!out->shard_map || load_shards_file(shards_path, out))) { out->from_cache = true; out->file = path; return true; }
  out->deps.clear(); out->edges = 0; out->shards.clear();   // a graph file with no shard closures next to it is read again when they are wanted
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
  // The union graph (default): `query`. Per ABI (--abi-graph): `cquery` under the platform of the ABI, as the workers build (--config=freebsd-<abi> sets the host
  // platform, and the target platform follows it); cquery prints each node with its configuration, "//a:b (abc123)", which the parsers cut (sched.hpp), so the
  // same label under two configurations (target and exec) is one node.
  std::string plat = "//build/platforms:freebsd_" + abi;
  std::string verb = abi.empty() ? "query --noimplicit_deps" : "cquery --config=" + prof.config + " --platforms=" + plat + " --host_platform=" + plat;
  std::string script =
      "cd " + d.first + " && export PATH=$HOME/bz/bin:$PATH LANG=C.UTF-8 LC_ALL=C.UTF-8 && Q=$(mktemp) && cat > $Q && "
      "{ echo 'kind(\"rule\", deps(set('; cat $Q; echo ')))'; } > $Q.1 && { echo 'deps(set('; cat $Q; echo '))'; } > $Q.2 && { echo 'buildfiles(deps(set('; cat $Q; echo ')))'; } > $Q.3 && "
      "echo '===RULES==='; bazel " + startup + " " + verb + " --keep_going --query_file=$Q.1 --output=label_kind 2>$Q.err1; echo \"rc=$?\" >> $Q.err1; "
      "echo '===GRAPH==='; bazel " + startup + " " + verb + " --keep_going --query_file=$Q.2 --output=graph --nograph:factored 2>$Q.err2 "
      "| grep ' -> ' | grep -v '^ *\"@[^\"]*\" -> \"@'; echo \"rc=$?\" >> $Q.err2; echo '===END==='; "
      "echo '===LOADS==='; if " + std::string(out->shard_map ? "true" : "false") + "; then bazel " + startup + " query --noimplicit_deps --keep_going --query_file=$Q.3 --output=xml 2>/dev/null "
      "| sed -n -e 's|^ *<source-file .*name=\"\\([^\"]*\\)\" package_contains_errors.*|B \\1|p' -e 's|^ *<load name=\"\\([^\"]*\\)\"/>|L \\1|p'; fi; echo '===LEND==='; "
      "echo '===ERR==='; tail -c 700 $Q.err1; tail -c 700 $Q.err2; echo '===ERRORS==='; grep -h 'ERROR:' $Q.err1 $Q.err2 | sort -u | head -80; "
      "bazel " + startup + " shutdown >/dev/null 2>&1; rm -f $Q $Q.1 $Q.2 $Q.3 $Q.err1 $Q.err2";
  std::string in;
  for (const auto& l : sorted) in += "\"" + l + "\"\n";
  double t0 = env.now();
  ExecResult r = env.rsh(*w, script, &in, 3600);
  out->seconds = env.now() - t0;
  size_t a = r.out.find("===RULES==="), b = r.out.find("===GRAPH==="), e = r.out.find("===END==="), x = r.out.find("===ERR===");
  size_t xe = r.out.find("===ERRORS===");
  std::string why = x == std::string::npos ? r.err.substr(0, 300) : r.out.substr(x + 9, xe == std::string::npos ? std::string::npos : xe - x - 9);
  if (xe != std::string::npos) out->query_errors = extract_query_errors(r.out.substr(xe + 12));
  if (a == std::string::npos || b == std::string::npos || e == std::string::npos) { *err = w->name + ": the bazel query did not finish (exit " + std::to_string(r.rc) + "): " + why; return false; }
  // `kind rule //x:y`, or a bare label: platforms, config_settings, toolchain() and flags configure the build and are not work, so not nodes (an edge looks through them).
  std::set<std::string> rules;
  {
    std::string rtext = r.out.substr(a + 10, b - a - 10);
    rules = sched::parse_labels(rtext);
    for (const auto& kv : parse_label_kinds(rtext)) if (!is_configuration_kind(kv.second)) rules.insert(kv.first);
    for (const auto& kv : parse_label_kinds(rtext)) if (is_configuration_kind(kv.second)) rules.erase(kv.first);
  }
  std::map<std::string, std::set<std::string>> loads;   // the .bzl files each package's BUILD file loads (a source file's shard must be had too), for the shard closures
  { size_t la = r.out.find("===LOADS==="), le = r.out.find("===LEND==="); if (la != std::string::npos && le != std::string::npos && le > la) loads = parse_loads(r.out.substr(la + 10, le - la - 10)); }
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
  dposix::WriteOptions wopt;
  wopt.fsync_file = false;
  {
    std::ostringstream f;
    for (const auto& e : out->query_errors) f << "#error\t" << e << '\n';
    if (!out->unresolved.empty()) { f << "#unresolved"; for (const auto& l : out->unresolved) f << '\t' << l; f << '\n'; }
    for (const auto& kv : out->deps) { f << kv.first; for (const auto& y : kv.second) f << '\t' << y; f << '\n'; }
    (void)dposix::write_file_atomic(path, f.str(), wopt);
  }
  out->file = path;
  if (out->shard_map) {
    std::set<std::string> ns;
    for (const auto& kv : out->deps) ns.insert(kv.first);
    out->shards = shard_closures(raw, ns, *out->shard_map, &rules, &loads);
    std::ostringstream pf;
    for (const auto& kv : out->shards) { pf << kv.first; for (const auto& y : kv.second) pf << '\t' << y; pf << '\n'; }
    (void)dposix::write_file_atomic(shards_path, pf.str(), wopt);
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
    f.note = !c.error.empty() ? c.error : c.failed.empty() ? "build failed" : "build failed: " + c.failed[0];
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

std::function<bool(const std::string&, const std::vector<std::string>&, std::set<std::string>*)> closure_shards_fn(std::map<std::string, ClosureShards> by_abi, ClosureShards any) {
  auto a = std::make_shared<std::map<std::string, ClosureShards>>(std::move(by_abi));
  auto u = std::make_shared<ClosureShards>(std::move(any));
  return [a, u](const std::string& abi, const std::vector<std::string>& labels, std::set<std::string>* out) {
    auto it = a->find(abi);
    const ClosureShards& m = it != a->end() ? it->second : *u;
    std::set<std::string> got;
    for (const auto& l : labels) {
      auto f = m.find(l);
      if (f == m.end()) return false;   // a label the query did not know: the whole tree
      got.insert(f->second.begin(), f->second.end());
    }
    out->insert(got.begin(), got.end());
    return true;
  };
}

}  // namespace release
}  // namespace drv
}  // namespace farmd
