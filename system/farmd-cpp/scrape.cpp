// SPDX-License-Identifier: BSD-2-Clause
#include "scrape.hpp"

#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>

#include "farm_args.hpp"
#include "http.hpp"
#include "json.hpp"

namespace farmd {
namespace {

// "http://host:port/prefix" + "/path" -> endpoint "http://host:port" and path "/prefix/path".
void split_url(const std::string& url, const std::string& suffix, std::string* endpoint, std::string* path) {
  size_t scheme = url.find("://");
  size_t slash = url.find('/', scheme == std::string::npos ? 0 : scheme + 3);
  *endpoint = url.substr(0, slash);
  std::string prefix = slash == std::string::npos ? "" : url.substr(slash);
  while (!prefix.empty() && prefix.back() == '/') prefix.pop_back();
  *path = prefix + suffix;
}

std::string number_text(const Json& v) {
  if (v.is_int()) return std::to_string(v.as_int());
  double d = v.as_double();
  char b[40];
  for (int prec : {15, 16, 17}) { snprintf(b, sizeof b, "%.*g", prec, d); if (strtod(b, nullptr) == d) break; }
  std::string s = b;
  if (s.find_first_of(".eEn") == std::string::npos) s += ".0";   // Python prints a float with its point
  return s;
}

bool mkdirs(const std::string& dir) {
  for (size_t p = 1; (p = dir.find('/', p)) != std::string::npos; p++) mkdir(dir.substr(0, p).c_str(), 0777);
  return mkdir(dir.c_str(), 0777) == 0 || access(dir.c_str(), W_OK) == 0;
}

void append(const std::string& path, long long now, const std::string* body) {
  std::ofstream f(path, std::ios::app);
  if (!body) { f << "# scrape " << now << " unreachable\n"; return; }
  std::string b = *body;
  while (!b.empty() && b.back() == '\n') b.pop_back();
  f << "# scrape " << now << "\n" << b << "\n";
}

}  // namespace

namespace {
bool get_suffix(const std::string& url, const std::string& suffix, int timeout_s, std::string* body) {
  std::string ep, path;
  split_url(url, suffix, &ep, &path);
  Response r;
  std::string err;
  if (!http_request(ep, "GET", path, {}, "", &r, &err, timeout_s)) return false;
  if (r.status < 200 || r.status >= 300) return false;
  *body = r.body;
  return true;
}
}  // namespace

std::string scrape_node_name(const std::string& endpoint) {
  std::string body;
  if (!get_suffix(endpoint, "/v1/capabilities", 5, &body)) return "unknown";
  Json j;
  std::string err;
  if (!Json::parse(body, &j, &err)) return "unknown";
  std::string n = j.get("node").str();
  return n.empty() ? "unknown" : n;
}

bool scrape_status_gauges(const std::string& json_body, std::string* out) {
  Json j;
  std::string err;
  if (!Json::parse(json_body, &j, &err) || !j.is_object()) return false;
  std::string o;
  for (const auto& kv : j.obj()) {
    if (!kv.second.is_number()) continue;   // only numbers become gauges: no strings, nulls or booleans
    if (!o.empty()) o += "\n";
    o += "bazel_remote_status_" + kv.first + " " + number_text(kv.second);
  }
  *out = o;
  return true;
}

bool scrape_cache_text(const std::string& url, std::string* out) {
  std::string body;
  if (get_suffix(url, "/metrics", 8, &body) && !body.empty()) {
    size_t a = body.find_first_not_of(" \t\r\n");
    if ((a != std::string::npos && body.compare(a, 6, "# TYPE") == 0) || body.find("\n# TYPE") != std::string::npos) { *out = body; return true; }
  }
  body.clear();
  if (get_suffix(url, "/status", 8, &body) && !body.empty()) return scrape_status_gauges(body, out);
  return false;
}

int scrape_main(const std::vector<std::string>& args) {
  ParsedArgs a;
  std::string err;
  static const char* usage = "usage: farmctl scrape [--interval S] [--count N] OUTDIR ENDPOINT... [-- CACHE-URL]\n";
  if (!parse_args(args, {"interval", "count"}, {"help", "h"}, true, &a, &err)) { fprintf(stderr, "farmctl: %s\n%s", err.c_str(), usage); return 2; }
  if (a.has("help") || a.has("h")) { fputs(usage, stdout); return 0; }
  if (a.pos.empty()) { fputs(usage, stderr); return 2; }
  const char* env_interval = getenv("INTERVAL");
  double interval = atof(a.get("interval", env_interval ? env_interval : "30").c_str());
  long long count = atoll(a.get("count", "0").c_str());
  std::string cache = a.tail.empty() ? "" : a.tail[0];
  std::string outdir = a.pos[0];
  if (!mkdirs(outdir)) { fprintf(stderr, "farmctl: cannot create %s\n", outdir.c_str()); return 1; }
  std::vector<std::pair<std::string, std::string>> names;
  for (size_t i = 1; i < a.pos.size(); i++) names.push_back({scrape_node_name(a.pos[i]), a.pos[i]});
  for (long long n = 1;; n++) {
    long long now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    for (const auto& ne : names) {
      std::string body;
      bool ok = get_suffix(ne.second, "/v1/metrics", 8, &body) && !body.empty();
      append(outdir + "/" + ne.first + ".prom", now, ok ? &body : nullptr);
    }
    if (!cache.empty()) {
      std::string text;
      bool ok = scrape_cache_text(cache, &text);
      append(outdir + "/cache.prom", now, ok ? &text : nullptr);
    }
    if (count && n >= count) return 0;
    if (interval > 0) std::this_thread::sleep_for(std::chrono::duration<double>(interval));
  }
}

}  // namespace farmd
