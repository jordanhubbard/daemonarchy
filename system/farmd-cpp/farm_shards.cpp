// SPDX-License-Identifier: BSD-2-Clause
// The farm driver's use of source shards (docs/source-shards.md): publish the commit to the object store, and have each worker's own farmd
// assemble the tree from the manifest. Replaces the srcsync adapter that ran scripts/fleet/srcsync.py through python3.
#include <unistd.h>

#include <chrono>
#include <fstream>
#include <cstdio>
#include <sstream>

#include <iostream>

#include "client.hpp"
#include "farm_args.hpp"
#include "farm_driver.hpp"
#include "release_graph.hpp"

namespace farmd {
namespace drv {
namespace {

std::string expand_home(const std::string& p) {
  if (p.rfind("~/", 0) != 0) return p;
  const char* h = getenv("HOME");
  return std::string(h ? h : "") + p.substr(1);
}

std::string trim_ws(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

std::string tail_of(const std::string& s, size_t n) { return s.size() > n ? s.substr(s.size() - n) : s; }

}  // namespace

std::string workers_lacking_v2(Env& env, const FarmConfig& c) {
  std::string old;
  for (const auto& w : c.workers) {
    if (w.farmd.empty()) continue;
    FarmdReply r = env.farmd(w, "GET", "/v1/capabilities");
    Json caps;
    std::string perr;
    if (!r.answered || r.status != 200 || !Json::parse(r.body, &caps, &perr)) continue;   // not reachable: it is left out of the run anyway
    bool v2 = false;
    for (const auto& f : caps.get("features").arr()) if (f.str() == "srcsync-v2") v2 = true;
    if (!v2) old += (old.empty() ? "" : ", ") + w.name;
  }
  return old;
}

bool prepare_shards(Env& env, FarmConfig& c, const std::string& commit, bool on_demand) {
  if (c.srcsync.is_bool() && !c.srcsync.as_bool()) return false;
  const Json& conf = c.srcsync;
  std::string ak = expand_home(conf.get("access_key_file").str("~/.config/farmd/farm-src-access-key"));
  std::string sk = expand_home(conf.get("secret_key_file").str("~/.config/farmd/farm-src-secret-key"));
  if (access(ak.c_str(), F_OK) != 0 || access(sk.c_str(), F_OK) != 0) return false;
  if (conf.has("gzip_os")) srcsync::set_gzip_os(static_cast<int>(conf.get("gzip_os").as_int(255)));
  S3Options o;
  o.endpoint = conf.get("endpoint").str("http://10.11.100.4:9100");
  o.bucket = conf.get("bucket").str("farm-src");
  o.timeout = 120;   // a shard of a large directory takes a while to upload
  std::string err;
  if (!s3_load_credentials(ak, sk, &o, &err)) { env.log("shard publish failed (" + err + "); using diffs and archives"); return false; }
  double t0 = env.now();
  Json manifest;
  std::shared_ptr<srcsync::Store> store(srcsync::make_s3_store(o).release());
  try {
    srcsync::SplitPlan plan;   // "split": false (version 1: a shard per component), or {"max_raw_mib": N, "min_raw_mib": N}
    const Json& sp = conf.get("split");
    if (sp.is_bool() && !sp.as_bool()) plan.enabled = false;
    if (sp.is_object()) {
      plan.max_raw = sp.get("max_raw_mib").as_int(plan.max_raw >> 20) << 20;
      plan.min_raw = sp.get("min_raw_mib").as_int(plan.min_raw >> 20) << 20;
    }
    if (plan.enabled) {   // a farmd that predates manifest version 2 would take a nested shard for a whole directory: publish version 1 while any worker is one
      std::string old = workers_lacking_v2(env, c);
      if (!old.empty()) { plan.enabled = false; env.log("shards: version 1 (a shard per component): the farmd of " + old + " predates manifest version 2; update it (farmctl fleet update) to get finer shards"); }
    }
    manifest = srcsync::publish(env.repo, commit, *store, "", 8, [&](const std::string& m) { env.log(m); }, plan);
  } catch (const std::exception& e) {
    env.log("shard publish failed (" + tail_of(e.what(), 200) + "); using diffs and archives");
    return false;
  }
  char msg[160];
  snprintf(msg, sizeof msg, "published %zu shards of %s in %.0f s", manifest.get("shards").arr().size(), commit.substr(0, 12).c_str(), env.now() - t0);
  env.log(msg);
  c.shards = true;
  c.lazy_shards = on_demand && conf.get("lazy").as_bool(true);   // on demand is the default; "lazy": false is the escape hatch
  c.manifest = manifest;
  c.store = store;
  c.srcsync_peers.clear();
  if (conf.has("peers")) for (const auto& p : conf.get("peers").arr()) c.srcsync_peers.push_back(p.str());
  else for (const auto& w : c.workers) if (!w.peer_url.empty()) c.srcsync_peers.push_back(w.peer_url);
  c.srcsync_mesh.clear();
  for (const auto& m : conf.get("mesh").arr()) c.srcsync_mesh.push_back(m.str());
  return true;
}

namespace {

// The last lines of a job's log, for an error message: where it had got to.
std::string log_tail(const Json& job) {
  const auto& l = job.get("log").arr();
  std::string o;
  for (size_t i = l.size() > 3 ? l.size() - 3 : 0; i < l.size(); i++) o += (o.empty() ? "" : "; ") + l[i].str();
  return o.empty() ? "" : " [job log: " + o + "]";
}

// POSTs a srcsync request to the worker's farmd and waits for its job; returns the job's result.
Json run_job(Env& env, const Worker& w, const std::string& path, const Json& req, double wait_s, double poll_s = 2) {
  FarmdReply r = env.farmd(w, "POST", path, req.dump());
  if (!r.answered) throw std::runtime_error("the worker's farmd is unreachable: " + tail_of(r.error, 200));
  if (r.status == 404 || r.status == 405) throw std::runtime_error("the worker's farmd lacks the srcsync endpoint (farmd before 1.7.4)");
  Json j;
  std::string perr;
  if ((r.status != 200 && r.status != 202) || !Json::parse(r.body, &j, &perr)) {
    Json e;
    std::string msg = Json::parse(r.body, &e, &perr) ? e.get("message").str() : "";
    throw std::runtime_error("farmd refused " + path + " (HTTP " + std::to_string(r.status) + (msg.empty() ? "" : ": " + msg) + ")");
  }
  std::string id = j.get("id").str();
  double deadline = env.now() + wait_s;
  int away = 0;
  for (;;) {
    std::string state = j.get("state").str();
    if (state == "done") return j.get("result");
    if (state == "failed") throw std::runtime_error(j.get("error").str("failed") + log_tail(j));
    if (env.now() > deadline) throw std::runtime_error("timed out waiting for " + path + " job " + id);
    env.sleep(poll_s);
    FarmdReply p = env.farmd(w, "GET", "/v1/srcsync/jobs/" + id);
    if (!p.answered) { if (++away > 5) throw std::runtime_error("the worker's farmd stopped answering: " + tail_of(p.error, 200)); continue; }
    away = 0;
    if (p.status == 404) throw std::runtime_error("farmd has no record of job " + id + " (an older farmd that restarted does not keep jobs); last seen: " + log_tail(j));
    if (!Json::parse(p.body, &j, &perr)) throw std::runtime_error("farmd answered with something that is not JSON");
  }
}

}  // namespace

Json srcsync_gc(Env& env, const Worker& w, const std::string& farm_dir, const std::string& cache, int keep) {
  Json g = Json::object();
  g["farm_dir"] = farm_dir; g["cache"] = cache; g["keep"] = static_cast<long long>(keep);
  return run_job(env, w, "/v1/srcsync/gc", g, 1800);
}

std::string shard_sync(Env& env, const FarmConfig& c, const Worker& w, const std::string& base_dir, const std::string& commit12, const std::string& base_commit12,
                       const std::set<std::string>& only) {
  if (w.farmd.empty()) throw std::runtime_error("the worker has no farmd endpoint; shards are assembled by its farmd");
  if (!c.store) throw std::runtime_error("no object store");
  // farmd takes absolute paths: ask the worker what its $HOME and workdir are
  ExecResult paths = env.rsh(w, "mkdir -p " + base_dir + " && printf '%s\\n' \"$HOME\" && cd " + base_dir + " && pwd");
  std::vector<std::string> lines;
  { std::istringstream is(paths.out); std::string l; while (std::getline(is, l)) if (!trim_ws(l).empty()) lines.push_back(trim_ws(l)); }
  if (paths.rc != 0 || lines.size() != 2) throw std::runtime_error("cannot resolve " + base_dir + " on the worker: " + tail_of(trim_ws(paths.err), 200));
  const std::string& home = lines[0];
  const std::string& dir = lines[1];
  std::string cache = home + "/bz/shards";
  // make room first: a tree is several gigabytes and a worker's disk is finite (keep the two newest, one of which is the base)
  try {
    Json g = Json::object();
    g["farm_dir"] = dir; g["cache"] = cache; g["keep"] = 2;
    run_job(env, w, "/v1/srcsync/gc", g, 1800);
  } catch (const std::exception& e) {
    if (std::string(e.what()).find("lacks the srcsync") != std::string::npos) throw;
    env.log(w.name + ": gc before the sync failed (" + tail_of(e.what(), 200) + "); going on");
  }
  std::vector<std::string> peers;
  for (const auto& u : c.srcsync_peers) if (u != w.peer_url) peers.push_back(u);
  Json req = Json::object();
  req["manifest"] = srcsync::with_urls(c.manifest, *c.store, peers, 21600, w.store_endpoint, only.empty() ? nullptr : &only);
  if (!only.empty()) { Json o = Json::array(); for (const auto& p : only) o.push(Json(p)); req["only"] = o; }
  req["tree"] = dir + "/" + commit12;
  if (!base_commit12.empty()) req["base"] = dir + "/" + base_commit12;
  req["cache"] = cache;
  // farmds that know which mesh members hold which shards: the worker's own (worker "mesh"), then any listed for the farm ("srcsync.mesh")
  Json mesh = Json::array();
  if (!w.mesh.empty()) mesh.push(Json(w.mesh));
  for (const auto& u : c.srcsync_mesh) if (!u.empty()) mesh.push(Json(u));
  req["mesh"] = mesh;
  Json st = run_job(env, w, "/v1/srcsync/assemble", req, 7200);
  std::string desc;
  for (const char* k : {"cached", "fetched", "peer", "store", "reused", "mesh", "fetched_bytes", "present", "total"}) {
    if (!st.has(k)) continue;
    desc += (desc.empty() ? "" : ", ") + std::string(k) + " " + std::to_string(st.get(k).as_int());
  }
  return "shards (" + desc + ")";
}

std::set<std::string> srcsync_all_shards(const FarmConfig& c) {
  std::set<std::string> a;
  for (const auto& e : c.manifest.get("shards").arr()) a.insert(e.get("path").str());
  return a;
}

// ---- on-demand trees -------------------------------------------------------------------------------------------------------------------------
std::set<std::string> LazyTrees::baseline_shards(const FarmConfig& c) {
  std::set<std::string> b = {".", "pkgs/.", "build", "third_party", "tools"};
  for (const auto& p : c.srcsync.get("lazy_base").arr()) if (!p.str().empty()) b.insert(p.str());
  for (const auto& s : c.lazy_extra_base) b.insert(s);   // what the repository rules read from the workspace
  return b;
}

std::set<std::string> workspace_repo_shards(const srcsync::ShardMap& map, const std::string& sysroot_manifest, const std::string& module_bazel) {
  std::set<std::string> out;
  auto has_prefix = [](const std::string& s, const std::string& d) { return s == d || s.compare(0, d.size() + 1, d + "/") == 0; };
  // @freebsd_sysroot: "F<TAB>dst<TAB>src" for every arch, "A<TAB>arch<TAB>dst<TAB>src" for one; "L" lines are links to files already named.
  std::istringstream in(sysroot_manifest);
  std::string line;
  while (std::getline(in, line)) {
    std::vector<std::string> f;
    size_t a = 0;
    for (;;) { size_t t = line.find('\t', a); f.push_back(line.substr(a, t == std::string::npos ? std::string::npos : t - a)); if (t == std::string::npos) break; a = t + 1; }
    if (f.size() >= 3 && f[0] == "F" && !f[2].empty()) out.insert(map.shard_of(f[2]));
    else if (f.size() >= 4 && f[0] == "A" && !f[3].empty()) out.insert(map.shard_of(f[3]));
  }
  // what the rule reads by name
  for (const char* p : {"pkgs/kernel/core/sys/param.h", "licenses/freebsd/COPYRIGHT", "pkgs/core/share/examples/etc/bsd-style-copyright", "build/sysroot/manifest.txt"}) out.insert(map.shard_of(p));
  // what @manifest_graph (//profiles/graph) reads: the manifests and the ports index
  for (const char* p : {"profiles/base.manifest.json", "build/ports/ports_index.json"}) out.insert(map.shard_of(p));
  // its `extras = [...]` in MODULE.bazel
  size_t r = module_bazel.find("freebsd_sysroot(");
  size_t e = r == std::string::npos ? r : module_bazel.find("extras", r);
  if (e != std::string::npos) {
    size_t lb = module_bazel.find('[', e), rb = lb == std::string::npos ? lb : module_bazel.find(']', lb);
    for (size_t q = lb; rb != std::string::npos && q < rb;) {
      size_t o = module_bazel.find('"', q);
      if (o == std::string::npos || o > rb) break;
      size_t c = module_bazel.find('"', o + 1);
      if (c == std::string::npos) break;
      out.insert(map.shard_of(module_bazel.substr(o + 1, c - o - 1)));
      q = c + 1;
    }
  }
  // @systree: every file of these, whatever a package exports
  for (const auto& p : map.paths())
    for (const char* d : {"pkgs/kernel/core", "pkgs/kernel/linuxabi", "pkgs/kernel/linuxdrv", "pkgs/drivers", "build/fetch"})
      if (has_prefix(p, d)) out.insert(p);
  return out;
}

LazyTrees::LazyTrees(Env& env, const FarmConfig& c, const std::string& commit) : env_(env), c_(c), c12_(commit.substr(0, 12)) {
  for (const auto& e : c.manifest.get("shards").arr()) size_[e.get("path").str()] = e.get("size").as_int();
  for (const auto& w : c.workers) held_[w.name] = baseline_shards(c);   // what sync_one gave every worker
}

std::set<std::string> LazyTrees::shards_for(const std::set<std::string>& closure) const {
  std::set<std::string> out = baseline_shards(c_);
  for (const auto& s : closure) if (size_.count(s)) out.insert(s);   // a shard this commit does not have (the graph is of another plan) is not needed: the build finds out, and is given the whole tree
  return out;
}

LazyTrees::Paths LazyTrees::paths(const Worker& w) {
  auto it = paths_.find(w.name);
  if (it != paths_.end()) return it->second;
  Paths p;
  ExecResult r = env_.rsh(w, "printf '%s\n' \"$HOME\" && mkdir -p " + tilde_home(w.workdir) + " && cd " + tilde_home(w.workdir) + " && pwd");
  std::vector<std::string> lines;
  { std::istringstream is(r.out); std::string l; while (std::getline(is, l)) if (!trim_ws(l).empty()) lines.push_back(trim_ws(l)); }
  if (r.rc == 0 && lines.size() == 2) { p.cache = lines[0] + "/bz/shards"; p.dir = lines[1] + "/" + c12_; p.ok = true; }
  return paths_[w.name] = p;
}

long long LazyTrees::missing_bytes(const Worker& w, const std::set<std::string>& want) const {
  long long n = 0;
  auto h = held_.find(w.name);
  for (const auto& s : want) {
    if (h != held_.end() && h->second.count(s)) continue;
    auto z = size_.find(s);
    if (z != size_.end()) n += z->second;
  }
  return n;
}

// One extend job. wait: poll it to the end; otherwise return as soon as it is started (job_id says which).
std::string LazyTrees::run(const Worker& w, const std::set<std::string>& want, bool wait, std::string* job_id) {
  Paths p = paths(w);
  if (!p.ok) return "cannot resolve the tree path on " + w.name;
  std::set<std::string> need;
  auto h = held_.find(w.name);
  for (const auto& s : want) if (h == held_.end() || !h->second.count(s)) need.insert(s);
  std::vector<std::string> peers;
  for (const auto& u : c_.srcsync_peers) if (u != w.peer_url) peers.push_back(u);
  Json req = Json::object();
  Json trimmed = Json::object();   // only the entries it needs (~110 bytes each, with their URLs), and how many the commit has: the whole manifest is 2,000 entries
  Json entries = Json::array();
  for (const auto& e : c_.manifest.get("shards").arr()) if (need.count(e.get("path").str())) entries.push(e);
  trimmed["shards"] = entries;
  trimmed["total"] = static_cast<long long>(c_.manifest.get("shards").arr().size());
  req["manifest"] = srcsync::with_urls(trimmed, *c_.store, peers, 21600, w.store_endpoint);
  req["tree"] = p.dir;
  req["cache"] = p.cache;
  req["extend"] = true;
  Json o = Json::array();
  for (const auto& s : need) o.push(Json(s));
  req["only"] = o;
  Json mesh = Json::array();
  if (!w.mesh.empty()) mesh.push(Json(w.mesh));
  for (const auto& u : c_.srcsync_mesh) if (!u.empty()) mesh.push(Json(u));
  req["mesh"] = mesh;
  try {
    if (!wait) {
      FarmdReply r = env_.farmd(w, "POST", "/v1/srcsync/assemble", req.dump());
      Json j;
      std::string perr;
      if (!r.answered || (r.status != 200 && r.status != 202) || !Json::parse(r.body, &j, &perr)) return "farmd did not take the prefetch";
      *job_id = j.get("id").str();
      return "";
    }
    Json st = run_job(env_, w, "/v1/srcsync/assemble", req, 1800, 0.5);
    fetched_bytes += st.get("fetched_bytes").as_int();
    auto& hs = held_[w.name];
    hs.insert(need.begin(), need.end());
    return "";
  } catch (const std::exception& e) {
    return tail_of(e.what(), 200);
  }
}

// Waits for the prefetch in flight on the worker (up to wait_s) and records what it brought. false: still running.
bool LazyTrees::settle(const Worker& w, double wait_s) {
  auto it = inflight_.find(w.name);
  if (it == inflight_.end()) return true;
  double end = env_.now() + wait_s;
  for (;;) {
    FarmdReply r = env_.farmd(w, "GET", "/v1/srcsync/jobs/" + it->second.id);
    Json j;
    std::string perr;
    if (r.answered && r.status == 200 && Json::parse(r.body, &j, &perr)) {
      std::string state = j.get("state").str();
      if (state == "done") {
        fetched_bytes += j.get("result").get("fetched_bytes").as_int();
        auto& hs = held_[w.name];
        hs.insert(it->second.want.begin(), it->second.want.end());
        inflight_.erase(it);
        return true;
      }
      if (state == "failed") { inflight_.erase(it); return true; }   // not held: the next ensure asks again and reports the error
    } else if (r.answered && r.status == 404) { inflight_.erase(it); return true; }
    if (env_.now() >= end) return false;
    env_.sleep(0.5);
  }
}

std::string LazyTrees::ensure(const Worker& w, const std::set<std::string>& want) {
  ensure_calls++;
  settle(w, 120);
  if (missing_bytes(w, want) == 0) {
    bool all = true;
    auto h = held_.find(w.name);
    for (const auto& s : want) if (h == held_.end() || !h->second.count(s)) { all = false; break; }
    if (all) { ensure_skipped++; return ""; }
  }
  return run(w, want, true, nullptr);
}

void LazyTrees::prefetch(const Worker& w, const std::vector<const std::set<std::string>*>& queue) {
  if (inflight_.count(w.name) && !settle(w, 0)) return;   // one at a time per worker
  long long flying = 0;
  for (const auto& kv : inflight_) flying += kv.second.bytes;
  if (flying >= inflight_cap) return;
  std::set<std::string> need;
  long long bytes = 0;
  for (const std::set<std::string>* want : queue) {
    std::set<std::string> add;
    long long b = 0;
    auto h = held_.find(w.name);
    for (const auto& s : *want) {
      if ((h != held_.end() && h->second.count(s)) || need.count(s)) continue;
      add.insert(s);
      auto z = size_.find(s);
      if (z != size_.end()) b += z->second;
    }
    if (bytes + b > prefetch_bytes) break;   // this one does not fit, so none behind it is fetched ahead of it
    need.insert(add.begin(), add.end());
    bytes += b;
  }
  if (need.empty()) return;
  std::string id;
  if (!run(w, need, false, &id).empty() || id.empty()) return;
  inflight_[w.name] = {id, need, bytes};
  prefetch_calls++;
}

}  // namespace drv

// ---- farmctl srcsync ------------------------------------------------------------------------------------------------------------------------
namespace {
const char* kSrcsyncUsage =
    "usage: farmctl srcsync publish --commit REF [--repo DIR] [--store s3|DIR] [--endpoint URL] [--bucket B] [--access-key-file F] [--secret-key-file F] [--cache DIR] [--gzip-os N] [--no-split] [--split-max-mib N] [--split-min-mib N]\n"
    "                       fetch   --dest TREE --cache DIR [--base TREE] [--jobs N] [--mesh URL ...] [--only SHARD ...] [--extend]   (the manifest, with URLs, on stdin)\n"
    "                       shards  --manifest FILE [--loads FILE]   (labels, one per line, as `bazel query 'deps(L)' --output=label` prints them, on stdin)\n"
    "                       gc      --farm-dir DIR --cache DIR [--keep N] [--min-age SECONDS]\n"
    "  publish  cut a commit into content-addressed shards, upload the ones the store lacks, write the manifest (docs/source-shards.md)\n"
    "  fetch    assemble a tree from a manifest here (farmd does the same for a worker: POST /v1/srcsync/assemble); --only takes just those shards (a partial tree,\n"
    "           .synced-partial), --extend adds them to the tree already at --dest\n"
    "  shards   the shards (and compressed bytes) a build of those labels needs, with the baseline: what `farmctl build` gives a worker for them\n"
    "  gc       drop old trees (keeping the newest, and those a task of the local farmd builds in) and the shards only they used\n";
}  // namespace

int srcsync_main(const std::vector<std::string>& args) {
  if (args.empty() || args[0] == "--help" || args[0] == "-h") { fputs(kSrcsyncUsage, args.empty() ? stderr : stdout); return args.empty() ? 2 : 0; }
  const std::string cmd = args[0];
  std::vector<std::string> rest(args.begin() + 1, args.end());
  ParsedArgs a;
  std::string err;
  auto log = [](const std::string& m) { fprintf(stderr, "%s\n", m.c_str()); };
  auto now = [] { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); };
  try {
    if (cmd == "publish") {
      if (!parse_args(rest, {"repo", "commit", "store", "endpoint", "bucket", "access-key-file", "secret-key-file", "cache", "gzip-os", "split-max-mib", "split-min-mib"}, {"no-split"}, false, &a, &err) || a.get("commit").empty()) {
        fprintf(stderr, "farmctl: %s\n%s", err.empty() ? "srcsync publish needs --commit" : err.c_str(), kSrcsyncUsage);
        return 2;
      }
      if (a.has("gzip-os")) srcsync::set_gzip_os(atoi(a.get("gzip-os").c_str()));
      std::string repo = a.get("repo");
      if (repo.empty()) { ExecResult r = exec_capture({"git", "rev-parse", "--show-toplevel"}); repo = r.rc == 0 ? drv::trim_ws(r.out) : "."; }
      std::unique_ptr<srcsync::Store> store;
      std::string which = a.get("store", "s3");
      if (which == "s3") {
        S3Options o;
        o.endpoint = a.get("endpoint", "http://10.11.100.4:9100");
        o.bucket = a.get("bucket", "farm-src");
        o.timeout = 120;
        if (!s3_load_credentials(drv::expand_home(a.get("access-key-file", "~/.config/farmd/farm-src-access-key")), drv::expand_home(a.get("secret-key-file", "~/.config/farmd/farm-src-secret-key")), &o, &err)) {
          fprintf(stderr, "farmctl: %s\n", err.c_str());
          return 1;
        }
        store = srcsync::make_s3_store(o);
      } else store = srcsync::make_dir_store(drv::expand_home(which));
      double t0 = now();
      srcsync::SplitPlan plan;
      plan.enabled = !a.has("no-split");
      if (a.has("split-max-mib")) plan.max_raw = atoll(a.get("split-max-mib").c_str()) << 20;
      if (a.has("split-min-mib")) plan.min_raw = atoll(a.get("split-min-mib").c_str()) << 20;
      Json m = srcsync::publish(repo, a.get("commit"), *store, drv::expand_home(a.get("cache")), 8, log, plan);
      long long bytes = 0;
      for (const auto& e : m.get("shards").arr()) bytes += e.get("size").as_int();
      Json o = Json::object();
      o["commit"] = m.get("commit"); o["shards"] = static_cast<long long>(m.get("shards").arr().size()); o["bytes"] = bytes;
      o["seconds"] = static_cast<double>(static_cast<long long>((now() - t0) * 10)) / 10;
      printf("%s\n", o.dump().c_str());
      return 0;
    }
    if (cmd == "shards") {
      if (!parse_args(rest, {"manifest", "loads"}, {}, false, &a, &err) || a.get("manifest").empty()) {
        fprintf(stderr, "farmctl: %s\n%s", err.empty() ? "srcsync shards needs --manifest" : err.c_str(), kSrcsyncUsage);
        return 2;
      }
      std::ifstream mf(drv::expand_home(a.get("manifest")));
      std::stringstream ms;
      ms << mf.rdbuf();
      Json manifest;
      if (!Json::parse(ms.str(), &manifest, &err)) { fprintf(stderr, "farmctl: the manifest is not JSON: %s\n", err.c_str()); return 1; }
      srcsync::check_manifest(manifest);
      srcsync::ShardMap map(manifest);
      std::map<std::string, std::set<std::string>> loads;   // package -> the .bzl labels its BUILD file loads (the "B"/"L" lines the release query prints)
      if (a.has("loads")) { std::ifstream lf(drv::expand_home(a.get("loads"))); std::stringstream ls; ls << lf.rdbuf(); loads = drv::release::parse_loads(ls.str()); }
      std::set<std::string> dirs;   // the directory of every label's package and of the file it names (a rule's name has no slash and adds nothing)
      std::string line;
      while (std::getline(std::cin, line)) {
        std::string pkg;
        if (!srcsync::package_of_label(drv::trim_ws(line), &pkg)) continue;
        dirs.insert(pkg);
        auto lo = loads.find(pkg);
        if (lo != loads.end()) for (const auto& bz : lo->second) {
          std::string bp;
          size_t c = bz.find(':');
          if (srcsync::package_of_label(bz, &bp) && c != std::string::npos) { std::string f = bp.empty() ? bz.substr(c + 1) : bp + "/" + bz.substr(c + 1); size_t sl = f.rfind('/'); dirs.insert(sl == std::string::npos ? "" : f.substr(0, sl)); }
        }
        size_t colon = line.find(':');
        if (colon != std::string::npos) { std::string f = pkg.empty() ? line.substr(colon + 1) : pkg + "/" + line.substr(colon + 1); size_t sl = f.rfind('/'); if (sl != std::string::npos) dirs.insert(f.substr(0, sl)); }
      }
      std::set<std::string> want = map.working_set(dirs);
      for (const char* b : {"build", "third_party", "tools"}) want.insert(b);
      long long bytes = 0, total = 0;
      Json list = Json::array();
      for (const auto& e : manifest.get("shards").arr()) {
        total += e.get("size").as_int();
        if (want.count(e.get("path").str())) { bytes += e.get("size").as_int(); list.push(e.get("path")); }
      }
      Json o = Json::object();
      o["shards"] = list; o["count"] = static_cast<long long>(list.arr().size()); o["bytes"] = bytes; o["tree_shards"] = static_cast<long long>(manifest.get("shards").arr().size()); o["tree_bytes"] = total;
      printf("%s\n", o.dump().c_str());
      return 0;
    }
    if (cmd == "fetch") {
      if (!parse_args(rest, {"dest", "cache", "base", "jobs", "mesh", "only"}, {"extend"}, false, &a, &err) || a.get("dest").empty() || a.get("cache").empty()) {
        fprintf(stderr, "farmctl: %s\n%s", err.empty() ? "srcsync fetch needs --dest and --cache" : err.c_str(), kSrcsyncUsage);
        return 2;
      }
      std::stringstream ss;
      ss << std::cin.rdbuf();
      Json manifest;
      if (!Json::parse(ss.str(), &manifest, &err)) { fprintf(stderr, "farmctl: the manifest on stdin is not JSON: %s\n", err.c_str()); return 1; }
      srcsync::FetchOptions o;
      o.dest = drv::expand_home(a.get("dest")); o.cache = drv::expand_home(a.get("cache")); o.base = drv::expand_home(a.get("base"));
      o.jobs = atoi(a.get("jobs", "8").c_str());
      o.mesh = a.all("mesh");
      for (const auto& p : a.all("only")) o.only.insert(p);
      o.extend = a.has("extend");
      o.log = log;
      double t0 = now();
      Json st = srcsync::fetch(manifest, o);
      st["seconds"] = static_cast<double>(static_cast<long long>((now() - t0) * 10)) / 10;
      printf("%s\n", st.dump().c_str());
      return 0;
    }
    if (cmd == "gc") {
      if (!parse_args(rest, {"farm-dir", "cache", "keep", "min-age"}, {}, false, &a, &err) || a.get("farm-dir").empty() || a.get("cache").empty()) {
        fprintf(stderr, "farmctl: %s\n%s", err.empty() ? "srcsync gc needs --farm-dir and --cache" : err.c_str(), kSrcsyncUsage);
        return 2;
      }
      srcsync::GcOptions o;
      o.farm_dir = drv::expand_home(a.get("farm-dir")); o.cache = drv::expand_home(a.get("cache"));
      o.keep = atoi(a.get("keep", "2").c_str());
      o.min_age = atoll(a.get("min-age", "1800").c_str());
      o.log = log;
      Json tasks = Json::object(), all = Json::array();
      FarmClient fc(default_local_endpoint(), "", 5);
      for (const char* st : {"running", "queued"}) {
        Reply r = fc.list(st, "", 500);
        if (r.ok()) for (const auto& t : r.body.get("tasks").arr()) {
          all.push(t);
          for (const auto& a : t.get("args").arr()) o.task_args.push_back(a.str());
        }
      }
      tasks["tasks"] = all;
      o.busy = srcsync::busy_trees(o.farm_dir, tasks);
      printf("%s\n", srcsync::gc(o).dump().c_str());
      return 0;
    }
  } catch (const std::exception& e) {
    fprintf(stderr, "farmctl: srcsync %s: %s\n", cmd.c_str(), e.what());
    return 1;
  }
  fprintf(stderr, "farmctl: unknown srcsync command '%s'\n%s", cmd.c_str(), kSrcsyncUsage);
  return 2;
}

}  // namespace farmd
