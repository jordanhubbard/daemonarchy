// SPDX-License-Identifier: BSD-2-Clause
#include "job_client.hpp"

#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <random>
#include <thread>

namespace farmd {

bool looks_like_task_id(const std::string& s) {
  size_t dash = s.find('-');
  if (dash == std::string::npos || dash == 0 || dash + 1 >= s.size()) return false;
  for (size_t i = 0; i < dash; i++) if (s[i] < '0' || s[i] > '9') return false;
  for (size_t i = dash + 1; i < s.size(); i++) if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
  return true;
}

bool job_terminal(const std::string& s) {
  return s == "succeeded" || s == "failed" || s == "cancelled" || s == "retries-exhausted" || s == "gave-up" || s == "refused";
}

int job_exit(const std::string& s) {
  if (s == "succeeded") return kJobOk;
  if (s == "cancelled") return kJobInterrupted;
  return kJobFailed;
}

std::string new_job_key() {
  std::random_device rd;
  char b[48];
  snprintf(b, sizeof b, "job-%lld-%08x", static_cast<long long>(time(nullptr)), static_cast<unsigned>(rd()));
  return b;
}

namespace {
void nap(double s) { std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(s * 1000))); }
double now_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
FarmClient like(const FarmClient& c, const std::string& endpoint) { return FarmClient(endpoint, c.token(), c.timeout()); }
}  // namespace

void DurableJobs::learn() {
  Reply r = entry_.call("GET", "/v1/mesh/members");
  if (!r.ok()) return;
  for (const auto& m : r.body.get("members").arr()) {
    const std::string ep = m.get("endpoint").str(), name = m.get("name").str();
    if (ep.empty()) continue;
    bool have = false;
    for (auto& p : names_) if (p.first == name) { p.second = ep; have = true; }
    if (!have) names_.push_back({name, ep});
    if (ep != entry_.endpoint()) {
      bool dup = false;
      for (const auto& e : members_) if (e == ep) dup = true;
      if (!dup) members_.push_back(ep);
    }
  }
}

bool DurableJobs::available() {
  Reply r = entry_.call("GET", "/v1/mesh/members");
  if (!r.ok()) return false;
  learn();
  return true;
}

Reply DurableJobs::submit(const Json& spec, const std::string& key, int retries, const std::string& arch) {
  Json body = Json::object();
  body["spec"] = spec;
  body["key"] = key;
  if (retries >= 0) body["retries"] = static_cast<long long>(retries);
  if (!arch.empty()) body["arch"] = arch;
  return entry_.call("POST", "/v1/mesh/jobs", body.dump());
}

Reply DurableJobs::job(const std::string& key) {
  Reply last = entry_.call("GET", "/v1/mesh/jobs/" + key);
  if (last.ok()) return last;
  if (members_.empty()) learn();
  for (const auto& ep : members_) {
    Reply r = like(entry_, ep).call("GET", "/v1/mesh/jobs/" + key);
    if (r.ok()) return r;
    if (last.unreachable() && !r.unreachable()) last = r;   // an answer from a node beats silence
  }
  return last;
}

Reply DurableJobs::cancel(const std::string& key) {
  Reply last = entry_.call("POST", "/v1/mesh/jobs/" + key + "/cancel", "{}");
  if (last.ok() || !last.unreachable()) return last;
  for (const auto& ep : members_) {
    Reply r = like(entry_, ep).call("POST", "/v1/mesh/jobs/" + key + "/cancel", "{}");
    if (r.ok() || !r.unreachable()) return r;
  }
  return last;
}

bool DurableJobs::worker_client(const std::string& name, FarmClient* out) {
  for (int pass = 0; pass < 2; pass++) {
    for (const auto& p : names_) if (p.first == name) { *out = like(entry_, p.second); return true; }
    learn();   // a worker that joined after the last look
  }
  return false;
}

