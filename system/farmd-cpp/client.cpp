// SPDX-License-Identifier: BSD-2-Clause
#include "client.hpp"

#include <cstdlib>

namespace farmd {

int Reply::retry_after() const {
  auto it = headers.find("retry-after");
  return it == headers.end() ? 0 : atoi(it->second.c_str());
}

Reply FarmClient::call(const std::string& method, const std::string& path, const std::string& body, const std::map<std::string, std::string>& hdrs) const {
  Reply r;
  std::map<std::string, std::string> h = hdrs;
  if (!token_.empty()) h["Authorization"] = "Bearer " + token_;
  if (!body.empty()) h["Content-Type"] = "application/json";
  Response resp;
  std::string err;
  if (!http_request(ep_, method, path, h, body, &resp, &err, timeout_)) {
    r.transport_error = err.empty() ? "connection failed" : err;
    return r;
  }
  r.status = resp.status;
  r.raw = resp.body;
  for (const auto& kv : resp.headers) {
    std::string k = kv.first;
    for (auto& c : k) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    r.headers[k] = kv.second;
  }
  std::string perr;
  Json j;
  if (Json::parse(resp.body, &j, &perr)) r.body = j;
  return r;
}

Reply FarmClient::submit(const Json& spec, const std::string& key) const {
  std::map<std::string, std::string> h;
  if (!key.empty()) h["Idempotency-Key"] = key;
  return call("POST", "/v1/tasks", spec.dump(), h);
}

Reply FarmClient::list(const std::string& state, const std::string& label, int limit) const {
  std::string p = "/v1/tasks?limit=" + std::to_string(limit);
  if (!state.empty()) p += "&state=" + url_encode(state);
  if (!label.empty()) p += "&label=" + url_encode(label);
  return call("GET", p);
}

Reply FarmClient::logs(const std::string& id, long long offset) const {
  return call("GET", "/v1/tasks/" + id + "/logs?offset=" + std::to_string(offset));
}

bool is_terminal_state(const std::string& s) { return s == "succeeded" || s == "failed" || s == "cancelled"; }

}  // namespace farmd
