// SPDX-License-Identifier: BSD-2-Clause
#include "fleet.hpp"

#include <ctime>
#include <fstream>
#include <thread>

#include "client.hpp"
#include "config_file.hpp"
#include "ui.hpp"

namespace farmd {
namespace {

std::string read_first_line(const std::string& path) {
  std::ifstream f(path);
  std::string t;
  std::getline(f, t);
  while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
  return t;
}

Response json_resp(int status, const Json& j) {
  Response r;
  r.status = status;
  r.body = j.dump();
  r.ctype = "application/json";
  r.headers["Cache-Control"] = "no-store";
  return r;
}

Json query_worker(const WorkerEntry& w, int timeout_s) {
  Json o = Json::object();
  o["name"] = w.name;
  FarmClient c(w.endpoint, read_first_line(w.token_file), timeout_s);
  Reply st = c.status();
  if (!st.ok()) {
    o["reachable"] = false;
    o["error"] = st.unreachable() ? st.transport_error : "HTTP " + std::to_string(st.status);
    return o;
  }
  o["reachable"] = true;
  o["status"] = st.body;
  Reply caps = c.capabilities();
  if (caps.ok()) {
    o["os"] = caps.body.get("os"); o["arch"] = caps.body.get("arch"); o["node"] = caps.body.get("node");
    o["version"] = caps.body.get("farmd_version");
  }
  Json tasks = Json::array();
  for (const char* state : {"running", "queued"}) {
    Reply l = c.list(state, "", 200);
    if (l.ok()) for (const auto& t : l.body.get("tasks").arr()) tasks.push(t);
  }
  o["tasks"] = tasks;
  return o;
}

}  // namespace

bool Fleet::load(const std::string& path, std::string* err) {
  Json j;
  if (!load_config_file(path, &j, err)) return false;
  workers_.clear();
  for (const auto& w : j.get("workers").arr()) {
    WorkerEntry e;
    e.name = w.get("name").str(); e.endpoint = w.get("endpoint").str(); e.token_file = w.get("token_file").str();
    if (e.name.empty() || e.endpoint.empty()) { *err = "every worker needs a name and an endpoint"; return false; }
    workers_.push_back(e);
  }
  if (workers_.empty()) { *err = "the registry lists no workers"; return false; }
  return true;
}

Json Fleet::snapshot(int timeout_s) const {
  std::vector<Json> res(workers_.size());
  std::vector<std::thread> th;
  for (size_t i = 0; i < workers_.size(); i++) th.emplace_back([&, i] { res[i] = query_worker(workers_[i], timeout_s); });
  for (auto& t : th) t.join();
  Json arr = Json::array();
  for (auto& r : res) arr.push(r);
  Json o = Json::object();
  o["workers"] = arr;
  o["controls"] = controls;
  o["time"] = static_cast<long long>(time(nullptr));
  return o;
}

Json Fleet::action(const std::string& worker, const std::string& op, const std::string& id) const {
  Json o = Json::object();
  for (const auto& w : workers_) {
    if (w.name != worker) continue;
    FarmClient c(w.endpoint, read_first_line(w.token_file), 5);
    Reply r;
    if (op == "cancel" && !id.empty()) r = c.cancel(id);
    else if (op == "drain" || op == "undrain") r = c.call("POST", "/v1/" + op);
    else { o["ok"] = false; o["error"] = "unknown operation"; return o; }
    o["ok"] = r.ok();
    o["status"] = r.status;
    if (!r.ok()) o["error"] = r.unreachable() ? r.transport_error : r.body.get("message").str("refused");
    return o;
  }
  o["ok"] = false; o["error"] = "no such worker";
  return o;
}

Response Fleet::handle(const Request& rq) const {
  if (rq.method == "GET" && (rq.path == "/" || rq.path == "/index.html")) {
    Response r;
    r.ctype = "text/html; charset=utf-8";
    r.body = ui_fleet_page();
    r.headers["Cache-Control"] = "no-store";
    return r;
  }
  if (rq.method == "GET" && rq.path == "/api/fleet") return json_resp(200, snapshot());
  if (rq.method == "POST" && rq.path == "/api/fleet/action") {
    if (!controls) return json_resp(403, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("controls are off; start with --controls")}}));
    Json b;
    std::string err;
    if (!Json::parse(rq.body, &b, &err)) return json_resp(400, Json(Json::Obj{{"ok", Json(false)}, {"error", Json("bad JSON")}}));
    return json_resp(200, action(b.get("worker").str(), b.get("op").str(), b.get("id").str()));
  }
  return json_resp(404, Json(Json::Obj{{"error", Json("not found")}}));
}

}  // namespace farmd
