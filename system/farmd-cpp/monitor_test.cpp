// SPDX-License-Identifier: BSD-2-Clause
// farmctl fleet monitor with a fake ssh: tunnels are started, an unreachable worker is skipped with a warning, the page
// aggregates the rest, and on SIGTERM only the tunnels it started are stopped.
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>

#include "api.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
const char* kCtl = "system/farmd-cpp/farmctl";

struct Node {
  TmpDir td;
  UtilVar util;
  std::unique_ptr<Farm> farm;
  std::unique_ptr<Auth> auth;
  std::unique_ptr<HttpServer> srv;
  int port = 0;
  Node() {
    Json o = Json::object(); o["node"] = "alpha";
    farm.reset(new Farm(make_cfg(td.path + "/state", o), util.fn()));
    auth.reset(new Auth("", ""));
    farm->set_auth_open(true);
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, *auth, rq); }));
    std::string err;
    if (!srv->listen_tcp("127.0.0.1:0", &err)) throw std::runtime_error(err);
    port = srv->port();
    srv->start();
  }
  ~Node() { srv->stop(); farm->shutdown(); }
};

bool alive(pid_t p) { return p > 0 && kill(p, 0) == 0; }
}  // namespace

TEST(monitor_skips_unreachable_serves_the_rest_and_stops_its_tunnels) {
  Node n;
  TmpDir td;
  // fake ssh: records its pid and arguments, then just stays up like a tunnel would; "bad" exits at once like a failed login
  std::ofstream(td.path + "/fake-ssh") << "#!/bin/sh\nrole=good\ncase \"$*\" in *BADHOST*) role=bad;; esac\necho $$ > \"" << td.path << "/pid.$role\"\necho \"$@\" > \"" << td.path << "/args.$role\"\n"
      "[ $role = bad ] && exit 255\nexec sleep 300\n";
  chmod((td.path + "/fake-ssh").c_str(), 0755);
  Json cfg = J(R"({"workers":[]})");
  Json good = Json::object(); good["name"] = "good"; good["farmd"] = "http://127.0.0.1:" + std::to_string(n.port);
  good["ssh"] = Json(Json::Arr{Json(td.path + "/fake-ssh"), Json("-J"), Json("jump@example"), Json("-i"), Json("/nonexistent/keyfile"), Json("tester@127.0.0.1")});
  Json bad = Json::object(); bad["name"] = "bad"; bad["farmd"] = "http://127.0.0.1:1";
  bad["ssh"] = Json(Json::Arr{Json(td.path + "/fake-ssh"), Json("BADHOST")});
  cfg["workers"].push(good); cfg["workers"].push(bad);
  std::ofstream(td.path + "/farm.json") << cfg.dump();

  int out[2], errp[2];
  CHECK_EQ(pipe(out), 0); CHECK_EQ(pipe(errp), 0);
  pid_t ctl = fork();
  if (ctl == 0) {
    dup2(out[1], 1); dup2(errp[1], 2);
    close(out[0]); close(errp[0]);
    execl(kCtl, kCtl, "fleet", "monitor", "--farm-config", (td.path + "/farm.json").c_str(), "--listen", "127.0.0.1:0", nullptr);
    _exit(127);
  }
  close(out[1]); close(errp[1]);
  // the first stdout line names the page
  std::string line;
  char ch;
  while (read(out[0], &ch, 1) == 1 && ch != '\n') line += ch;
  CHECK(line.find("fleet page at http://127.0.0.1:") == 0);
  CHECK(line.find("(1 workers") != std::string::npos);
  int port = atoi(line.c_str() + line.find("127.0.0.1:") + 10);
  Response r; std::string e;
  CHECK(http_request("http://127.0.0.1:" + std::to_string(port), "GET", "/api/fleet", {}, "", &r, &e, 5));
  Json snap = J(r.body);
  CHECK_EQ(snap.get("workers").arr().size(), size_t(1));
  CHECK_EQ(snap.get("workers").arr()[0].get("name").str(), std::string("good"));
  CHECK(snap.get("workers").arr()[0].get("reachable").as_bool());
  CHECK(!snap.get("controls").as_bool());
  // the tunnel was started with the forward and the worker's own arguments, in order
  std::string args = slurp(td.path + "/args.good");
  CHECK(args.find("-N") != std::string::npos);
  CHECK(args.find("-L " + std::to_string(n.port) + ":127.0.0.1:7391") != std::string::npos);
  CHECK(args.find("-J jump@example -i /nonexistent/keyfile tester@127.0.0.1") != std::string::npos);
  pid_t tunnel = atoi(slurp(td.path + "/pid.good").c_str());
  // the bad worker's ssh exited on its own; nothing of it is left to stop
  CHECK(alive(tunnel));
  kill(ctl, SIGTERM);
  int st;
  waitpid(ctl, &st, 0);
  CHECK(wait_for([&] { return !alive(tunnel); }, 10));
  char buf[2048];
  ssize_t k = read(errp[0], buf, sizeof buf - 1);
  std::string errtext = k > 0 ? std::string(buf, static_cast<size_t>(k)) : "";
  CHECK(errtext.find("skipping bad") != std::string::npos);
  CHECK(errtext.find("keyfile") == std::string::npos);   // arguments are not echoed
  close(out[0]); close(errp[0]);
}

TEST_MAIN()
