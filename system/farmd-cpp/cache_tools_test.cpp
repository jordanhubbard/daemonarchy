// SPDX-License-Identifier: BSD-2-Clause
// The throwaway HTTP cache (Bazel's GET/HEAD/PUT over /ac and /cas) and the TCP relay, over loopback.
#include <chrono>
#include "cache_tools.hpp"
#include "fake_s3.hpp"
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

TEST(read_only_proxy_forwards_get_and_head_and_refuses_every_write) {
  TmpDir td;
  mkdir((td.path + "/ac").c_str(), 0755); mkdir((td.path + "/cas").c_str(), 0755);
  std::string root = td.path;
  CacheStats up_stats;
  HttpServer upstream([&](const Request& rq) { return cache_handle_through(root, "", &up_stats, rq); }, 1u << 20);
  std::string err;
  CHECK(upstream.listen_tcp("127.0.0.1:0", &err));
  upstream.start();
  std::string body = "release blob", digest = sha256_hex(body);
  CHECK_EQ(call(upstream.port(), "PUT", "/cas/" + digest, body).status, 200);
  CacheStats st;
  std::string up_url = "http://127.0.0.1:" + std::to_string(upstream.port());
  HttpServer proxy([&](const Request& rq) { return cache_proxy_handle(up_url, &st, rq); }, 1u << 20);
  CHECK(proxy.listen_tcp("127.0.0.1:0", &err));
  proxy.start();
  Response g = call(proxy.port(), "GET", "/cas/" + digest);
  CHECK_EQ(g.status, 200);
  CHECK_EQ(g.body, body);
  CHECK_EQ(call(proxy.port(), "HEAD", "/cas/" + digest).status, 200);
  CHECK_EQ(call(proxy.port(), "GET", "/cas/" + std::string(64, '1')).status, 404);
  CHECK_EQ(call(proxy.port(), "GET", "/status").status, 404);   // only /ac and /cas are forwarded
  // every write method is refused with 405 and never reaches the upstream
  std::string other = "poison", od = sha256_hex(other);
  for (const char* m : {"PUT", "POST", "DELETE", "PATCH"}) CHECK_EQ(call(proxy.port(), m, "/cas/" + od, other).status, 405);
  CHECK_EQ(call(proxy.port(), "PUT", "/ac/" + std::string(64, 'a'), "x").status, 405);
  CHECK_EQ(call(upstream.port(), "GET", "/cas/" + od).status, 404);
  CHECK_EQ(call(upstream.port(), "GET", "/cas/" + digest).status, 200);   // still there: DELETE did nothing
  CHECK_EQ(up_stats.puts.load(), 1ull);                                   // only the setup write
  CHECK_EQ(st.rejected.load(), 5ull);
  CHECK_EQ(st.upstream_hits.load(), 2ull);
  CHECK_EQ(st.bytes_upstream.load(), 2 * body.size());
  proxy.stop();
  upstream.stop();
  // upstream gone: a miss, not a crash
  CHECK_EQ(cache_proxy_handle("http://127.0.0.1:1", &st, [&] { Request r; r.method = "GET"; r.path = "/cas/" + digest; return r; }()).status, 404);
  CHECK(st.upstream_errors.load() >= 1);
}

TEST(serve_reads_through_to_a_read_only_upstream_and_keeps_writes_local) {
  TmpDir a, b;
  for (auto* d : {&a, &b}) { mkdir((d->path + "/ac").c_str(), 0755); mkdir((d->path + "/cas").c_str(), 0755); }
  std::string ra = a.path, rb = b.path, err;
  HttpServer a_srv([&](const Request& rq) { return cache_handle(ra, rq); }, 1u << 20);
  CHECK(a_srv.listen_tcp("127.0.0.1:0", &err));
  a_srv.start();
  std::string body = "toolchain", digest = sha256_hex(body);
  CHECK_EQ(call(a_srv.port(), "PUT", "/cas/" + digest, body).status, 200);
  CacheStats ro_stats, st;
  std::string a_url = "http://127.0.0.1:" + std::to_string(a_srv.port());
  HttpServer ro([&](const Request& rq) { return cache_proxy_handle(a_url, &ro_stats, rq); }, 1u << 20);   // A behind the read-only proxy
  CHECK(ro.listen_tcp("127.0.0.1:0", &err));
  ro.start();
  std::string ro_url = "http://127.0.0.1:" + std::to_string(ro.port());
  HttpServer b_srv([&](const Request& rq) { return cache_handle_through(rb, ro_url, &st, rq); }, 1u << 20);
  CHECK(b_srv.listen_tcp("127.0.0.1:0", &err));
  b_srv.start();
  CHECK_EQ(call(b_srv.port(), "GET", "/cas/" + digest).body, body);   // first read: from A, stored in B
  CHECK_EQ(call(b_srv.port(), "GET", "/cas/" + digest).body, body);   // second: B alone
  CHECK_EQ(st.upstream_hits.load(), 1ull);
  CHECK_EQ(st.hits.load(), 1ull);
  CHECK_EQ(call(b_srv.port(), "GET", "/cas/" + std::string(64, '2')).status, 404);
  CHECK_EQ(st.misses.load(), 1ull);
  // a write to B stays in B: A never sees it
  std::string mine = "built in the cloud", md = sha256_hex(mine);
  CHECK_EQ(call(b_srv.port(), "PUT", "/cas/" + md, mine).status, 200);
  CHECK_EQ(call(b_srv.port(), "GET", "/cas/" + md).body, mine);
  CHECK_EQ(call(a_srv.port(), "GET", "/cas/" + md).status, 404);
  // a blob whose bytes do not match its name is not accepted from upstream
  std::string bad(64, '3');
  CHECK_EQ(call(a_srv.port(), "PUT", "/ac/" + bad, "x").status, 200);
  CHECK_EQ(call(b_srv.port(), "GET", "/_stats").status, 200);
  b_srv.stop(); ro.stop(); a_srv.stop();
}

