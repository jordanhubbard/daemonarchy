// SPDX-License-Identifier: BSD-2-Clause
#include "api.hpp"
#include "mesh.hpp"
#include "srcsync_service.hpp"
#include "ui.hpp"
#include "update.hpp"

#include <regex>

#include "version.hpp"

namespace farmd {
namespace {

Response json_response(int status, const Json& j, std::map<std::string, std::string> h = {}) {
  Response r;
  r.status = status; r.body = j.dump(); r.headers = std::move(h);
  r.headers["X-Farmd-API-Version"] = "1";
  return r;
}

Response error_response(const ApiError& e) {
  std::map<std::string, std::string> h;
  if ((e.status == 429 || e.status == 503) && e.extra.has("retry_after")) h["Retry-After"] = std::to_string(e.extra.get("retry_after").as_int());
  return json_response(e.status, e.body(), h);
}

Json op(const char* summary, const char* tag, bool auth = true) {
  Json o = Json::object();
  o["summary"] = summary; o["tags"] = Json(Json::Arr{Json(tag)});
  Json resp = Json::object();
  resp["200"] = Json(Json::Obj{{"description", Json("OK")}});
  resp["default"] = Json(Json::Obj{{"description", Json("Error")}});
  o["responses"] = resp;
  if (auth) o["security"] = Json(Json::Arr{Json(Json::Obj{{"bearer", Json::array()}}), Json::object()});
  return o;
}

}  // namespace

Json openapi_spec() {
  Json paths = Json::object();
  auto add = [&](const char* path, const char* method, const char* summary, const char* tag, bool auth = true) { paths[path][method] = op(summary, tag, auth); };
  add("/v1/health", "get", "Liveness probe", "probe", false);
  add("/v1/ready", "get", "Readiness probe (503 while draining or stalled)", "probe", false);
  add("/v1/openapi.json", "get", "This document", "probe", false);
  add("/v1/metrics", "get", "Prometheus text metrics", "ops");
  add("/v1/capabilities", "get", "Versions, features, kinds, resources, utilization", "discovery");
  add("/v1/status", "get", "Utilization, accepting level, counts", "discovery");
  add("/v1/events", "get", "Terminal transitions after a sequence (after=N&wait=S long-polls up to S seconds; after=-1 returns the current sequence)", "tasks");
  add("/v1/tasks", "get", "List tasks", "tasks");
  add("/v1/tasks", "post", "Submit a task (idempotency_key or Idempotency-Key makes retries safe); 429/503 with Retry-After on back-pressure", "tasks");
  add("/v1/tasks/{id}", "get", "Get a task", "tasks");
  add("/v1/tasks/{id}", "patch", "Update priority, labels, resources", "tasks");
  add("/v1/tasks/{id}", "delete", "Delete a finished task", "tasks");
  add("/v1/tasks/{id}/cancel", "post", "Cancel a queued or running task", "tasks");
  add("/v1/tasks/{id}/heartbeat", "post", "Renew the task's lease", "tasks");
  add("/v1/tasks/{id}/logs", "get", "Combined stdout and stderr", "tasks");
  add("/v1/tasks/{id}/artifacts", "get", "List result files", "tasks");
  add("/v1/tasks/{id}/artifacts/{path}", "get", "Download a result file", "tasks");
  add("/v1/mesh/members", "get", "Mesh membership as this node sees it (alive, suspect, dead)", "mesh");
  add("/v1/mesh/src", "post", "Which live members hold each of the given source shards: {sha:[...]} -> {holders:{sha:[endpoint]}}", "mesh");
  add("/v1/src/index", "get", "This node's source shard digests and their generation (no token: content-addressed); ?since=GEN&inst=ID answers with only the change since GEN", "mesh", false);
  add("/v1/mesh/jobs", "post", "Submit a mesh job: this node owns it, replicates it, and another node takes it over if this one dies", "mesh");
  add("/v1/mesh/jobs", "get", "The merged job ledger of the mesh (local=1: this node only)", "mesh");
  add("/v1/pool/{id}", "post", "Open (create) a shared task pool hosted by this node: {config?}; GET shows depth, claimed, running, done, failed, stolen", "pool");
  add("/v1/pool/{id}/items", "post", "Add work items {items:[{id,kind,abi,priority,payload,hint}]} (idempotent by id); GET lists them", "pool");
  add("/v1/pool/{id}/claim", "post", "Claim up to want items: {worker,slots,running,queued,want,abis?} -> claims with epoch, ttl_s, payload, hint; may steal", "pool");
  add("/v1/pool/{id}/begin", "post", "Verify a claim before work (compare-and-swap claimed->running): {worker,item,epoch} -> ok|stolen|done", "pool");
  add("/v1/pool/{id}/heartbeat", "post", "Renew the lease of a running item: {worker,item,epoch} -> ok|lost", "pool");
  add("/v1/pool/{id}/complete", "post", "Report an item ended (first success wins): {worker,item,epoch,ok,retry?,result?} -> accepted|duplicate|ignored", "pool");
  add("/v1/pool/{id}/release", "post", "Give an unstarted claim back to the pool: {worker,item,epoch}", "pool");
  add("/v1/pool/{id}/events", "get", "Pool events after a sequence number (claim, steal, begin, done, requeue, ...): ?after=N", "pool");
  add("/v1/srcsync/assemble", "post", "Assemble a source tree from a shard manifest (a job; mesh holders first, then the manifest's URLs): {manifest, tree, base?, cache?, mesh?}", "srcsync");
  add("/v1/srcsync/gc", "post", "Drop old trees (not the newest ones, not those a task builds in) and the shards only they used: {farm_dir, cache?, keep?}", "srcsync");
  add("/v1/srcsync/jobs/{id}", "get", "State of an assemble or gc job", "srcsync");
  add("/v1/drain", "post", "Stop accepting work; running tasks finish", "ops");
  add("/v1/undrain", "post", "Resume accepting work", "ops");
  Json spec = Json::object();
  spec["openapi"] = "3.0.3";
  spec["info"] = Json(Json::Obj{{"title", Json("farmd")}, {"version", Json(std::string("1 (farmd ") + kVersion + ")")}});
  spec["paths"] = paths;
  spec["components"] = Json(Json::Obj{{"securitySchemes", Json(Json::Obj{{"bearer", Json(Json::Obj{{"type", Json("http")}, {"scheme", Json("bearer")}})}})}});
  return spec;
}

Response handle_request(Farm& farm, Auth& auth, const Request& rq) {
  try {
    const std::string& path = rq.path;
    const std::string& m = rq.method;
    if (m == "GET" && path == "/v1/health") {
      Json o = Json::object();
      o["status"] = "ok"; o["farmd_version"] = farm.version(); o["api_version"] = 1;
      return json_response(200, o);
    }
    if (m == "GET" && (path == "/ui" || path == "/ui/")) {  // static page; its data calls carry the token like any client
      Response r;
      r.ctype = "text/html; charset=utf-8";
      r.body = ui_node_page();
      r.headers["Cache-Control"] = "no-store";
      return r;
    }
    if (m == "GET" && path.rfind("/v1/src/", 0) == 0) {   // content-addressed source shards: the reader verifies the digest, so no token is needed
      Mesh* mesh = farm.mesh();
      if (!mesh) throw ApiError{404, "not_found", "the mesh is not configured"};
      if (path == "/v1/src/index") {
        auto sc = rq.query.find("since"), in = rq.query.find("inst");
        return json_response(200, mesh->src_index(sc == rq.query.end() ? -1 : atoll(sc->second.c_str()), in == rq.query.end() ? "" : in->second, rq.query.count("packed") != 0));
      }
      Response r;
      r.body_file = mesh->src_path(path.substr(8));   // streamed from the file: a shard is never held whole in memory
      if (r.body_file.empty()) throw ApiError{404, "not_found", "this node does not hold that shard"};
      r.ctype = "application/octet-stream";
      return r;
    }
    if (m == "GET" && path == "/v1/openapi.json") return json_response(200, openapi_spec());
    if (m == "GET" && path == "/v1/ready") {
      Json b;
      bool ok = farm.ready(&b);
      return json_response(ok ? 200 : 503, b);
    }
    auto client = rq.unix_peer ? std::optional<Client>(farm.unix_client(rq.peer_uid)) : auth.authenticate(rq.header("authorization"));
    if (!client) return json_response(401, Json(Json::Obj{{"error", Json("unauthorized")}, {"message", Json("authentication required")}}), {{"WWW-Authenticate", "Bearer"}});
    const Client& c = *client;
    std::string need = m == "GET" ? "read" : "submit";
    if (path.rfind("/v1/update", 0) == 0 || path == "/v1/drain" || path == "/v1/undrain") need = "admin";
    if (!c.has_scope(need)) throw ApiError{403, "forbidden", "token lacks the " + need + " scope"};

    if (path.rfind("/v1/update", 0) == 0) {
      Updater* up = farm.updater();
      if (!up) throw ApiError{404, "not_found", "updates are not configured"};
      if (m == "GET" && path == "/v1/update") return json_response(200, up->state());
      if (m == "POST" && path == "/v1/update/check") return json_response(200, up->check_now());
      if (m == "POST" && path == "/v1/update/push") {
        Json r = up->push(rq.body, rq.header("x-farmd-version"), rq.header("x-farmd-signature"), rq.header("x-farmd-apply") == "now");
        return json_response(r.get("result").str() == "error" || r.get("result").str() == "install failed" ? 422 : 200, r);
      }
      throw ApiError{404, "not_found", "no such endpoint"};
    }
    if (path.rfind("/v1/srcsync/", 0) == 0) {
      SrcService& svc = farm.srcsync();
      if (m == "GET" && path.rfind("/v1/srcsync/jobs/", 0) == 0) return json_response(200, svc.job(path.substr(17)));
      if (m == "POST" && (path == "/v1/srcsync/assemble" || path == "/v1/srcsync/gc")) {
        Json body;
        std::string err;
        if (!Json::parse(rq.body.empty() ? "{}" : rq.body, &body, &err) || !body.is_object()) throw ApiError{400, "bad_request", "body is not a JSON object"};
        return json_response(202, path == "/v1/srcsync/gc" ? svc.gc(body) : svc.assemble(body));
      }
      throw ApiError{404, "not_found", "no such endpoint"};
    }
    if (path == "/v1/pool" || path.rfind("/v1/pool/", 0) == 0) {   // the shared task pool (pool.hpp): this farmd is the authority of the pools it hosts
      Json body = Json::object();
      if (m == "POST") {
        std::string err;
        if (!Json::parse(rq.body.empty() ? "{}" : rq.body, &body, &err) || !body.is_object()) throw ApiError{400, "bad_request", "body is not a JSON object"};
      }
      std::string q;
      for (const auto& kv : rq.query) q += (q.empty() ? "" : "&") + kv.first + "=" + kv.second;
      int code = 200;
      Json out = farm.pools().handle(m, path.substr(8), q, body, &code);
      return json_response(code, out);
    }
    if (path.rfind("/v1/mesh", 0) == 0) {
      Mesh* mesh = farm.mesh();
      if (!mesh) throw ApiError{404, "not_found", "the mesh is not configured"};
      Json body = Json::object();
      if (m == "POST") {
        std::string err;
        if (!Json::parse(rq.body.empty() ? "{}" : rq.body, &body, &err)) throw ApiError{400, "bad_request", "body is not JSON"};
      }
      if (m == "GET" && path == "/v1/mesh/members") return json_response(200, mesh->members());
      if (m == "POST" && path == "/v1/mesh/src") return json_response(200, mesh->src_holders(body));
      if (m == "POST" && path == "/v1/mesh/gossip") return json_response(200, mesh->gossip(body));
      if (m == "POST" && path == "/v1/mesh/replicate") return json_response(200, mesh->replicate(body.get("record")));
      if (path == "/v1/mesh/jobs") {
        if (m == "POST") return json_response(201, mesh->submit(body));
        if (m == "GET") return json_response(200, mesh->jobs(rq.query.count("local") != 0));
      }
      static const std::regex mesh_re("/v1/mesh/jobs/([A-Za-z0-9._-]+)(?:/(claim|cancel))?");
      std::smatch ms;
      if (std::regex_match(path, ms, mesh_re)) {
        if (m == "GET" && ms[2].str().empty()) return json_response(200, mesh->job(ms[1]));
        if (m == "POST" && ms[2].str() == "claim") return json_response(200, mesh->claim(ms[1], body));
        if (m == "POST" && ms[2].str() == "cancel") return json_response(200, mesh->cancel(ms[1]));
      }
      throw ApiError{404, "not_found", "no such endpoint"};
    }
    if (m == "GET" && path == "/v1/capabilities") return json_response(200, farm.capabilities(c));
    if (m == "GET" && path == "/v1/status") return json_response(200, farm.status());
    if (m == "GET" && path == "/v1/metrics") { Response r; r.body = farm.metrics(); r.ctype = "text/plain; version=0.0.4; charset=utf-8"; return r; }
    if (m == "POST" && (path == "/v1/drain" || path == "/v1/undrain")) return json_response(200, farm.drain(path == "/v1/drain"));
    if (m == "GET" && path == "/v1/events") {   // the event stream: SSE when asked for (Accept: text/event-stream), else one JSON answer (long-poll)
      auto q = [&](const char* k) { auto it = rq.query.find(k); return it == rq.query.end() ? std::string() : it->second; };
      EventBus::Who who{c.name, c.admin()};
      std::string types = q("types");
      std::string last_id = rq.header("last-event-id");
      long long after = !q("after").empty() ? atoll(q("after").c_str()) : !last_id.empty() ? atoll(last_id.c_str()) : -1;
      if (rq.header("accept").find("text/event-stream") != std::string::npos) {
        if (farm.bus().open_streams() >= EventBus::kMaxStreams) {
          ApiError e{503, "overloaded", "too many open event streams"};
          e.extra["retry_after"] = 30;
          throw e;
        }
        Response r;
        r.ctype = "text/event-stream";
        Farm* fp = &farm;
        r.stream = [fp, who, after, types](const std::function<bool(const std::string&)>& write) { fp->bus().stream(who, after, types, write); };
        return r;
      }
      return json_response(200, farm.bus().read(who, after, atof(q("wait").c_str()), std::max(1, std::min(1000, q("limit").empty() ? 500 : atoi(q("limit").c_str()))), types));
    }
    if (path == "/v1/tasks") {
      if (m == "POST") {
        Json body;
        std::string err;
        if (!Json::parse(rq.body.empty() ? "{}" : rq.body, &body, &err)) throw ApiError{400, "bad_request", "body is not JSON"};
        std::string key = rq.header("idempotency-key");
        if (!key.empty() && body.is_object() && !body.has("idempotency_key")) body["idempotency_key"] = key;
        Json t = farm.submit(c, body);
        if (t.get("idempotent_replay").as_bool()) return json_response(200, t, {{"Idempotent-Replay", "true"}});
        return json_response(201, t);
      }
      if (m == "GET") {
        auto q = [&](const char* k) { auto it = rq.query.find(k); return it == rq.query.end() ? std::string() : it->second; };
        int limit = rq.query.count("limit") ? atoi(q("limit").c_str()) : 200;
        return json_response(200, farm.list(c, q("state"), q("label"), limit));
      }
    }
    static const std::regex id_re("/v1/tasks/([0-9]{10}-[0-9a-f]{8})(?:/(cancel|heartbeat|logs|artifacts)(?:/(.+))?)?");
    std::smatch sm;
    if (std::regex_match(path, sm, id_re)) {
      std::string id = sm[1], opn = sm[2], rest = sm[3];
      if (opn.empty()) {
        if (m == "GET") return json_response(200, farm.get(c, id));
        if (m == "PATCH") {
          Json body;
          std::string err;
          if (!Json::parse(rq.body, &body, &err)) throw ApiError{400, "bad_request", "body is not JSON"};
          return json_response(200, farm.update(c, id, body));
        }
        if (m == "DELETE") { farm.remove(c, id); return json_response(200, Json(Json::Obj{{"deleted", Json(id)}})); }
      } else if (opn == "cancel" && m == "POST") return json_response(200, farm.cancel(c, id));
      else if (opn == "heartbeat" && m == "POST") return json_response(200, farm.heartbeat(c, id));
      else if (opn == "logs" && m == "GET") {
        long long size = 0;
        auto q = [&](const char* k, long long d) { auto it = rq.query.find(k); return it == rq.query.end() ? d : atoll(it->second.c_str()); };
        std::string data = farm.logs(c, id, q("offset", 0), q("limit", 1 << 20), &size);
        Response r;
        r.body = data; r.ctype = "text/plain; charset=utf-8"; r.headers["X-Farmd-Log-Size"] = std::to_string(size);
        return r;
      } else if (opn == "artifacts" && m == "GET") {
        if (rest.empty()) return json_response(200, farm.artifacts(c, id));
        std::string p = farm.artifact_path(c, id, rest);
        Response r;
        FILE* f = fopen(p.c_str(), "rb");
        if (!f) throw ApiError{404, "not_found", "no such artifact"};
        char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) r.body.append(buf, n);
        fclose(f);
        r.ctype = "application/octet-stream";
        return r;
      }
    }
    throw ApiError{404, "not_found", "no such endpoint"};
  } catch (const ApiError& e) {
    return error_response(e);
  } catch (const std::exception& e) {
    log_event("internal.error", Json(Json::Obj{{"error", Json(std::string(e.what()))}}));
    return json_response(500, Json(Json::Obj{{"error", Json("internal")}, {"message", Json("internal error")}}));
  }
}

}  // namespace farmd
