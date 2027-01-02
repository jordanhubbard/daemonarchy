// SPDX-License-Identifier: BSD-2-Clause
#include "task.hpp"

namespace farmd {

Json Task::to_json(bool internal) const {
  Json o = Json::object();
  o["id"] = id; o["client"] = client; o["kind"] = kind; o["state"] = state;
  Json a = Json::array();
  for (const auto& s : args) a.push(s);
  o["args"] = a;
  if (!host_packages.empty()) {
    Json pk = Json::array();
    for (const auto& s : host_packages) pk.push(s);
    o["requires"] = Json(Json::Obj{{"packages", pk}});
  }
  o["priority"] = priority;
  Json l = Json::object();
  for (const auto& kv : labels) l[kv.first] = kv.second;
  o["labels"] = l;
  Json r = Json::object();
  r["wall_seconds"] = res.wall_seconds; r["cpu_seconds"] = res.cpu_seconds; r["mem_bytes"] = res.mem_bytes;
  r["disk_bytes"] = res.disk_bytes; r["log_bytes"] = res.log_bytes; r["cpus"] = res.cpus;
  o["resources"] = r;
  o["created"] = created;
  o["started"] = started > 0 ? Json(started) : Json();
  o["finished"] = finished > 0 ? Json(finished) : Json();
  o["exit_code"] = exit_code >= 0 ? Json(exit_code) : Json();
  o["signal"] = signal > 0 ? Json(signal) : Json();
  o["error"] = error.empty() ? Json() : Json(error);
  o["request_id"] = request_id.empty() ? Json() : Json(request_id);
  o["usage"] = usage;
  if (!on_stall.empty()) o["on_stall"] = on_stall;
  if (attempts) o["attempts"] = attempts;
  o["lease_seconds"] = lease_seconds > 0 ? Json(lease_seconds) : Json();
  o["lease_expires"] = lease_expires > 0 ? Json(lease_expires) : Json();
  if (internal) {
    o["submit_uid"] = static_cast<long long>(submit_uid); o["submit_gid"] = static_cast<long long>(submit_gid); o["seq"] = seq; o["pid"] = pid; o["proc_start"] = proc_start;
  }
  return o;
}

bool Task::from_json(const Json& j, Task* t) {
  if (!j.is_object() || !j.get("id").is_string()) return false;
  t->id = j.get("id").str(); t->client = j.get("client").str(); t->kind = j.get("kind").str();
  t->state = j.get("state").str("queued");
  t->args.clear();
  for (const auto& a : j.get("args").arr()) t->args.push_back(a.str());
  t->priority = static_cast<int>(j.get("priority").as_int());
  t->host_packages.clear();
  for (const auto& p : j.get("requires").get("packages").arr()) t->host_packages.push_back(p.str());
  t->labels.clear();
  for (const auto& kv : j.get("labels").obj()) t->labels[kv.first] = kv.second.str();
  const Json& r = j.get("resources");
  t->res.wall_seconds = r.get("wall_seconds").as_int(3600); t->res.cpu_seconds = r.get("cpu_seconds").as_int(3600);
  t->res.mem_bytes = r.get("mem_bytes").as_int(2LL << 30); t->res.disk_bytes = r.get("disk_bytes").as_int(2LL << 30);
  t->res.log_bytes = r.get("log_bytes").as_int(4LL << 20); t->res.cpus = static_cast<int>(r.get("cpus").as_int(1));
  t->created = j.get("created").as_double(); t->started = j.get("started").as_double();
  t->finished = j.get("finished").as_double();
  t->on_stall = j.get("on_stall").str(); t->attempts = static_cast<int>(j.get("attempts").as_int(0));
  t->exit_code = static_cast<int>(j.get("exit_code").as_int(-1)); t->signal = static_cast<int>(j.get("signal").as_int(0));
  t->error = j.get("error").str(); t->request_id = j.get("request_id").str();
  t->usage = j.get("usage"); if (!t->usage.is_object()) t->usage = Json::object();
  t->lease_seconds = j.get("lease_seconds").as_int(); t->lease_expires = j.get("lease_expires").as_double();
  t->submit_uid = static_cast<long>(j.get("submit_uid").as_int(-1)); t->submit_gid = static_cast<long>(j.get("submit_gid").as_int(-1));
  t->seq = j.get("seq").as_int(); t->pid = static_cast<int>(j.get("pid").as_int()); t->proc_start = j.get("proc_start").str();
  return true;
}

}  // namespace farmd
