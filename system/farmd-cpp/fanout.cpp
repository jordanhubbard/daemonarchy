// SPDX-License-Identifier: BSD-2-Clause
// `farmctl fanout`: 1:n fan-out of a Bazel build over the farm (was scripts/fleet/fanout.py): submit many small jobs, let each worker refuse by its
// own measurements, retry elsewhere, collect.
//
//   farmctl fanout --config FARM.json --commit REF --targets FILE [--abis amd64,aarch64] [--chunk 100] [--retries 2] [--report FILE]
//
// This is what `make buildworld` and the build of all ports map onto (docs/roadmap/farm-submission-collection.md). The target list is cut into
// chunks; each chunk is built once per ABI. The driver
//   - puts the tree of COMMIT on every reachable worker first (srcsync shards, peers, diffs), so no job can start on a worker that lacks it;
//   - places a chunk on the worker that reports the most room, and only on one that is accepting: a worker that answers "reject" (its own CPU,
//     memory, disk I/O or queue pressure) is simply not asked again until it says it has room;
//   - treats a worker that stops answering as away: its running chunks are queued again for the others (a worker that comes back is used again);
//   - retries a chunk that died of the infrastructure (a killed Bazel server, a missing tree) on another worker, up to --retries times, and reports
//     a chunk that failed to build as failed (a real build error is not retried);
//   - exits 0 only when every chunk built on every ABI.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <deque>
#include <fstream>
#include <memory>
#include <regex>
#include <sstream>
#include <thread>

#include "farm_args.hpp"
#include "farm_driver.hpp"
#include "host_reqs.hpp"
#include "package_gate.hpp"
#include "steps.hpp"
#include "farm_reap.hpp"
#include "scheduler.hpp"