int DurableJobs::wait(const std::string& key, const std::string& prog, bool quiet, double poll_s, double give_up_s) {
  double silent_since = 0;
  for (;;) {
    Reply r = job(key);
    if (r.ok()) {
      silent_since = 0;
      const Json& rec = r.body.get("record");
      const std::string st = rec.get("state").str();
      if (job_terminal(st)) {
        if (!quiet) fprintf(stderr, "%s: job %s %s%s%s\n", prog.c_str(), key.c_str(), st.c_str(), rec.get("reason").str().empty() ? "" : ": ", rec.get("reason").str().c_str());
        return job_exit(st);
      }
    } else if (r.status == 404) {
      if (!quiet) fprintf(stderr, "%s: no such job %s\n", prog.c_str(), key.c_str());
      return kJobNotFound;
    } else {
      if (silent_since == 0) silent_since = now_s();
      if (now_s() - silent_since > give_up_s) { if (!quiet) fprintf(stderr, "%s: no node of the mesh answers\n", prog.c_str()); return kJobUnreachable; }
    }
    nap(poll_s);
  }
}

int DurableJobs::attach(const std::string& key, const AttachOptions& o, const std::string& prog, bool json, double poll_s, double give_up_s) {
  std::string attached;       // the attempt id last attached to
  double silent_since = 0;
  for (;;) {
    Reply r = job(key);
    if (r.status == 404) { fprintf(stderr, "%s: no such job %s\n", prog.c_str(), key.c_str()); return kJobNotFound; }
    if (!r.ok()) {
      if (silent_since == 0) silent_since = now_s();
      if (now_s() - silent_since > give_up_s) { fprintf(stderr, "%s: no node of the mesh answers\n", prog.c_str()); return kJobUnreachable; }
      nap(poll_s);
      continue;
    }
    silent_since = 0;
    const Json& rec = r.body.get("record");
    const std::string st = rec.get("state").str();
    const auto& attempts = rec.get("attempts").arr();
    const std::string cur = attempts.empty() ? "" : attempts.back().get("id").str();
    if (!cur.empty() && cur != attached) {
      const Json& at = attempts.back();
      FarmClient wc("");
      if (!worker_client(at.get("worker").str(), &wc)) { nap(poll_s); continue; }
      fprintf(stderr, "%s: job %s attempt %lld on %s: task %s\n", prog.c_str(), key.c_str(), static_cast<long long>(at.get("n").as_int()), at.get("worker").str().c_str(), cur.c_str());
      attached = cur;
      int rc = attach_job(wc, cur, o, prog, json);
      if (rc == kJobDetached || rc == kJobInterrupted) return rc;   // the job is left alone / was cancelled by the interrupt
      continue;   // re-read the job: it is over, or the worker was lost and the next attempt is being placed
    }
    if (job_terminal(st)) {
      fprintf(stderr, "%s: job %s %s%s%s\n", prog.c_str(), key.c_str(), st.c_str(), rec.get("reason").str().empty() ? "" : ": ", rec.get("reason").str().c_str());
      return job_exit(st);
    }
    nap(poll_s);   // no attempt yet (waiting for a worker), or the same attempt still being settled
  }
}

Reply DurableJobs::logs(const std::string& key, bool all, long long* skipped) {
  *skipped = 0;
  Reply r = job(key);
  if (!r.ok()) return r;
  const auto& attempts = r.body.get("record").get("attempts").arr();
  if (attempts.empty()) { Reply none; none.status = 404; none.body = Json(Json::Obj{{"error", Json("not_found")}, {"message", Json("the job has no attempt yet")}}); return none; }
  FarmClient wc("");
  if (!worker_client(attempts.back().get("worker").str(), &wc)) { Reply bad; bad.transport_error = "worker not in the mesh"; return bad; }
  const std::string id = attempts.back().get("id").str();
  return all ? wc.log_all(id) : wc.log_tail(id, 1LL << 20, skipped);
}

}  // namespace farmd
