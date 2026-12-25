// SPDX-License-Identifier: BSD-2-Clause
// farmctl scrape against local stand-in servers: a farmd, a cache with Prometheus metrics, a cache with only /status, and a dead endpoint
// (port of scripts/fleet/o13y_scrape_test.py).
#include <memory>

#include "http.hpp"
#include "scrape.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
struct Stand {
  std::map<std::string, std::string> routes;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  explicit Stand(std::map<std::string, std::string> r) : routes(std::move(r)) {
    srv.reset(new HttpServer([this](const Request& rq) {
      Response out;
      auto it = routes.find(rq.path);
      if (it == routes.end()) { out.status = 404; out.ctype = "text/plain"; out.body = "Endpoint metrics are not enabled on this server."; }
      else { out.ctype = "text/plain"; out.body = it->second; }
      return out;
    }));
    std::string err;
    srv->listen_tcp("127.0.0.1:0", &err);
    srv->start();
    url = "http://127.0.0.1:" + std::to_string(srv->port());
  }
};
int count_of(const std::string& hay, const std::string& needle) { int n = 0; for (size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + 1)) n++; return n; }
}  // namespace

TEST(farmd_cache_with_metrics_cache_with_status_and_a_dead_endpoint) {
  Stand farmd({{"/v1/capabilities", "{\"node\":\"w1\"}"}, {"/v1/metrics", "# TYPE farmd_x gauge\nfarmd_x 1\n"}});
  Stand mcache({{"/metrics", "# TYPE bazel_remote_x counter\nbazel_remote_x 7\n"}});
  Stand scache({{"/status", "{\"NumFiles\": 12, \"MaxSize\": 99, \"GitTags\": null, \"Name\": \"x\", \"Up\": true, \"Ratio\": 0.5}"}});
  TmpDir d;
  CHECK_EQ(scrape_main({"--count", "2", "--interval", "0", d.path + "/a", farmd.url, "http://127.0.0.1:1", "--", mcache.url}), 0);
  CHECK_EQ(scrape_main({"--count", "1", "--interval", "0", d.path + "/b", farmd.url, "--", scache.url}), 0);
  std::string w1 = slurp(d.path + "/a/w1.prom");
  CHECK_EQ(count_of(w1, "# scrape"), 2);
  CHECK(w1.find("farmd_x 1") != std::string::npos);
  CHECK_EQ(count_of(slurp(d.path + "/a/unknown.prom"), "unreachable"), 2);   // an unreachable source is data too
  CHECK(slurp(d.path + "/a/cache.prom").find("bazel_remote_x 7") != std::string::npos);
  std::string st = slurp(d.path + "/b/cache.prom");
  CHECK(st.find("bazel_remote_status_NumFiles 12") != std::string::npos);
  CHECK(st.find("bazel_remote_status_MaxSize 99") != std::string::npos);
  CHECK(st.find("bazel_remote_status_Ratio 0.5") != std::string::npos);
  CHECK(st.find("GitTags") == std::string::npos);   // only numbers become gauges
  CHECK(st.find("Up") == std::string::npos);
  CHECK(st.rfind("# scrape ", 0) == 0);             // every scrape starts with its epoch line
}

TEST(a_cache_that_answers_nothing_is_recorded_as_unreachable_and_a_second_run_appends) {
  Stand none({});
  Stand farmd({{"/v1/capabilities", "{\"node\":\"w2\"}"}, {"/v1/metrics", "# TYPE m gauge\nm 1\n"}});
  TmpDir d;
  CHECK_EQ(scrape_main({"--count", "1", "--interval", "0", d.path + "/o", farmd.url, "--", none.url}), 0);
  CHECK_EQ(scrape_main({"--count", "1", "--interval", "0", d.path + "/o", farmd.url, "--", none.url}), 0);
  CHECK_EQ(count_of(slurp(d.path + "/o/cache.prom"), "unreachable"), 2);
  CHECK_EQ(count_of(slurp(d.path + "/o/w2.prom"), "# scrape"), 2);
  CHECK_EQ(scrape_main({}), 2);
  std::string g;
  CHECK(!scrape_status_gauges("not json", &g));
  CHECK_EQ(scrape_node_name("http://127.0.0.1:1"), std::string("unknown"));
}

TEST_MAIN()
