// SPDX-License-Identifier: BSD-2-Clause
// A farm of one joins other farms: `farmctl fleet join/leave` over two real nodes (a test pair on loopback).
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fstream>

#include "api.hpp"
#include "auth.hpp"
#include "http.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
int run(const std::string& cmd, std::string* out) {
  FILE* p = popen((cmd + " 2>&1").c_str(), "r");
  std::string o;
  char buf[2048];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, p)) > 0) o.append(buf, n);
  int st = pclose(p);
  *out = o;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
int mode(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 ? static_cast<int>(st.st_mode & 07777) : -1; }
bool has(const std::string& s, const std::string& x) { return s.find(x) != std::string::npos; }
struct Node {
  TmpDir td;
  Auth auth{"", ""};
  std::unique_ptr<Farm> farm;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  Node() {
    farm.reset(new Farm(make_cfg(td.path + "/s")));
    farm->set_auth_open(true);
    farm->start_loop();
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, auth, rq); }));
    std::string err;
    srv->listen_tcp("127.0.0.1:0", &err);
    srv->start();
    url = "http://127.0.0.1:" + std::to_string(srv->port());
  }
  ~Node() { srv->stop(); farm->shutdown(); }
};
}  // namespace

TEST(two_single_node_farms_join_and_leave_a_registry) {
  Node a, b;
  TmpDir t;
  std::string reg = t.path + "/cfg/fleet.json", ctl = "system/farmd-cpp/farmctl --registry " + reg, out;
  CHECK_EQ(run(ctl + " fleet join alpha " + a.url, &out), 0);
  CHECK(has(out, "joined alpha") && has(out, "1 worker"));
  CHECK_EQ(mode(reg), 0600);
  CHECK_EQ(run(ctl + " fleet join beta " + b.url, &out), 0);
  CHECK(has(out, "2 workers"));
  CHECK_EQ(run(ctl + " fleet join alpha " + a.url, &out), 0);                       // again: nothing changes
  CHECK(has(out, "already in"));
  CHECK_EQ(run(ctl + " fleet join alpha " + b.url, &out), 2);                       // same name, another node: refused
  CHECK_EQ(run(ctl + " fleet status", &out), 0);
  CHECK(has(out, "alpha") && has(out, "beta"));
  // the pair works as a farm: a job placed on one of them runs there
  CHECK_EQ(run(ctl + " fleet submit --worker beta --wait echo joined", &out), 0);
  CHECK(has(out, "beta"));
  // a node that does not answer is not joined and the registry is untouched
  std::string before = slurp(reg);
  CHECK_EQ(run(ctl + " --timeout 2 fleet join gamma http://127.0.0.1:1", &out), 4);
  CHECK_EQ(slurp(reg), before);
  CHECK_EQ(run(ctl + " fleet leave alpha", &out), 0);
  CHECK(has(out, "left alpha") && has(out, "1 worker"));
  CHECK_EQ(run(ctl + " fleet status", &out), 0);
  CHECK(has(out, "beta") && !has(out, "alpha"));
  CHECK_EQ(run(ctl + " fleet leave alpha", &out), 5);                               // not in it
  CHECK_EQ(run(ctl + " fleet leave beta", &out), 0);
  CHECK(has(slurp(reg), "\"workers\":[]"));
}

TEST(join_keeps_tokens_out_of_the_registry_and_refuses_a_lua_registry) {
  Node a;
  TmpDir t;
  std::string tok = t.path + "/token";
  std::string secret = std::string("throw") + "away-" + std::to_string(getpid()) + "-secret";
  { std::ofstream(tok) << secret << "\n"; }
  chmod(tok.c_str(), 0600);
  std::string reg = t.path + "/fleet.json", out;
  std::string ctl = "system/farmd-cpp/farmctl --registry " + reg;
  CHECK_EQ(run(ctl + " --token-file " + tok + " fleet join alpha " + a.url, &out), 0);   // an open node accepts any token
  CHECK(!has(out, secret));
  std::string body = slurp(reg);
  CHECK(!has(body, secret) && has(body, tok));                                          // only the path of the token file is recorded
  CHECK_EQ(mode(reg), 0600);
  std::string lua = t.path + "/fleet.lua";
  { std::ofstream(lua) << "return {workers = {}}\n"; }
  CHECK_EQ(run("system/farmd-cpp/farmctl --registry " + lua + " fleet join x " + a.url, &out), 2);
  CHECK(has(out, "Lua registry"));
  CHECK_EQ(run(ctl + " fleet join 'bad name' " + a.url, &out), 2);
}

TEST_MAIN()
