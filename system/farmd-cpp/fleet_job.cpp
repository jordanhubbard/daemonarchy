// SPDX-License-Identifier: BSD-2-Clause
#include "fleet_job.hpp"
#include "package_gate.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <chrono>
#include <memory>
#include <thread>

#include "client.hpp"

namespace farmd {
namespace {
double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void nap(double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); }
std::string read_tok(const std::string& path) {
  if (path.empty()) return "";
  FILE* f = fopen(path.c_str(), "r");
  if (!f) return "";
  char b[512] = "";
  if (!fgets(b, sizeof b, f)) b[0] = 0;
  fclose(f);
  std::string s = b;
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}
FarmClient client_for(const WorkerEntry& w) { return FarmClient(w.endpoint, read_tok(w.token_file), 5); }
std::optional<WorkerEntry> find(const Fleet& f, const std::string& n) {   // a copy: the fleet's list may change under a dynamic registry
  for (const auto& w : f.workers()) if (w.name == n) return w;
  return std::nullopt;
}
}  // namespace

JobResult run_job_with_retries(const Fleet& fleet, const PlaceOptions& place, const Json& spec, const std::string& key,
                               const RetryOptions& opt, const std::function<void(const std::string&)>& on_event) {
  JobResult res;
  auto say = [&](const std::string& s) { if (on_event) on_event(s); };
  std::string last_cause, last_worker, last_id;
  // The lease is the fence: the worker stops an attempt that is not renewed, by its own clock, whether or not the network works.
  const long long lease = opt.lease_seconds > 0 ? opt.lease_seconds : std::max<long long>(static_cast<long long>(std::ceil(opt.unreachable_after)), static_cast<long long>(std::ceil(3 * opt.poll)));
  double waiting_since = 0;
  std::map<std::string, std::string> refused;   // workers that would not start it (host requirements): not asked again
  for (int n = std::max(1, opt.resume_n);; ++n) {
    if (opt.still_owner && !opt.still_owner()) { res.state = "superseded"; return res; }
    // ---- place and submit attempt n
    Attempt at;
    at.n = n;
    std::optional<WorkerEntry> w;
    FarmClient* cl = nullptr;
    std::unique_ptr<FarmClient> holder;
    if (n == opt.resume_n && !opt.resume_worker.empty()) {          // a new owner re-attaches to the attempt the old owner placed
      if (auto rw = find(fleet, opt.resume_worker)) {
        holder.reset(new FarmClient(client_for(*rw)));
        w = rw; cl = holder.get(); at.worker = rw->name; at.id = opt.resume_id;
      }
    }
    while (!w) {
      std::vector<std::string> skipped;
      auto ranked = rank_workers(fleet.snapshot(2), place, &skipped);
      std::string why;
      for (const auto& s : skipped) why += (why.empty() ? "" : "; ") + s;
      size_t too_large = 0, too_large_msg_n = 0;
      std::string too_large_msg;
      for (const auto& c : ranked) {
        auto cand = find(fleet, c.name);
        if (!cand) continue;
        if (refused.count(c.name)) { why += (why.empty() ? "" : "; ") + c.name + ": " + refused[c.name]; continue; }
        Json s = spec;
        Json labels = spec.get("labels").is_object() ? spec.get("labels") : Json::object();
        labels["job"] = key; labels["attempt"] = std::to_string(n);
        if (n > 1) { labels["retry_of"] = last_id; labels["retry_cause"] = last_cause; labels["retry_from"] = last_worker; }
        s["labels"] = labels;
        if (opt.fence && !s.has("lease_seconds")) s["lease_seconds"] = static_cast<long long>(lease);
        holder.reset(new FarmClient(client_for(*cand)));
        Reply r = holder->submit(s, key + "-a" + std::to_string(n));
        if (r.ok()) { w = cand; cl = holder.get(); at.worker = cand->name; at.id = r.body.get("id").str(); break; }
        // The task is above this worker's own ceiling (its config's limits): that is about this worker, not the job. Another worker may take it.
        if (r.status == 422 && r.body.get("error").str() == "exceeds_capacity") {
          ++too_large;
          if (too_large_msg_n++ == 0) too_large_msg = r.body.get("message").str();
          why += (why.empty() ? "" : "; ") + cand->name + ": too large (" + r.body.get("message").str() + ")";
          continue;
        }
        if (!(r.unreachable() || r.back_pressure())) { res.state = "refused"; res.reason = r.body.get("error").str("refused") + ": " + r.body.get("message").str(); res.attempts.push_back(at); return res; }
        why += (why.empty() ? "" : "; ") + cand->name + ": " + (r.unreachable() ? "unreachable" : "busy");
      }
      if (w) break;
      if (!ranked.empty() && skipped.empty() && std::all_of(ranked.begin(), ranked.end(), [&](const auto& c) { return refused.count(c.name) > 0; })) {
        res.state = "refused"; res.reason = "no worker can satisfy the job's host requirements: " + why; return res;
      }
      // Every worker that could be asked said the job is too large for it, and none was skipped for a reason that may pass: no wait will help.
      if (!ranked.empty() && too_large == ranked.size() && skipped.empty()) {
        res.state = "refused"; res.reason = "exceeds_capacity: " + too_large_msg + " (on every eligible worker)"; return res;
      }
      if (waiting_since == 0) waiting_since = now();
      if (!place.arch.empty()) why += (why.empty() ? "" : " ") + std::string("[needs arch=") + normalize_arch(place.arch) + "]";
      say("waiting for an eligible worker: " + (why.empty() ? std::string("none registered") : why));
      if (opt.give_up_after > 0 && now() - waiting_since > opt.give_up_after) { res.state = "gave-up"; res.reason = why; return res; }
      nap(opt.poll);
    }
    waiting_since = 0;
    if (opt.on_attempt) opt.on_attempt(at);
    say("attempt " + std::to_string(n) + " on " + at.worker + ": " + at.id + (n > 1 ? " (after " + last_cause + " of " + last_worker + ")" : ""));
    // ---- watch it
    double last_ok = now();
    std::string lost;
    while (lost.empty()) {
      if (opt.still_owner && !opt.still_owner()) { res.state = "superseded"; res.attempts.push_back(at); return res; }
      Reply g = cl->get(at.id);
      if (g.ok()) {
        last_ok = now();
        std::string st = g.body.get("state").str();
        if (opt.fence && (st == "queued" || st == "running")) cl->heartbeat(at.id);   // best effort; a missed beat is what the lease is for
        if (st == "succeeded") { at.state = st; res.state = st; res.exit_code = 0; res.attempts.push_back(at); return res; }
        if (st == "cancelled" && g.body.get("error").str() == "lease expired") { lost = "lease-expired"; break; }
        if (st == "cancelled" && g.body.get("error").str().rfind(kRefusedPrefix, 0) == 0) {   // it never ran there
          refused[at.worker] = g.body.get("error").str();
          lost = "refused"; break;
        }
        if (st == "cancelled") { at.state = st; res.state = st; res.attempts.push_back(at); return res; }
        if (st == "failed") {
          const std::string err = g.body.get("error").str();
          // Infrastructure, not the program: the node restarted under it, farmd stopped it on the way down, or its lease ran out.
          if (err.rfind("lost:", 0) == 0) { lost = "node-restart"; break; }
          if (err == "farmd stopping") { lost = "node-stopped"; break; }
          if (err == "lease expired") { lost = "lease-expired"; break; }
          at.state = st; res.state = st; res.exit_code = static_cast<int>(g.body.get("exit_code").as_int(-1)); res.attempts.push_back(at); return res;
        }
      } else if (g.status == 404) {
        lost = "node-restart";
      } else if (g.unreachable()) {
        if (now() - last_ok >= opt.unreachable_after) lost = "unreachable";
      } else if (g.status == 401 || g.status == 403) {
        res.state = "refused"; res.reason = "the worker refused this client"; res.attempts.push_back(at); return res;
      }
      if (lost.empty()) nap(opt.poll);
    }
    at.state = lost == "refused" ? "refused" : "lost"; at.cause = lost;
    res.attempts.push_back(at);
    if (opt.on_attempt) opt.on_attempt(at);
    say(lost == "refused" ? "worker " + at.worker + " would not start the job (" + refused[at.worker] + ")" : "worker " + at.worker + " lost the job (" + lost + ")");
    if (lost != "refused" && n > opt.retries + static_cast<int>(refused.size())) { res.state = "retries-exhausted"; return res; }
    last_cause = lost; last_worker = at.worker; last_id = at.id;
    nap(opt.min_interval);
  }
}

Json job_chain(const Fleet& fleet, const std::string& key) {
  Json out = Json::array();
  for (const auto& w : fleet.workers()) {
    FarmClient c = client_for(w);
    Reply r = c.list("", "job:" + key, 200);
    if (!r.ok()) continue;
    Json tasks = r.body.get("tasks");
    for (const auto& t : tasks.arr()) {
      Json o = Json::object();
      o["worker"] = w.name; o["task"] = t;
      out.push(o);
    }
  }
  std::vector<Json> v(out.arr().begin(), out.arr().end());
  std::sort(v.begin(), v.end(), [](const Json& a, const Json& b) { return atoi(a.get("task").get("labels").get("attempt").str("0").c_str()) < atoi(b.get("task").get("labels").get("attempt").str("0").c_str()); });
  Json sorted = Json::array();
  for (auto& x : v) sorted.push(x);
  return sorted;
}

}  // namespace farmd
