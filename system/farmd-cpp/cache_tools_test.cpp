// SPDX-License-Identifier: BSD-2-Clause
// The throwaway HTTP cache (Bazel's GET/HEAD/PUT over /ac and /cas) and the TCP relay, over loopback.
#include <chrono>
#include "cache_tools.hpp"
#include "sha256.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
Response call(int port, const std::string& method, const std::string& path, const std::string& body = "") {
  Response r;
  std::string err;
  if (!http_request("http://127.0.0.1:" + std::to_string(port), method, path, {}, body, &r, &err, 5)) r.status = -1;
  return r;
}
}  // namespace

TEST(an_unreachable_peer_costs_the_timeout_not_the_syn_retransmits) {
  // 192.0.2.1 (TEST-NET-1) never answers; FreeBSD's connect() alone would wait about 75 s
  Response r;
  std::string err;
  auto t0 = std::chrono::steady_clock::now();
  CHECK(!http_request("http://192.0.2.1:7391", "GET", "/v1/health", {}, "", &r, &err, 1));
  CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(5));
}

TEST(cache_put_get_head_and_miss) {
  TmpDir td;
  mkdir((td.path + "/ac").c_str(), 0755); mkdir((td.path + "/cas").c_str(), 0755);
  std::string root = td.path;
  HttpServer srv([root](const Request& rq) { return cache_handle(root, rq); }, 1u << 20);
  std::string err;
  CHECK(srv.listen_tcp("127.0.0.1:0", &err));
  srv.start();
  std::string body = "cached result", digest = sha256_hex(body);
  CHECK_EQ(call(srv.port(), "GET", "/cas/" + digest).status, 404);
  CHECK_EQ(call(srv.port(), "PUT", "/cas/" + digest, body).status, 200);
  Response g = call(srv.port(), "GET", "/cas/" + digest);
  CHECK_EQ(g.status, 200);
  CHECK_EQ(g.body, body);
  Response h = call(srv.port(), "HEAD", "/cas/" + digest);
  CHECK_EQ(h.status, 200);
  CHECK_EQ(h.body, std::string(""));
  // wrong digest and bad paths
  CHECK_EQ(call(srv.port(), "PUT", "/cas/" + std::string(64, '0'), "x").status, 400);
  CHECK_EQ(call(srv.port(), "GET", "/etc/passwd").status, 404);
  CHECK_EQ(call(srv.port(), "GET", "/ac/../../x").status, 404);
  // action cache entries need no content match
  std::string ac(64, 'a');
  CHECK_EQ(call(srv.port(), "PUT", "/ac/" + ac, "result").status, 200);
  Response a = call(srv.port(), "GET", "/ac/" + ac);
  CHECK_EQ(a.body, std::string("result"));
  srv.stop();
}

TEST(relay_forwards_bytes_and_reports_an_unreachable_destination) {
  HttpServer dest([](const Request& rq) { Response r; r.body = "pong:" + rq.method + ":" + rq.body; return r; });
  std::string err;
  CHECK(dest.listen_tcp("127.0.0.1:0", &err));
  dest.start();
  CacheRelay relay("127.0.0.1", dest.port());
  CHECK(relay.listen("127.0.0.1", 0, &err));
  relay.start();
  Response r = call(relay.port(), "PUT", "/x", "hello");
  CHECK_EQ(r.status, 200);
  CHECK_EQ(r.body, std::string("pong:PUT:hello"));
  relay.stop();
  dest.stop();
  CacheRelay dead("127.0.0.1", 1);
  CHECK(dead.listen("127.0.0.1", 0, &err));
  dead.start();
  CHECK_EQ(call(dead.port(), "GET", "/x").status, -1);   // the relay closes the connection
  dead.stop();
}

TEST_MAIN()