namespace farmd {
namespace drv {
namespace fanout {
namespace {

std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
  char b[2048];
  va_list ap;
  va_start(ap, f);
  vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  return b;
}
std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::string head(const std::string& s, size_t n) { return s.size() > n ? s.substr(0, n) : s; }
std::string join(const std::vector<std::string>& v, const std::string& sep) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
  return o;
}

// The failures of the infrastructure rather than of a build: a Bazel server killed (the kernel, out of swap), a missing tree, the network, a full disk.
const std::vector<std::string>& infra_patterns() {
  static const std::vector<std::string> p = {
      "Server terminated abruptly", "No such file or directory", "Connection refused", "Connection timed out", "Disc quota", "out of swap", "unreachable",
      "Broken pipe", "Unknown host", "Error accessing registry", "Temporary failure in name resolution", "Could not resolve host",
      "still trying to connect to local Bazel server",
      // a flaky network while a source is fetched (a urllib or Bazel downloader error), not a build error
      "urlopen error", "URLError", "Network is unreachable", "timed out", "HTTP Error 5", "Connection reset", "ConnectionResetError", "Error downloading", "Failed to fetch",
      "rctx.download"};
  return p;
}

// Package names of "Building upstream package NAME (kind) failed" lines.
std::vector<std::string> failed_packages(const std::string& text) {
  static const std::regex re("Building upstream package (\\S+) \\(\\w+\\) failed");
  std::vector<std::string> out;
  std::istringstream is(text);
  std::string line;
  while (std::getline(is, line)) {
    if (line.find("Building upstream package ") == std::string::npos) continue;
    for (std::sregex_iterator it(line.begin(), line.end(), re), end; it != end; ++it) out.push_back((*it)[1].str());
  }
  return out;
}

// "cd: ...: No such file or directory" on one line: the tree vanished from the worker.
bool cd_missing(const std::string& text) {
  std::istringstream is(text);
  std::string line;
  while (std::getline(is, line)) {
    size_t p = line.find("cd: ");
    if (p != std::string::npos && line.find("No such file or directory", p + 4) != std::string::npos) return true;
  }
  return false;
}

// Bazel could not find a package: with an on-demand tree (srcsync.lazy) that means a shard was not in the chunk's working set.
bool package_missing(const std::string& text) {
  for (const char* p : {"no such package", "BUILD file not found", "Unable to find package for", "missing input file", "not declared in package"})   // the last: a glob that did not see a file because its shard is not here
    if (text.find(p) != std::string::npos) return true;
  return false;
}

// 1: the worker has the tree of the commit (the farm driver writes .synced last), 0: it does not, -1: it cannot be asked.
int has_tree(Env& env, const FarmConfig& c, const Worker& w, const std::string& c12) {
  if (w.ssh.empty()) return 1;   // no ssh path configured: nothing to check with
  const std::string tree = dirs(c, w, c12).first;
  ExecResult r = env.rsh(w, "test -f " + tree + "/.synced" + (c.lazy_shards ? " || test -f " + tree + "/.synced-partial" : ""), nullptr, 45);
  if (r.timed_out) return -1;
  return r.rc == 0 ? 1 : (r.rc == 1 ? 0 : -1);
}

// f(item) for every item at once, each in its own thread: one slow or silent worker must not hold up the questions to the others.
template <class T, class F>
auto par(const std::vector<T>& items, F f) -> std::vector<decltype(f(items[0]))> {
  std::vector<decltype(f(items[0]))> out(items.size());
  std::vector<std::thread> th;
  for (size_t i = 0; i < items.size(); i++) th.emplace_back([&, i] { out[i] = f(items[i]); });
  for (auto& t : th) t.join();
  return out;
}

}  // namespace

std::string find_infra(const std::string& text) {
  size_t best = std::string::npos;
  std::string which;
  for (const auto& p : infra_patterns()) {
    size_t at = text.find(p);
    if (at != std::string::npos && at < best) { best = at; which = p; }
  }
  return which;
}

double chunk_memory_gib(const Worker& w) {
  // What one chunk's Bazel may use: the cap build_script gives it (--local_resources=memory=HOST_RAM*0.7/slots).
  return w.mem_gib > 0 ? w.mem_gib * 0.7 / static_cast<double>(std::max(1LL, slots(w))) : 4.2;
}

long long slot_limit(const Worker& w, double mem_utilization) {
  // With memory measurements (farmd's status.utilization.mem) the static cap is looser, a server per 4 GiB, and placement follows what is free now;
  // without them it is the conservative one server per 6 GiB. fanout_slots in the worker's config overrides either.
  if (w.fanout_slots > 0) return w.fanout_slots;
  if (mem_utilization >= 0 && w.mem_gib > 0) return std::max(1LL, static_cast<long long>(w.mem_gib / 4.0));
  return slots(w);
}

long long slots(const Worker& w, double gib_per_server) {
  // How many Bazel servers one worker may run at once: each is a JVM plus its compile actions, a few GiB, and the kernel kills the largest process
  // when the host runs out of swap. fanout_slots in the worker config overrides; without a known memory size the worker takes two.
  if (w.fanout_slots > 0) return w.fanout_slots;
  if (w.mem_gib > 0) return std::max(1LL, static_cast<long long>(w.mem_gib / gib_per_server));
  return 2;
}

std::vector<std::vector<std::string>> cut(const std::vector<std::string>& targets, size_t count, size_t max_bytes) {
  // Chunks of at most `count` targets and, because farmd refuses an argument over about 4 KB and the build script carries the labels, at most
  // `max_bytes` of labels.
  std::vector<std::vector<std::string>> out;
  std::vector<std::string> cur;
  size_t size = 0;
  for (const auto& t : targets) {
    if (!cur.empty() && (cur.size() >= count || size + t.size() + 1 > max_bytes)) { out.push_back(cur); cur.clear(); size = 0; }
    cur.push_back(t);
    size += t.size() + 1;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

std::vector<std::string> parse_targets_text(const std::string& text, const std::vector<std::string>& abis) {
  std::vector<std::string> out;
  size_t first = text.find_first_not_of(" \t\r\n");
  if (first != std::string::npos && text[first] == '{') {
    Json j;
    std::string err;
    if (Json::parse(text, &j, &err)) {
      std::set<std::string> seen;
      for (const auto& abi : abis)
        for (const auto& t : j.get(abi).arr())
          if (t.str().rfind("//", 0) == 0 && seen.insert(t.str()).second) out.push_back(t.str());
    }
    return out;
  }
  std::stringstream ss(text);
  std::string l;
  while (std::getline(ss, l)) { l = trim(l); if (!l.empty()) out.push_back(l); }
  return out;
}

std::string build_script(const FarmConfig& c, const Profile& p, const Worker& w, const std::string& c12, const std::string& label, int idx, const std::string& abi,
                         const std::vector<std::string>& targets, const std::string& base, long long budget_mib) {
  std::string cache = !w.cache_url.empty() ? w.cache_url : c.cache_url;
  // The chunk's share of the worker is decided there, when the task starts (farmd: FARMD_SHARE_TOKENS of FARMD_SHARE_SLOTS, scheduler.hpp): a chunk alone
  // gets most of the jobs and memory, many get one token each. A farmd that does not say gives every chunk one token of the static number of slots.
  const std::string share = fmt("n=${FARMD_SHARE_SLOTS:-%lld}; k=${FARMD_SHARE_TOKENS:-1}; j=$((%lld*k/n)); [ $j -ge 1 ] || j=1; m=$((1000+700*k/n)); ", slots(w), bazel_jobs(w, p));
  std::vector<std::string> flags = {"--config=" + p.config + "-" + abi, "--keep_going", "--skip_incompatible_explicit_targets", "--curses=no", "--color=no", "--show_progress_rate_limit=10",
                                    "--jobs=$j", "--local_resources=memory=HOST_RAM*0.${m#1}"};
  if (!cache.empty()) { flags.push_back("--remote_cache=" + cache); flags.push_back("--remote_upload_local_results"); }
  // farm.chunk_flags: extra Bazel flags for every chunk, e.g. --remote_download_minimal (a chunk's own outputs are not downloaded to a worker nobody reads them on:
  // inputs of an action that does run there still are) or --remote_cache_compression. Nothing is added by default.
  for (const auto& f : c.farm.get("chunk_flags").arr()) if (!f.str().empty()) flags.push_back(f.str());
  // The worker's own bazel_flags (its farm-config entry, as `farm run` already passes them), last so they win: a cloud node's --remote_cache or --disk_cache.
  for (const auto& f : w.bazel_flags) if (!f.empty()) flags.push_back(f);
  // The server is shut down when the chunk ends: each chunk has its own output root, and a Bazel server left idle keeps a JVM of a few GiB
  // resident for hours. Dozens of finished chunks exhausted the swap of a 31 GiB worker and the kernel began killing the servers that were working.
  auto d = dirs(c, w, c12);
  std::string root = d.second + "/" + (base.empty() ? label + std::to_string(idx) : base);
  // UTF-8 for the Bazel client and its JVM: with no UTF-8 locale the JVM reads file names as ISO-8859-1 and a source tree with names like
  // "utf8-test-ßµ™∃" or "这" fails on every worker ("error reading file"). JVM arguments are startup options, so they come before the verb.
  return share + "mkdir -p " + root + "; rm -f " + root + "/steps.out " + root + "/steps.events " + root + "/events.json; "
         "cd " + d.first + " && export PATH=$HOME/bz/bin:$PATH LANG=C.UTF-8 LC_ALL=C.UTF-8 && { w=$(pwd -P); ob=" + root + "/$(printf %s \"$w\" | md5 -q 2>/dev/null || printf %s \"$w\" | md5sum | cut -c1-32); mkdir -p $ob; printf '0\\t@\\t%s\\n' " + label + "-" + abi + "-" + std::to_string(idx) + " >$ob/steps.events; : >$ob/steps.out; ln -sfn $ob/steps.events " + root + "/steps.events; ln -sfn $ob/steps.out " + root + "/steps.out; } && bazel --host_jvm_args=-Dfile.encoding=UTF-8 --host_jvm_args=-Dsun.jnu.encoding=UTF-8 "
         "--output_user_root=" + root + " build " + join(flags, " ") + " --build_event_publish_all_actions --build_event_json_file=" + root + "/events.json " + join(targets, " ") + "; rc=$?; "
         "bazel --output_user_root=" + root + " shutdown >/dev/null 2>&1; " +
         // Targets --skip_incompatible_explicit_targets left out exit 0: listed beside the output base, so they are not counted built.
         "grep SKIPPED " + root + "/events.json >" + root + ".skipped; " +
         (base.empty()
              ? "rm -rf " + root + " 2>/dev/null; "   // nothing is kept: the remote cache holds the results
              : "kb=$(du -sk " + root + " 2>/dev/null | cut -f1); [ \"${kb:-0}\" -le " + std::to_string(std::max(0LL, budget_mib) * 1024) + " ] || rm -rf " + root + "/install " + root + "/execroot 2>/dev/null; ") +
         "exit $rc";
}

RunResult run(Env& env, const FarmConfig& c, const Profile& p, const std::string& commit, const std::vector<std::string>& targets, const std::vector<std::string>& abis,
              size_t chunk, int retries, const std::string& label, double poll, double deadline, const Hooks* hooks) {
  std::map<std::string, std::vector<std::string>> per;
  for (const auto& abi : abis) per[abi] = targets;
  RunResult R = run_abis(env, c, p, commit, per, chunk, retries, label, poll, deadline, hooks);
  // the historical order: by ABI as asked
  std::stable_sort(R.chunks.begin(), R.chunks.end(), [&](const Chunk& a, const Chunk& b) {
    return std::find(abis.begin(), abis.end(), a.abi) < std::find(abis.begin(), abis.end(), b.abi);
  });
  return R;
}

namespace {

template <typename T>
void erase_chunk(std::vector<T*>& v, T* x) {
  v.erase(std::remove(v.begin(), v.end(), x), v.end());
}

template <typename T>
void erase_chunk(std::deque<T*>& v, T* x) {
  v.erase(std::remove(v.begin(), v.end(), x), v.end());
}

struct FanoutRunner {
  Env& env;
  const FarmConfig& c;
  const Profile& p;
  const std::string& commit;
  const std::string c12;
  const std::map<std::string, std::vector<std::string>>& targets;
  size_t chunk_size;
  int retries;
  const std::string& label;
  double poll;
  double deadline;
  const Hooks* hooks;

  RunResult R;
  std::map<std::string, std::vector<const Worker*>> by_abi;
  Feed* feed = nullptr;
  pool::Authority* pl = nullptr;
  std::unique_ptr<LazyTrees> lazy;
  std::set<std::string> all_shards;
  std::map<const Chunk*, std::set<std::string>> want_cache;
  std::map<const Chunk*, int> stage_failures;

  std::deque<Chunk> store;
  std::map<std::string, int> next_idx;
  std::map<std::string, Chunk*> by_item;
  std::vector<Chunk*> unadded;
  long long ev_seq = 0;
  bool pool_down = false;

  std::deque<Chunk*> queue;
  std::vector<Chunk*> running;
  bool full_sweep = true;
  double last_steps = -1e18;
  std::set<std::string> finished;
  std::map<const Worker*, double> mem_util;
  std::map<const Worker*, double> cpu_util;
  std::set<std::string> low_disk;
  // Host requirements: what each chunk needs, and which workers have refused a set of packages (for as long as their farmd remembers it). A refusal
  // is not a build failure: the chunk is placed elsewhere.
  std::map<const Worker*, std::map<std::string, std::pair<double, std::string>>> refused;   // worker -> package set -> (until, reason)

  FanoutRunner(Env& env_, const FarmConfig& c_, const Profile& p_, const std::string& commit_,
               const std::map<std::string, std::vector<std::string>>& targets_, size_t chunk_,
               int retries_, const std::string& label_, double poll_, double deadline_, const Hooks* hooks_)
      : env(env_), c(c_), p(p_), commit(commit_), c12(commit_.substr(0, 12)), targets(targets_),
        chunk_size(chunk_), retries(retries_), label(label_), poll(poll_), deadline(deadline_), hooks(hooks_),
        feed(hooks_ ? hooks_->feed : nullptr), pl(hooks_ ? hooks_->pool : nullptr) {}

  std::vector<std::string> requires_of(const Chunk* ck) const {
    return hooks && hooks->requirements ? hooks->requirements(ck->targets) : std::vector<std::string>();
  }

  bool refuses(const Worker* w, const Chunk* ck) {
    auto it = refused.find(w);
    if (it == refused.end()) return false;
    auto r = it->second.find(join(requires_of(ck), " "));
    return r != it->second.end() && env.now() < r->second.first;
  }

  // A chunk that every worker of its ABI has refused cannot be run. Its targets are tried one by one first, so that only those that need what no
  // worker has are lost; a single one ends as not built, with the reason.
  bool no_worker_can(Chunk* ck) {
    const auto& ws = by_abi[ck->abi];
    if (ws.empty()) return false;
    for (const Worker* w : ws) if (!refuses(w, ck)) return false;
    erase_chunk(queue, ck);
    if (ck->targets.size() > 1 && !pl) {
      for (size_t i = 1; i < ck->targets.size(); i++) {
        Chunk one;
        one.idx = next_idx[ck->abi]++; one.abi = ck->abi; one.priority = ck->priority; one.targets = {ck->targets[i]};
        store.push_back(one);
        queue.push_back(&store.back());
      }
      ck->targets.resize(1);
      queue.push_back(ck);
      return true;
    }
    std::string why;
    for (const Worker* w : ws) why += (why.empty() ? "" : "; ") + w->name + ": " + refused[w][join(requires_of(ck), " ")].second;
    ck->state = "failed";
    ck->failed = {"(no worker can satisfy its host requirements)"};
    ck->failed_labels.clear();
    ck->error = "not built, no worker can satisfy its host requirements: " + why;
    env.log(fmt("chunk %d/%s %s", ck->idx, ck->abi.c_str(), head(ck->error, 400).c_str()));
    if (feed) feed->done(*ck);
    return true;
  }

  void init_workers() {
    for (const Worker& w : c.workers) {
      int have = has_tree(env, c, w, c12);
      if (have == 1) by_abi[w.abi].push_back(&w);
      else {   // a worker without the tree would fail every chunk it was given ("no such directory"): it is not used, and the run says so
        R.excluded[w.name] = have == 0 ? "no tree for " + c12 : "cannot be asked";
        env.log(w.name + " is not used: " + R.excluded[w.name]);
      }
    }
  }

  void register_chunk(Chunk* ck) {
    if (!pl) return;
    std::string id = label + "-" + c12 + "-" + ck->abi + "-" + std::to_string(ck->idx);
    for (char& ch : id) if (!(isalnum(static_cast<unsigned char>(ch)) || ch == '.' || ch == '_' || ch == '-')) ch = '_';
    ck->item = id;
    by_item[id] = ck;
    unadded.push_back(ck);
  }

  void init_lazy_and_chunks() {
    if (c.lazy_shards && c.shards && hooks && hooks->closure_shards) {
      lazy.reset(new LazyTrees(env, c, commit));
      for (const auto& e : c.manifest.get("shards").arr()) all_shards.insert(e.get("path").str());
      env.log("source: on demand; each chunk is given the shards of its packages (" + std::to_string(LazyTrees::baseline_shards(c).size()) + " baseline shards of " + std::to_string(all_shards.size()) + ")");
    }
    for (const auto& kv : targets) {
      auto groups = cut(kv.second, chunk_size);
      for (size_t i = 0; i < groups.size(); i++) {
        Chunk ck;
        ck.idx = next_idx[kv.first]++;
        ck.abi = kv.first;
        ck.targets = groups[i];
        store.push_back(ck);
        register_chunk(&store.back());
      }
    }
    for (auto& ck : store) queue.push_back(&ck);
  }

  const std::set<std::string>& want_of(const Chunk* ck) {
    auto it = want_cache.find(ck);
    if (it != want_cache.end()) return it->second;
    std::set<std::string> pk;
    bool known = !ck->full_tree && hooks->closure_shards(ck->abi, ck->targets, &pk);
    return want_cache[ck] = known ? lazy->shards_for(pk) : all_shards;
  }

  void emit_progress() {
    if (!hooks || !hooks->progress) return;
    size_t up = 0;
    for (const auto& kv : by_abi) up += kv.second.size();
    hooks->progress(store, up, R.excluded, low_disk);
  }

  void publish_shared() {
    if (!hooks || !hooks->shared) return;
    std::map<std::string, long long> r, q;
    for (const Chunk* x : running) r[x->worker->name]++;
    for (const Chunk* x : queue) q[x->abi]++;
    hooks->shared->publish(hooks->tag, r, q);
    std::map<std::string, std::set<int>> sl;
    for (const Chunk* x : running) if (x->slot >= 0) sl[x->worker->name].insert(x->slot);
    hooks->shared->publish_slots(hooks->tag, sl);
  }

  void read_steps(const std::vector<Chunk*>& live) {
    if (!hooks || (!hooks->step_text && !hooks->progress) || live.empty()) return;
    auto root_of = [&](Chunk* x) { return dirs(c, *x->worker, c12).second + "/" + x->base; };
    std::vector<std::string> ev = par(live, [&](Chunk* x) { return env.read_from(*x->worker, root_of(x) + "/steps.events", x->steps_off); });
    for (size_t i = 0; i < live.size(); i++) {
      Chunk* x = live[i];
      // Nothing is taken until the file starts with this chunk's own line: until its script has run, the file is an earlier chunk's.
      if (x->steps_off == 0 && ev[i].rfind(steps_token(label, x->abi, x->idx) + "\n", 0) != 0) { ev[i].clear(); continue; }
      const size_t end = ev[i].rfind('\n');
      ev[i].resize(end == std::string::npos ? 0 : end + 1);
      x->steps_off += static_cast<long long>(ev[i].size());
    }
    std::vector<std::string> out(live.size());
    if (hooks->verbose) out = par(live, [&](Chunk* x) { return x->steps_off > 0 ? env.read_from(*x->worker, root_of(x) + "/steps.out", x->out_off) : std::string(); });
    // Bazel's own events: the targets already built (progress moves per target, not per chunk) and the actions of native rules (their steps).
    // Read once the chunk's own script has begun (steps_off > 0), so never an earlier chunk's file.
    std::vector<std::string> bep = par(live, [&](Chunk* x) { return x->steps_off > 0 || !hooks->step_text ? env.read_from(*x->worker, root_of(x) + "/events.json", x->bep_off) : std::string(); });
    const long long now = static_cast<long long>(env.now());
    for (size_t i = 0; i < live.size(); i++) {
      long long used = 0;
      std::set<std::string> done = built_targets(bep[i], &used);
      live[i]->bep_off += used;
      for (const auto& t : live[i]->targets) if (done.count(t)) live[i]->done_labels.insert(t);   // only this chunk's own targets
      const size_t end = out[i].rfind('\n');
      out[i].resize(end == std::string::npos ? 0 : end + 1);
      live[i]->out_off += static_cast<long long>(out[i].size());
      ev[i] += steps::action_events(bep[i].substr(0, static_cast<size_t>(used)), now);
      if (hooks->step_text && (!ev[i].empty() || !out[i].empty())) hooks->step_text(*live[i], ev[i], out[i]);
    }
  }

  void poll_pool_events() {
    Json evs;
    if (!pl->events(ev_seq, &evs)) return;
    for (const Json& e : evs.get("events").arr()) {
      ev_seq = std::max(ev_seq, e.get("seq").as_int());
      if (hooks->pool_event) hooks->pool_event(e.get("ev").str(), e);
      auto it = by_item.find(e.get("item").str());
      if (it == by_item.end()) continue;
      Chunk* ck = it->second;
      const std::string ev = e.get("ev").str();
      if (ck->state == "built" || ck->state == "failed" || ck->state == "cancelled") continue;
      if (ev == "pool_done") {   // another worker (or its farmd, whose result arrived before ours) finished it: ours, if any, is the duplicate
        if (ck->state == "running" && ck->worker && !ck->tid.empty()) env.cancel(*ck->worker, ck->tid);
        erase_chunk(running, ck); erase_chunk(queue, ck);
        ck->state = "built"; ck->note = "pool: done by " + e.get("by").str();
        env.log(fmt("chunk %d/%s was finished by %s (pool); its run here is cancelled", ck->idx, ck->abi.c_str(), e.get("by").str().c_str()));
        if (feed) feed->done(*ck);
      } else if (ev == "pool_requeue" && ck->state == "running" && e.get("epoch").as_int() >= ck->epoch) {   // its lease ran out (the worker was lost): back to the pool
        if (ck->worker && !ck->tid.empty()) {
          env.cancel(*ck->worker, ck->tid);
          reap::reap_base(env, c, *ck->worker, ck->base, ck->tid);   // it may have started: its Bazel server must not go on building
          env.log(fmt("%s lost chunk %d/%s (lease expired); it is back in the pool", ck->worker->name.c_str(), ck->idx, ck->abi.c_str()));
        }
        erase_chunk(running, ck);
        ck->state = "queued"; ck->tid.clear();
        queue.push_back(ck);
      } else if (ev == "pool_failed") {
        if (ck->state == "running" && ck->worker && !ck->tid.empty()) env.cancel(*ck->worker, ck->tid);
        erase_chunk(running, ck); erase_chunk(queue, ck);
        ck->state = "failed"; ck->failed = {"(pool: " + e.get("failure").str() + ")"};
        if (feed) feed->done(*ck);
      }
    }
  }

  void sync_pool() {
    if (!pl) return;
    if (!unadded.empty()) {
      std::vector<pool::NewItem> v;
      for (Chunk* ck : unadded) {
        pool::NewItem n;
        n.id = ck->item; n.kind = "build"; n.abi = ck->abi; n.priority = ck->priority;
        Json t = Json::array();
        for (const auto& x : ck->targets) t.push(x);
        Json hnt = Json::array();
        for (const auto& x : ck->hint) hnt.push(x);
        n.payload = Json(Json::Obj{{"targets", t}, {"abi", Json(ck->abi)}, {"idx", Json(ck->idx)}, {"commit", Json(commit)}, {"label", Json(label)}});
        n.hint = hnt;
        v.push_back(n);
      }
      long long added_n = 0;
      if (pl->add(v, &added_n)) { unadded.clear(); pool_down = false; }
      else if (!pool_down) { pool_down = true; env.log("the task pool cannot be reached; no chunk is claimed until it can"); }
    }
    poll_pool_events();
    if (hooks->pool_status) { Json st; if (pl->status(&st)) hooks->pool_status(st); }
  }

  void cancel_and_reap_all() {
    for (Chunk* ck : running) { env.cancel(*ck->worker, ck->tid); ck->state = "cancelled"; }
    for (Chunk* ck : queue) ck->state = "cancelled";
    env.log("stopped: running tasks cancelled");
    // farmd kills a task's process group; the Bazel server and the compilers it started are not in it and would go on building (and loading the worker):
    // each cancelled chunk is followed by a cleanup over the worker's ssh
    std::vector<Chunk*> to_reap(running.begin(), running.end());
    par(to_reap, [&](Chunk* ck) {
      reap::Outcome o = reap::reap_base(env, c, *ck->worker, ck->base, ck->tid);
      env.log(fmt("%s: cancelled chunk %d/%s: %s", ck->worker->name.c_str(), ck->idx, ck->abi.c_str(),
                  o.skipped ? ("base " + ck->base + " left alone: " + o.note).c_str() : fmt("%zu left-over processes stopped", o.killed.size()).c_str()));
      return 0;
    });
  }

  void collect_finished() {
    std::vector<Chunk*> polled(running.begin(), running.end());
    std::vector<TaskInfo> infos = par(polled, [&](Chunk* ck) {
      const std::string& wn = ck->worker->name;
      if (full_sweep || !env.watching(*ck->worker) || finished.count(wn + "/" + ck->tid) || finished.count(wn + "/*")) return env.task(*ck->worker, ck->tid);
      TaskInfo still; still.answered = true; still.state = "running";   // no news from its farmd: it is still where it was
      return still;
    });
    finished.clear();   // all at once: a slow worker costs one timeout, not one per chunk

    // the logs of the tasks that ended badly, all at once: each can be megabytes through a tunnel, and read one after the other they stalled the whole run
    // (and its progress) for many minutes. A log is read only to explain a failure.
    std::map<Chunk*, std::string> texts;
    {
      std::vector<Chunk*> need;
      for (size_t pi = 0; pi < polled.size(); pi++)
        if (infos[pi].answered && infos[pi].state != "queued" && infos[pi].state != "running" && infos[pi].state != "succeeded") need.push_back(polled[pi]);
      std::vector<std::string> got = par(need, [&](Chunk* ck) { return env.task_log(*ck->worker, ck->tid); });
      for (size_t i = 0; i < need.size(); i++) texts[need[i]] = got[i];
    }

    for (size_t pi = 0; pi < polled.size(); pi++) {
      Chunk* ck = polled[pi];
      const Worker* w = ck->worker;
      const TaskInfo& t = infos[pi];
      if (!t.answered && pl) { R.away[w->name] = env.now(); continue; }   // the pool's lease and claim deadlines decide what becomes of its items; they are not requeued here
      if (!t.answered) {
        R.away[w->name] = env.now();
        env.log(fmt("%s not answering; chunk %d/%s goes back to the queue", w->name.c_str(), ck->idx, ck->abi.c_str()));
        erase_chunk(running, ck);
        ck->state = "queued";
        queue.push_back(ck);
        continue;
      }
      R.away.erase(w->name);
      if (t.state == "queued" || t.state == "running") {
        const long long limit = c.farm.get("stall_after").as_int(600);
        if (t.quiet_s >= limit && limit > 0) {
          if (ck->quiet_s < 0) env.log(fmt("chunk %d/%s on %s has written nothing for %lld s: stalled? (task %s)", ck->idx, ck->abi.c_str(), w->name.c_str(), t.quiet_s, ck->tid.c_str()));
          ck->quiet_s = t.quiet_s;
        } else if (t.quiet_s >= 0) ck->quiet_s = -1;
        continue;
      }
      read_steps({ck});   // its last steps and output, before another chunk takes its output base
      erase_chunk(running, ck);
      ck->quiet_s = -1;
      const std::string& text = texts[ck];
      if (t.state == "cancelled" && t.error.rfind(kRefusedPrefix, 0) == 0) {   // the worker would not start it: nothing ran there
        refused[w][join(requires_of(ck), " ")] = {env.now() + 600, t.error.substr(std::string(kRefusedPrefix).size())};
        ck->refusals++;
        ck->state = "queued"; ck->tid.clear();
        ck->note = t.error;
        env.log(fmt("%s refused chunk %d/%s (%s); placing it elsewhere", w->name.c_str(), ck->idx, ck->abi.c_str(), head(t.error, 300).c_str()));
        if (pl) pl->release(w->name, ck->item, ck->epoch);
        queue.push_back(ck);
        continue;
      }
      if (t.state == "cancelled" && !ck->base.empty()) {   // somebody cancelled the task (farmctl task cancel): its Bazel server may still be building
        reap::Outcome o = reap::reap_base(env, c, *w, ck->base, ck->tid);
        env.log(fmt("%s: chunk %d/%s was cancelled outside this run; %s", w->name.c_str(), ck->idx, ck->abi.c_str(), o.skipped ? o.note.c_str() : fmt("%zu left-over processes stopped", o.killed.size()).c_str()));
      }
      std::vector<std::string> failed = failed_packages(text);
      std::string infra = find_infra(text);
      auto report = [&](bool ok, bool retry, const Json& res) { if (pl) pl->complete(w->name, ck->item, ck->epoch, ok, retry, res); };
      if (t.state == "cancelled" && pl && t.error.find("pool claim lost") != std::string::npos) {   // its farmd verified the claim and found it gone: not a failure
        env.log(fmt("%s dropped chunk %d/%s (the pool gave it to another worker)", w->name.c_str(), ck->idx, ck->abi.c_str()));
        pl->release(w->name, ck->item, ck->epoch);
        ck->state = "queued"; ck->tid.clear();
        queue.push_back(ck);
      } else if (t.state == "cancelled" && !pl && ck->cancels++ < retries) {   // not a build failure: the run still wants these targets
        ck->state = "queued";
        ck->note = "cancelled outside this run";
        queue.push_back(ck);
        env.log(fmt("chunk %d/%s was cancelled on %s; queued again", ck->idx, ck->abi.c_str(), w->name.c_str()));
      } else if (t.state == "succeeded") {   // the task is `exec bazel ...`: its exit status is Bazel's (a long log can be truncated, so it is not read for success)
        ck->state = "built";
        const std::string left = env.read_from(*w, dirs(c, *w, c12).second + "/" + ck->base + ".skipped", 0);
        for (const auto& l : skipped_targets(left)) ck->skipped.push_back(l);
        if (!ck->skipped.empty())
          env.log(fmt("WARNING: chunk %d/%s: %zu of %zu targets are incompatible with %s and were NOT built: %s", ck->idx, ck->abi.c_str(), ck->skipped.size(), ck->targets.size(), ck->abi.c_str(),
                      head(join(ck->skipped, ", "), 200).c_str()));
        report(true, false, Json(Json::Obj{{"worker", Json(w->name)}, {"task", Json(ck->tid)}}));
        if (feed) feed->done(*ck);
      } else if (cd_missing(text) && failed.empty()) {   // the tree vanished from that worker (a gc, a wipe): stop using it
        auto& v = by_abi[ck->abi];
        v.erase(std::remove(v.begin(), v.end(), w), v.end());
        R.excluded[w->name] = "lost its tree during the run";
        env.log(w->name + " lost its tree; not used again");
        if (pl) pl->release(w->name, ck->item, ck->epoch);
        ck->state = "queued";
        queue.push_back(ck);
      } else if (lazy && !ck->full_tree && package_missing(text)) {   // the working set was short of a package: the chunk is given the whole tree, once
        ck->full_tree = true;
        want_cache.erase(ck);
        ck->state = "queued";
        ck->note = "a package was missing from the on-demand tree";
        env.log(fmt("chunk %d/%s needs a package that its working set lacked on %s; it is given the whole tree", ck->idx, ck->abi.c_str(), w->name.c_str()));
        queue.push_back(ck);
      } else if ((!infra.empty() || t.error.rfind("stalled", 0) == 0) && failed.empty() && ck->attempt - ck->refusals <= retries) {   // the worker gave up on a stuck task: elsewhere
        ck->state = "queued";
        ck->note = "infra: " + (infra.empty() ? t.error : infra);
        env.log(fmt("chunk %d/%s died of the infrastructure on %s (%s); retrying elsewhere", ck->idx, ck->abi.c_str(), w->name.c_str(), ck->note.c_str()));
        report(false, true, Json(Json::Obj{{"error", Json(ck->note)}}));
        queue.push_back(ck);
      } else {
        ck->state = "failed";
        ck->failed = failed.empty() ? std::vector<std::string>{"(see log)"} : failed;
        ck->failed_labels = failed_labels(text, ck->targets);
        ck->error = t.state == "cancelled" ? "cancelled outside this run, more than the retry limit" : first_error(text);
        if (!feed && !pl && !ck->failed_labels.empty() && ck->failed_labels.size() < ck->targets.size()) {
          // With --keep_going the rest of the chunk built: only the labels the log names failed. The others go back as a new chunk (cache hits, so
          // cheap) instead of being reported failed with them, and this chunk is left holding just the failed ones.
          std::set<std::string> bad(ck->failed_labels.begin(), ck->failed_labels.end());
          Chunk rest;
          rest.idx = next_idx[ck->abi]++; rest.abi = ck->abi; rest.priority = ck->priority;
          for (const auto& lt : ck->targets) if (!bad.count(lt)) rest.targets.push_back(lt);
          ck->targets = ck->failed_labels;
          store.push_back(rest);
          register_chunk(&store.back());
          queue.push_back(&store.back());
        }
        env.log(fmt("chunk %d/%s FAILED on %s: %s", ck->idx, ck->abi.c_str(), w->name.c_str(), head(join(ck->failed, ", "), 120).c_str()));
        report(false, false, Json(Json::Obj{{"worker", Json(w->name)}, {"task", Json(ck->tid)}, {"failed", Json(static_cast<long long>(ck->failed.size()))}}));
        if (feed) feed->done(*ck);
      }
    }
    if (hooks && (hooks->step_text || hooks->progress) && !running.empty() && env.now() - last_steps >= 10) {
      last_steps = env.now();
      read_steps(std::vector<Chunk*>(running.begin(), running.end()));
    }
  }

  void refresh_worker_rooms(std::map<const Worker*, long long>* rooms) {
    if (queue.empty() && !feed && !pl) return;
    std::vector<const Worker*> asked;
    for (const auto& kv : by_abi) for (const Worker* w : kv.second) asked.push_back(w);
    const bool check_disk = hooks && hooks->disk_limit > 0;
    std::vector<std::pair<long long, Env::Utilization>> got = par(asked, [&](const Worker* w) {
      long long r = env.room(*w);
      return std::make_pair(r, r >= 0 ? env.utilization(*w) : Env::Utilization());
    });
    for (size_t i = 0; i < asked.size(); i++) {
      (*rooms)[asked[i]] = got[i].first;
      mem_util[asked[i]] = got[i].second.mem;
      cpu_util[asked[i]] = got[i].second.cpu;
      if (check_disk && got[i].second.disk >= hooks->disk_limit) {   // farmd's own admission refuses at about this level: say so, clean the worker, place elsewhere
        (*rooms)[asked[i]] = 0;
        if (!low_disk.count(asked[i]->name)) env.log(fmt("%s: disk %.0f%% full, no chunk is placed on it until it has been cleaned", asked[i]->name.c_str(), got[i].second.disk * 100));
        low_disk.insert(asked[i]->name);
        if (hooks->low_disk) hooks->low_disk(*asked[i]);
      } else low_disk.erase(asked[i]->name);
    }
  }

  long long effective_slots_for(const Worker* w, long long raw_room, long long mine, long long others) {
    long long r = std::min(raw_room, slot_limit(*w, mem_util[w]) - mine - others);
    if (mem_util[w] >= 0 && w->mem_gib > 0) r = std::min(r, static_cast<long long>(w->mem_gib * (1.0 - mem_util[w]) / chunk_memory_gib(*w)));
    if (mine + others == 0 && raw_room > 0) r = std::max(r, 1LL);   // an accepting idle worker always takes one
    return std::max(0LL, r);
  }

  void pull_from_feed(std::map<const Worker*, long long>& rooms) {
    if (!feed) return;
    for (const std::string& abi : feed->abis()) {
      auto pool_it = by_abi.find(abi);
      if (pool_it == by_abi.end() || pool_it->second.empty()) { feed->abandon(abi, "no worker has the tree"); continue; }
      long long free_slots = 0;
      double busy = 0, total = 0;
      for (const Worker* w : pool_it->second) {
        long long r = rooms[w];
        total += static_cast<double>(w->cpus);
        if (cpu_util[w] >= 0) busy += cpu_util[w] * static_cast<double>(w->cpus);
        if (r <= 0) continue;
        long long mine = 0;
        for (const Chunk* x : running) if (x->worker == w) mine++;
        for (const Chunk* x : queue) if (x->abi == abi && x->worker == w) mine++;
        long long others = hooks->shared ? hooks->shared->others_running(hooks->tag, w->name) : 0;
        free_slots += effective_slots_for(w, r, mine, others);
      }
      size_t queued_abi = 0;
      for (const Chunk* x : queue) if (x->abi == abi) queued_abi++;
      if (pl) free_slots += hooks->pool_overcommit * static_cast<long long>(pool_it->second.size());   // a backlog in the pool: what an idle worker can take from a busy one
      size_t want = free_slots > static_cast<long long>(queued_abi) ? static_cast<size_t>(free_slots) - queued_abi : 0;
      if (want > 0)
        for (const FedChunk& f : feed->pull(abi, want)) {
          Chunk ck; ck.idx = next_idx[abi]++; ck.abi = abi; ck.targets = f.targets; ck.priority = f.priority; ck.hint = f.hint;
          store.push_back(ck);
          register_chunk(&store.back());
          queue.push_back(&store.back());
        }
      if (hooks->capacity) hooks->capacity(abi, static_cast<size_t>(std::max(0LL, free_slots)), feed->ready(abi), busy, total);
    }
  }

  static std::map<std::string, std::string> with_share(std::map<std::string, std::string> labels, const Worker& w) {
    labels[kShareSlots] = std::to_string(slots(w));   // the worker's configured slots; its farmd divides them among the chunks it runs
    return labels;
  }

  // Submits a chunk to a worker: 1 placed, 0 not now, -1 failed for good. `claim` is the pool claim (labels for the worker's farmd), if any.
  int submit_chunk(Chunk* ck, const Worker* w, const std::map<std::string, std::string>& claim,
                   std::map<const Worker*, long long>& rooms) {
    if (lazy) {   // the shards of this chunk's packages are on the worker before the chunk is: only what is missing travels
      std::string why = lazy->ensure(*w, want_of(ck));
      if (!why.empty()) {
        env.log(fmt("%s: cannot be given the shards of chunk %d/%s (%s)", w->name.c_str(), ck->idx, ck->abi.c_str(), head(why, 120).c_str()));
        if (++stage_failures[ck] >= 3 && !ck->full_tree) { ck->full_tree = true; want_cache.erase(ck); }   // three failures: the old way, the whole tree
        return 0;
      }
    }
    ck->attempt++;
    int slot = -1;
    std::string base;
    if (hooks && !hooks->base_prefix.empty()) {   // the lowest output base slot free on this worker, among this run's chunks and every other run's
      std::set<int> used = hooks->shared ? hooks->shared->others_slots(hooks->tag, w->name) : std::set<int>();
      for (const Chunk* x : running) if (x->worker == w && x->slot >= 0) used.insert(x->slot);
      for (slot = 0; used.count(slot); slot++) {}
      base = hooks->base_prefix + "-" + ck->abi + "-" + std::to_string(slot);
    }
    Submitted s = env.submit_requiring(*w, fmt("%s-%s-%s-%d-a%d", label.c_str(), c12.c_str(), ck->abi.c_str(), ck->idx, ck->attempt), 28800, "fanout", "1",
                                     build_script(c, p, *w, c12, label, ck->idx, ck->abi, ck->targets, base, hooks ? hooks->base_budget_mib : 6144),
                                     feed ? ck->priority : hooks ? hooks->priority : 0, with_share(claim, *w), requires_of(ck));
    if (s.kind == Sub::Error) {
      ck->attempt--;
      ck->state = "failed";
      ck->failed = {"(farmd rejected the submission: " + head(s.error, 80) + ")"};
      env.log(fmt("chunk %d/%s cannot be submitted: %s", ck->idx, ck->abi.c_str(), head(s.error, 120).c_str()));
      erase_chunk(queue, ck);
      if (feed) feed->done(*ck);
      return -1;
    }
    if (s.kind != Sub::Ok) { ck->attempt--; return 0; }
    ck->worker = w; ck->tid = s.id; ck->state = "running"; ck->slot = slot; ck->bep_off = 0; ck->steps_off = 0; ck->out_off = 0; ck->quiet_s = -1;
    ck->base = base.empty() ? label + std::to_string(ck->idx) : base;
    erase_chunk(queue, ck);
    if (std::find(running.begin(), running.end(), ck) == running.end()) running.push_back(ck);
    rooms[w]--;
    if (lazy && !low_disk.count(w->name)) {   // while this chunk builds, the next ones queued get their shards here (the network is idle now), in queue order
      std::vector<const std::set<std::string>*> next;   // the nearest queued chunks of this ABI, in queue order
      for (Chunk* q : queue) { if (q->abi != ck->abi) continue; next.push_back(&want_of(q)); if (next.size() >= 4) break; }
      lazy->prefetch(*w, next);
    }
    publish_shared();
    return 1;
  }

  void place_direct(std::map<const Worker*, long long>& rooms) {
    for (Chunk* ck : std::vector<Chunk*>(queue.begin(), queue.end())) {
      if (hooks && hooks->yield && hooks->shared && hooks->shared->others_queued(hooks->tag, ck->abi) > 0) continue;   // the blocking run goes first
      if (no_worker_can(ck)) continue;
      std::vector<std::pair<long long, const Worker*>> cands;
      const auto& pool = by_abi[ck->abi];
      for (const Worker* w : pool) {
        long long r = rooms[w];
        if (r < 0) { R.away[w->name] = env.now(); continue; }
        // No slot cap here: the worker is topped up to its advertised backlog limit (room), refuses with 503 beyond it, and its farmd starts queued
        // chunks as its own load measurement allows. A chunk is refilled in the round after one ends.
        if (r > 0 && !refuses(w, ck) && !(ck->worker == w && ck->attempt > 0 && pool.size() > 1)) cands.push_back({r, w});
      }
      if (cands.empty()) continue;
      if (lazy) {   // the worker that already holds most of the chunk's shards goes first (what the network would carry is in 256 MiB steps), then the one with the most room
        const std::set<std::string>& want = want_of(ck);
        std::map<const Worker*, long long> cost;
        for (const auto& cd : cands) cost[cd.second] = lazy->missing_bytes(*cd.second, want) >> 28;
        std::stable_sort(cands.begin(), cands.end(), [&](const auto& a, const auto& b) { return cost[a.second] != cost[b.second] ? cost[a.second] < cost[b.second] : a.first > b.first; });
      } else
        std::stable_sort(cands.begin(), cands.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
      (void)submit_chunk(ck, cands[0].second, {}, rooms);
    }
  }

  void place_from_pool(std::map<const Worker*, long long>& rooms) {
    for (Chunk* ck : std::vector<Chunk*>(queue.begin(), queue.end())) no_worker_can(ck);
    if (pool_down) return;
    // Pool mode: each worker claims up to its slots plus the over-commit (the pool enforces the cap), the claims it gets are submitted to its farmd labelled
    // with the claim, which verifies it again before the task starts. A claim that was stolen from another worker cancels that worker's task.
    std::map<std::string, std::vector<const Worker*>> order = by_abi;
    for (auto& kv : order) {
      for (const Worker* w : kv.second) {
        long long raw = rooms[w];
        if (raw < 0) { R.away[w->name] = env.now(); continue; }
        if (hooks->yield && hooks->shared && hooks->shared->others_queued(hooks->tag, kv.first) > 0) continue;
        long long mine = 0;
        for (const Chunk* x : running) if (x->worker == w) mine++;
        long long others = hooks->shared ? hooks->shared->others_running(hooks->tag, w->name) : 0;
        long long r = effective_slots_for(w, raw, mine, others);
        pool::ClaimReq rq;
        rq.worker = w->name; rq.slots = mine + r; rq.running = mine; rq.abis = {kv.first};
        rq.has_holding = true;
        for (const Chunk* x : running) if (x->worker == w && !x->item.empty()) rq.holding.push_back(x->item);
        rq.want = rq.slots + hooks->pool_overcommit - mine;
        if (rq.want <= 0) continue;
        pool::ClaimReply rep = pl->claim(rq);
        if (!rep.reachable) { pool_down = true; env.log("the task pool cannot be reached; no chunk is claimed until it can"); break; }
        for (const pool::Claim& cl : rep.claims) {
          Chunk* ck = by_item.count(cl.id) ? by_item[cl.id] : nullptr;
          if (!ck) {   // an item this run did not make (another driver's, or left by one that was restarted): it is run from its payload
            Chunk n;
            n.abi = cl.abi.empty() ? kv.first : cl.abi; n.idx = static_cast<int>(cl.payload.get("idx").as_int(next_idx[n.abi]++)); n.priority = cl.priority; n.item = cl.id;
            for (const Json& t : cl.payload.get("targets").arr()) n.targets.push_back(t.str());
            for (const Json& t : cl.hint.arr()) n.hint.push_back(t.str());
            store.push_back(n);
            ck = &store.back();
            by_item[cl.id] = ck;
            if (ck->targets.empty()) { pl->complete(w->name, cl.id, cl.epoch, false, false, Json(Json::Obj{{"error", Json("no targets")}})); ck->state = "failed"; continue; }
          }
          if (ck->state == "built" || ck->state == "failed" || refuses(w, ck)) { pl->release(w->name, cl.id, cl.epoch); continue; }
          if (ck->state == "running" && ck->worker && !ck->tid.empty()) {   // stolen from (or handed again after) a worker that still has a task for it
            env.log(fmt("chunk %d/%s: stolen from %s for %s (claim epoch %lld); its task there is cancelled", ck->idx, ck->abi.c_str(), ck->worker->name.c_str(), w->name.c_str(), cl.epoch));
            env.cancel(*ck->worker, ck->tid);
          }
          erase_chunk(queue, ck);
          ck->epoch = cl.epoch;
          std::map<std::string, std::string> lab{{"pool.home", hooks->pool_home}, {"pool.id", hooks->pool_id}, {"pool.item", ck->item}, {"pool.epoch", std::to_string(cl.epoch)}, {"pool.worker", w->name}};
          int placed = submit_chunk(ck, w, lab, rooms);
          if (placed == 1) continue;
          if (placed == 0) {   // refused (backlog full) or not answering: the claim goes back unstarted, so another worker can take it
            pl->release(w->name, ck->item, cl.epoch);
            erase_chunk(running, ck);
            ck->state = "queued"; ck->tid.clear();
            if (std::find(queue.begin(), queue.end(), ck) == queue.end()) queue.push_back(ck);
          } else {
            pl->complete(w->name, ck->item, ck->epoch, false, false, Json(Json::Obj{{"error", Json("cannot be submitted")}}));
            erase_chunk(running, ck);
          }
        }
      }
    }
  }

  RunResult execute() {
    init_workers();
    init_lazy_and_chunks();
    // With no deadline given, the run gives up only after eight hours with nothing running anywhere: a long compile is progress, and each task has its own
    // wall limit (and its worker ends it if it stalls).
    const double idle_limit = 8 * 3600;
    double stop_at = deadline > 0 ? deadline : env.now() + idle_limit;
    while (!queue.empty() || !running.empty() || (feed && !feed->finished())) {
      const double t_now = env.now();
      if (deadline <= 0 && !running.empty()) stop_at = t_now + idle_limit;
      if (t_now >= stop_at) {
        env.log(fmt("giving up: %s, with %zu chunks still running and %zu queued; --resume continues the run",
                    deadline > 0 ? "the deadline passed" : "nothing has run for eight hours", running.size(), queue.size()));
        break;
      }
      if (hooks && hooks->stop && hooks->stop()) { cancel_and_reap_all(); break; }
      sync_pool();
      collect_finished();
      emit_progress();   // what was just collected is shown now, not after the placement round
      publish_shared();
      std::map<const Worker*, long long> rooms;
      refresh_worker_rooms(&rooms);
      pull_from_feed(rooms);
      if (pl) place_from_pool(rooms);
      else place_direct(rooms);
      emit_progress();
      full_sweep = !env.wait(poll, &finished);   // wakes at once when a worker reports an end, else after the poll interval
    }
    if (lazy)
      env.log(fmt("source on demand: %.1f MiB fetched for chunks, %lld placements (%lld needed nothing new), %lld prefetches", static_cast<double>(lazy->fetched_bytes) / 1048576.0,
                  lazy->ensure_calls, lazy->ensure_skipped, lazy->prefetch_calls));
    if (pl) {   // the last events (the final completions) reach the ledger and the progress too
      poll_pool_events();
      if (hooks->pool_status) { Json st; if (pl->status(&st)) hooks->pool_status(st); }
    }
    R.chunks.assign(store.begin(), store.end());
    return R;
  }
};

}  // namespace

RunResult run_abis(Env& env, const FarmConfig& c, const Profile& p, const std::string& commit, const std::map<std::string, std::vector<std::string>>& targets, size_t chunk,
                   int retries, const std::string& label, double poll, double deadline, const Hooks* hooks) {
  return FanoutRunner(env, c, p, commit, targets, chunk, retries, label, poll, deadline, hooks).execute();
}

std::string steps_token(const std::string& label, const std::string& abi, int idx) { return "0\t@\t" + label + "-" + abi + "-" + std::to_string(idx); }

std::vector<std::string> skipped_targets(const std::string& events) {
  std::vector<std::string> out;
  std::istringstream is(events);
  std::string line;
  while (std::getline(is, line)) {
    Json j;
    if (!Json::parse(line, &j, nullptr) || j.get("aborted").get("reason").str() != "SKIPPED") continue;
    const std::string label = j.get("id").get("targetCompleted").get("label").str();
    if (!label.empty()) out.push_back(label.rfind("@@//", 0) == 0 ? label.substr(2) : label);
  }
  return out;
}

std::set<std::string> built_targets(const std::string& events, long long* consumed) {
  std::set<std::string> out;
  size_t end = events.rfind('\n');
  *consumed = end == std::string::npos ? 0 : static_cast<long long>(end + 1);
  std::istringstream is(events.substr(0, static_cast<size_t>(*consumed)));
  std::string line;
  while (std::getline(is, line)) {
    if (line.find("\"targetCompleted\"") == std::string::npos) continue;
    Json j;
    if (!Json::parse(line, &j, nullptr)) continue;
    const std::string label = j.get("id").get("targetCompleted").get("label").str();
    if (!label.empty() && j.get("completed").get("success").as_bool(false)) out.insert(label.rfind("@@//", 0) == 0 ? label.substr(2) : label);
  }
  return out;
}

std::string first_error(const std::string& log) {
  static const std::regex cause("(^|[^A-Za-z_])(error:|Error:|fatal:|FAILED:|CMake Error|ModuleNotFoundError|undefined reference|No space left|Killed)");
  std::vector<std::string> lines;
  std::istringstream is(log);
  std::string line;
  while (std::getline(is, line)) lines.push_back(line);
  size_t head_at = lines.size();
  for (size_t i = 0; i < lines.size() && head_at == lines.size(); i++)
    if (lines[i].rfind("ERROR:", 0) == 0 && lines[i].find("Build did NOT complete") == std::string::npos) head_at = i;
  auto find_cause = [&](size_t from, size_t to) {
    for (size_t i = from; i < to; i++)
      if (lines[i].rfind("ERROR:", 0) != 0 && std::regex_search(lines[i], cause)) return i;
    return lines.size();
  };
  // the action's output follows its ERROR: line; a log cut to its end may have the output without that line
  size_t at = find_cause(head_at == lines.size() ? 0 : head_at + 1, lines.size());
  if (at == lines.size() && head_at != lines.size()) at = find_cause(0, head_at);
  std::string out;
  if (head_at != lines.size()) out = lines[head_at].substr(0, 300) + "\n";
  for (size_t i = at; i < lines.size() && i < at + 4; i++) out += lines[i].substr(0, 300) + "\n";
  while (!out.empty() && out.back() == '\n') out.pop_back();
  return out;
}

std::vector<std::string> failed_labels(const std::string& log, const std::vector<std::string>& among) {
  static const std::regex label("//[A-Za-z0-9_./+-]*:[A-Za-z0-9_./+=,@-]+");
  std::set<std::string> mine(among.begin(), among.end());
  std::vector<std::string> out;
  std::set<std::string> seen;
  std::istringstream is(log);
  std::string line;
  while (std::getline(is, line)) {
    bool err = line.rfind("ERROR:", 0) == 0 || line.find(" FAILED") != std::string::npos || line.rfind("FAILED:", 0) == 0;
    if (!err) continue;
    for (std::sregex_iterator it(line.begin(), line.end(), label), end; it != end; ++it) {
      std::string l = it->str();
      while (!l.empty() && (l.back() == '.' || l.back() == ',' || l.back() == ':')) l.pop_back();
      if (among.empty() || mine.count(l)) { if (seen.insert(l).second) out.push_back(l); continue; }
      // A package's build failed (the label in the line is its upstream_build, e.g. //pkgs/audio/lame:lame): the targets of the chunk in that
      // package (//pkgs/audio/lame:lame_nix) are the ones that failed.
      std::string pkg = l.substr(0, l.find(':'));
      for (const auto& t : among) if (t.compare(0, pkg.size() + 1, pkg + ":") == 0 && seen.insert(t).second) out.push_back(t);
    }
  }
  return out;
}

Json summarize(const std::vector<Chunk>& chunks, const std::vector<std::string>& abis, size_t ntargets) {
  Json out = Json::object();
  for (const auto& abi : abis) {
    long long n = 0, built = 0, unfinished = 0, tb = 0, skipped = 0;
    std::set<std::string> failed;
    for (const auto& c : chunks) {
      if (c.abi != abi) continue;
      n++;
      if (c.state == "built") { built++; tb += static_cast<long long>(c.targets.size() - c.skipped.size()); skipped += static_cast<long long>(c.skipped.size()); }
      if (c.state == "failed") failed.insert(c.failed.begin(), c.failed.end());
      if (c.state == "queued" || c.state == "running") unfinished++;
    }
    Json s = Json::object();
    s["chunks"] = n; s["built"] = built; s["unfinished"] = unfinished; s["targets_built"] = tb; s["targets_skipped"] = skipped;
    s["targets"] = static_cast<long long>(ntargets);
    Json f = Json::array();
    for (const auto& x : failed) f.push(x);
    s["failed"] = f;
    out[abi] = s;
  }
  return out;
}

namespace {
const char* kUsage =
    "usage: farmctl fanout --config FARM.json --commit REF --targets FILE [--abis amd64,aarch64] [--chunk 100] [--retries 2] [--label fo]\n"
    "                      [--poll 15] [--no-sync] [--report FILE] [--repo DIR]\n"
    "\n"
    "1:n fan-out of a Bazel build over the farm: the target list (one label per line) is cut into chunks, each built once per ABI on the worker\n"
    "with the most room that is accepting; a refusing or lost worker is skipped, infrastructure failures are retried elsewhere, a build error is\n"
    "reported. Exits 0 only when every chunk built on every ABI. See docs/farm-usage.md.\n";
}

int command(Env& env, const std::vector<std::string>& args) {
  ParsedArgs a;
  std::string err;
  if (!parse_args(args, {"config", "commit", "targets", "abis", "chunk", "retries", "label", "poll", "report", "repo"}, {"no-sync", "help", "h"}, false, &a, &err)) {
    fprintf(stderr, "farmctl: %s\n%s", err.c_str(), kUsage);
    return 2;
  }
  if (a.has("help") || a.has("h")) { fputs(kUsage, stdout); return 0; }
  if (!a.has("config") || !a.has("commit") || !a.has("targets") || !a.pos.empty()) { fputs(kUsage, stderr); return 2; }
  FarmConfig cfg;
  Profile prof;
  if (!load_config(a.get("config"), &cfg, &err) || !load_profile(env.repo, &prof, &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return 1; }
  std::string commit;
  try { commit = resolve_commit(env, a.get("commit")); } catch (const std::exception& e) { fprintf(stderr, "farmctl: %s\n", e.what()); return 1; }
  std::vector<std::string> abis;
  { std::stringstream ss(a.get("abis", "amd64,aarch64")); std::string x; while (std::getline(ss, x, ',')) abis.push_back(x); }
  std::vector<std::string> targets;
  {
    std::ifstream f(a.get("targets"));
    if (!f) { fprintf(stderr, "farmctl: cannot read %s\n", a.get("targets").c_str()); return 1; }
    std::stringstream buf;
    buf << f.rdbuf();
    targets = parse_targets_text(buf.str(), abis);
  }
  size_t chunk = static_cast<size_t>(std::max(1, atoi(a.get("chunk", "100").c_str())));
  int retries = atoi(a.get("retries", "2").c_str());
  double poll = atof(a.get("poll", "15").c_str());
  if (!a.has("no-sync")) {
    // only workers that answer: an absent worker does not hold the run up
    std::vector<Worker> live;
    for (const auto& w : cfg.workers) if (env.room(w) >= 0) live.push_back(w);
    prepare_shards(env, cfg, commit);
    std::map<std::string, Json> res;
    std::map<std::string, std::string> errs;
    parallel(live, [&](const Worker& w) { return sync_one(env, cfg, w, commit); }, &res, &errs);
    for (const auto& kv : errs) fprintf(stderr, "%s: sync failed (%s); not used\n", kv.first.c_str(), head(kv.second, 100).c_str());
    cfg.workers.clear();
    for (const auto& w : live) if (!errs.count(w.name)) cfg.workers.push_back(w);
  }
  double t0 = env.now();
  HostRequirements reqs;
  if (!acquire_host_requirements(env, cfg, prof, commit, targets, &reqs, &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return 1; }
  Hooks hooks;
  hooks.disk_limit = 0;
  if (reqs.active()) hooks.requirements = [&](const std::vector<std::string>& t) { return reqs.of(t); };
  RunResult rr = run(env, cfg, prof, commit, targets, abis, chunk, retries, a.get("label", "fo"), poll, 0, &hooks);
  Json summary = summarize(rr.chunks, abis, targets.size());
  Json rep = Json::object();
  rep["commit"] = commit;
  rep["seconds"] = static_cast<long long>(env.now() - t0);
  rep["chunk"] = static_cast<long long>(chunk);
  rep["summary"] = summary;
  Json away = Json::array(), excluded = Json::object(), workers = Json::array();
  for (const auto& kv : rr.away) away.push(kv.first);
  for (const auto& kv : rr.excluded) excluded[kv.first] = kv.second;
  for (const auto& w : cfg.workers) workers.push(w.name);
  rep["away"] = away; rep["excluded"] = excluded; rep["workers"] = workers;
  std::string text = pretty(rep);
  if (a.has("report")) { std::ofstream f(a.get("report")); f << text << "\n"; }
  printf("%s\n", text.c_str());
  bool ok = true;
  for (const auto& kv : summary.obj()) ok = ok && kv.second.get("built").as_int() == kv.second.get("chunks").as_int() && kv.second.get("unfinished").as_int() == 0;
  return ok ? 0 : 1;
}

}  // namespace fanout
}  // namespace drv
}  // namespace farmd