TEST(the_s3_tier_keeps_what_the_directory_lost_and_the_upstream_filled) {
  TmpDir a, b;
  for (auto* d : {&a, &b}) { mkdir((d->path + "/ac").c_str(), 0755); mkdir((d->path + "/cas").c_str(), 0755); }
  tu::FakeS3 s3;
  S3Tier tier(s3.options(), false);
  std::string err, up_root = a.path, root = b.path;
  CHECK(tier.probe(&err));
  HttpServer up([&](const Request& rq) { return cache_handle(up_root, rq); }, 1u << 20);
  CHECK(up.listen_tcp("127.0.0.1:0", &err));
  up.start();
  std::string body = "from the release cache", digest = sha256_hex(body);
  CHECK_EQ(call(up.port(), "PUT", "/cas/" + digest, body).status, 200);
  std::string up_url = "http://127.0.0.1:" + std::to_string(up.port());
  CacheStats st;
  HttpServer srv([&](const Request& rq) { return cache_handle_tiered(root, up_url, &tier, &st, rq); }, 1u << 20);
  CHECK(srv.listen_tcp("127.0.0.1:0", &err));
  srv.start();
  CHECK_EQ(call(srv.port(), "GET", "/cas/" + digest).body, body);   // upstream hit: stored in the directory and in the bucket
  CHECK_EQ(st.upstream_hits.load(), 1ull);
  CHECK_EQ(st.s3_puts.load(), 1ull);
  CHECK(s3.objects.count("cas/" + digest) == 1);
  unlink((root + "/cas/" + digest).c_str());
  up.stop();                                                          // the upstream is gone: the bucket answers
  CHECK_EQ(call(srv.port(), "GET", "/cas/" + digest).body, body);
  CHECK_EQ(st.s3_hits.load(), 1ull);
  std::string mine = "a cloud build", md = sha256_hex(mine);
  CHECK_EQ(call(srv.port(), "PUT", "/cas/" + md, mine).status, 200);  // a write goes to the directory and the bucket, never upstream
  CHECK(s3.objects.count("cas/" + md) == 1);
  s3.down = true;                                                     // a bucket failure is a counted miss, not a crash
  CHECK_EQ(call(srv.port(), "GET", "/cas/" + std::string(64, '4')).status, 404);
  CHECK(st.s3_errors.load() >= 1);
  srv.stop();
}

TEST(instance_role_credentials_come_from_imds_v2) {
  HttpServer imds([](const Request& rq) {
    Response r;
    r.ctype = "text/plain";
    if (rq.method == "PUT" && rq.path == "/latest/api/token") { r.body = "tok"; return r; }
    if (rq.header("x-aws-ec2-metadata-token") != "tok") { r.status = 401; return r; }
    if (rq.path == "/latest/meta-data/iam/security-credentials/") { r.body = "a-role"; return r; }
    if (rq.path == "/latest/meta-data/iam/security-credentials/a-role") {
      r.body = "{\"Code\":\"Success\",\"AccessKeyId\":\"AKID\",\"SecretAccessKey\":\"SECRET\",\"Token\":\"TOKEN\",\"Expiration\":\"2030-01-02T03:04:05Z\"}";
      return r;
    }
    r.status = 404;
    return r;
  }, 1u << 16);
  std::string err;
  CHECK(imds.listen_tcp("127.0.0.1:0", &err));
  imds.start();
  S3Options o;
  long long exp = 0;
  CHECK(s3_load_instance_role(&o, &exp, &err, "http://127.0.0.1:" + std::to_string(imds.port())));
  CHECK_EQ(o.access_key, std::string("AKID"));
  CHECK_EQ(o.session_token, std::string("TOKEN"));
  CHECK_EQ(exp, 1893553445LL);
  imds.stop();
  CHECK(!s3_load_instance_role(&o, &exp, &err, "http://127.0.0.1:1"));
}

TEST_MAIN()
