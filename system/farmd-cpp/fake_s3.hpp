// SPDX-License-Identifier: BSD-2-Clause
// An in-process S3 server for tests: path-style PUT/GET/DELETE and ListObjectsV2 (two keys a page, so paging is exercised). It checks the
// SigV4 signature and the payload hash of every request, so a client that signs wrongly gets 403 as it would from a real S3 server.
#pragma once
#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>
#include <map>
#include <mutex>
#include <string>

#include "http.hpp"
#include "s3.hpp"
#include "sha256.hpp"

namespace tu {
struct FakeS3 {
  std::string bucket = "bkt", access = "AKTEST", secret = "SKTEST/secret", region = "us-east-1";
  std::mutex mu;
  std::map<std::string, std::string> objects;   // key (without bucket) -> body
  std::atomic<bool> down{false};
  std::atomic<int> puts{0}, requests{0};
  std::unique_ptr<farmd::HttpServer> srv;
  std::string endpoint;

  static std::string enc_path(const std::string& p) {
    std::string o;
    size_t i = 0;
    while (i <= p.size()) {
      size_t j = p.find('/', i);
      if (j == std::string::npos) j = p.size();
      o += farmd::url_encode(p.substr(i, j - i));
      if (j < p.size()) o.push_back('/');
      i = j + 1;
    }
    return o;
  }
  bool signature_ok(const farmd::Request& rq) {
    std::string auth = rq.header("authorization");
    size_t sh = auth.find("SignedHeaders="), sg = auth.find("Signature=");
    if (auth.rfind("AWS4-HMAC-SHA256 Credential=" + access + "/", 0) != 0 || sh == std::string::npos || sg == std::string::npos) return false;
    std::string names = auth.substr(sh + 14, auth.find(',', sh) - sh - 14);
    std::map<std::string, std::string> hs;
    size_t i = 0;
    while (i <= names.size()) {
      size_t j = names.find(';', i);
      if (j == std::string::npos) j = names.size();
      std::string n = names.substr(i, j - i);
      hs[n] = rq.header(n);
      i = j + 1;
    }
    if (!hs.count("host") || !hs.count("x-amz-date") || !hs.count("x-amz-content-sha256")) return false;
    if (rq.header("x-amz-content-sha256") != farmd::sha256_hex(rq.body)) return false;
    std::vector<std::pair<std::string, std::string>> q;
    for (const auto& kv : rq.query) q.push_back({farmd::url_encode(kv.first), farmd::url_encode(kv.second)});
    std::sort(q.begin(), q.end());
    std::string qs;
    for (const auto& kv : q) qs += (qs.empty() ? "" : "&") + kv.first + "=" + kv.second;
    std::string want = farmd::sigv4_authorization(rq.method, enc_path(rq.path), qs, hs, rq.header("x-amz-content-sha256"), rq.header("x-amz-date"), region, access, secret);
    return want.substr(want.find("Signature=")) == auth.substr(sg);
  }
  farmd::Response handle(const farmd::Request& rq) {
    ++requests;
    farmd::Response r;
    r.ctype = "application/xml";
    if (down) { r.status = 503; r.body = "<Error><Code>SlowDown</Code><Message>down</Message></Error>"; return r; }
    if (!signature_ok(rq)) { r.status = 403; r.body = "<Error><Code>SignatureDoesNotMatch</Code><Message>bad signature</Message></Error>"; return r; }
    std::string root = "/" + bucket;
    if (rq.path != root && rq.path.rfind(root + "/", 0) != 0) { r.status = 404; r.body = "<Error><Code>NoSuchBucket</Code><Message>no bucket</Message></Error>"; return r; }
    std::string key = rq.path.size() > root.size() ? rq.path.substr(root.size() + 1) : "";
    std::lock_guard<std::mutex> g(mu);
    if (rq.method == "PUT") { objects[key] = rq.body; ++puts; return r; }
    if (rq.method == "DELETE") { objects.erase(key); r.status = 204; return r; }
    if (rq.method == "HEAD" && !key.empty()) { if (!objects.count(key)) r.status = 404; return r; }
    if (rq.method == "GET" && !key.empty()) {
      auto it = objects.find(key);
      if (it == objects.end()) { r.status = 404; r.body = "<Error><Code>NoSuchKey</Code><Message>no key</Message></Error>"; return r; }
      r.ctype = "application/octet-stream";
      r.body = it->second;
      return r;
    }
    if (rq.method == "GET") {
      std::string prefix = rq.query.count("prefix") ? rq.query.at("prefix") : "", after = rq.query.count("continuation-token") ? rq.query.at("continuation-token") : "";
      std::string xml = "<ListBucketResult><Name>" + bucket + "</Name>";
      int n = 0;
      bool more = false;
      std::string last;
      for (const auto& kv : objects) {
        if (kv.first.compare(0, prefix.size(), prefix) != 0 || (!after.empty() && kv.first <= after)) continue;
        if (n == 2) { more = true; break; }
        xml += "<Contents><Key>" + kv.first + "</Key></Contents>";
        last = kv.first;
        ++n;
      }
      xml += std::string("<IsTruncated>") + (more ? "true" : "false") + "</IsTruncated>";
      if (more) xml += "<NextContinuationToken>" + last + "</NextContinuationToken>";
      r.body = xml + "</ListBucketResult>";
      return r;
    }
    r.status = 405;
    return r;
  }
  FakeS3() {
    srv.reset(new farmd::HttpServer([this](const farmd::Request& rq) { return handle(rq); }));
    std::string err;
    srv->listen_tcp("127.0.0.1:0", &err);
    srv->start();
    endpoint = "http://127.0.0.1:" + std::to_string(srv->port());
  }
  ~FakeS3() { srv->stop(); }
  farmd::S3Options options() const {
    farmd::S3Options o;
    o.endpoint = endpoint; o.bucket = bucket; o.access_key = access; o.secret_key = secret; o.region = region; o.timeout = 3;
    return o;
  }
};
}  // namespace tu
