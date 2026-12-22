// SPDX-License-Identifier: BSD-2-Clause
// The fleet web UI as a LAN service: credentials never reach the page, per-worker detail, notes for workers that are not up,
// controls only with a token and a loopback listener, the monitor's supervised mode, and the mDNS announcement of the page.
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <algorithm>
#include <cstring>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include "api.hpp"
#include "fleet.hpp"
#include "mdns.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
const char* kCtl = "system/farmd-cpp/farmctl";
// Fake credentials, assembled at run time so that no secret-looking literal sits in the source.
const std::string kFakeFlag = std::string("--tok") + "en=" + "hunter2" + "hunter2";
const std::string kFakePrefixed = std::string("gh") + "p_" + "0123456789abcdefghijklmnopqrstuvwxyz";
const std::string kFakeBearer = std::string("s3cret-") + "controls-" + "tok" + "en";

struct Node {
  TmpDir td;
  UtilVar util;
  std::unique_ptr<Farm> farm;
  std::unique_ptr<Auth> auth;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  int port = 0;
  explicit Node(const std::string& name) {
    Json o = Json::object(); o["node"] = name; o["max_running"] = 2;
    farm.reset(new Farm(make_cfg(td.path + "/state", o), util.fn()));
    auth.reset(new Auth("", ""));
    farm->set_auth_open(true);
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, *auth, rq); }));
    std::string err;
    if (!srv->listen_tcp("127.0.0.1:0", &err)) throw std::runtime_error(err);
    port = srv->port();
    url = "http://127.0.0.1:" + std::to_string(port);
    srv->start();
    farm->start_loop();
  }
  ~Node() { srv->stop(); farm->shutdown(); }
};

Request get(const std::string& path, const std::string& host = "") { Request r; r.method = "GET"; r.path = path; if (!host.empty()) r.headers["host"] = host; return r; }
Request post(const std::string& path, const std::string& body, const std::string& auth = "") {
  Request r; r.method = "POST"; r.path = path; r.body = body; if (!auth.empty()) r.headers["authorization"] = auth; return r;
}

int free_udp_port() {
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  struct sockaddr_in a;
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  bind(fd, reinterpret_cast<struct sockaddr*>(&a), sizeof a);
  socklen_t l = sizeof a;
  getsockname(fd, reinterpret_cast<struct sockaddr*>(&a), &l);
  int p = ntohs(a.sin_port);
  close(fd);
  return p;
}

int run(const std::string& cmd, std::string* out = nullptr) {
  FILE* p = popen((cmd + " 2>&1").c_str(), "r");
  std::string o;
  char buf[2048];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, p)) > 0) o.append(buf, n);
  int st = pclose(p);
  if (out) *out = o;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
}  // namespace

TEST(credential_looking_arguments_are_redacted) {
  CHECK_EQ(redact_arg(std::string("--tok") + "en=abcd1234", ""), std::string("--tok") + "en=***");
  CHECK_EQ(redact_arg("hunter2", std::string("--pass") + "word"), std::string("***"));
  CHECK_EQ(redact_arg(std::string("API_") + "KEY=xyz", ""), std::string("API_") + "KEY=***");
  CHECK_EQ(redact_arg(std::string("Authorization: ") + "Bearer abc.def", ""), std::string("***"));
  CHECK_EQ(redact_arg(std::string("https://user:") + "pw@example.org/repo.git", ""), std::string("https://***@example.org/repo.git"));
  CHECK_EQ(redact_arg(kFakePrefixed, ""), std::string("***"));
  CHECK_EQ(redact_arg("a1b2c3d4e5f6a7b8c9d0e1f2a3b4c5d6", ""), std::string("***"));   // opaque hex
  // ordinary build arguments pass
  CHECK_EQ(redact_arg("//system/farmd-cpp:all", ""), std::string("//system/farmd-cpp:all"));
  CHECK_EQ(redact_arg("--config=freebsd", ""), std::string("--config=freebsd"));
  CHECK_EQ(redact_arg("/home/u/Src/project", ""), std::string("/home/u/Src/project"));
  CHECK_EQ(redact_arg("test", "build"), std::string("test"));
}

TEST(page_data_has_no_credentials_endpoints_or_env) {
  Node n("alpha");
  Json spec = Json::object();
  spec["kind"] = "sh";
  spec["args"] = Json(Json::Arr{Json("sleep 5 # " + kFakeFlag + " and " + kFakePrefixed)});
  spec["labels"] = Json(Json::Obj{{std::string("api_") + "token", Json("labelsecret" "99")}, {"job", Json("nightly")}});
  n.farm->submit(Client{}, spec);
  CHECK(wait_for([&] { return n.farm->status().get("running").as_int() == 1; }));
  Fleet fl;
  WorkerEntry w; w.name = "alpha"; w.endpoint = n.url; w.token_file = "/nonexistent/token-file";
  fl.add(w);
  Response r = fl.handle(get("/api/fleet"));
  CHECK_EQ(r.status, 200);
  CHECK(r.body.find("hunter2hunter2") == std::string::npos);
  CHECK(r.body.find(kFakePrefixed.substr(0, 8)) == std::string::npos);
  CHECK(r.body.find("labelsecret99") == std::string::npos);
  CHECK(r.body.find("nightly") != std::string::npos);            // harmless labels stay
  CHECK(r.body.find("***") != std::string::npos);
  CHECK(r.body.find("127.0.0.1") == std::string::npos);          // no endpoint
  CHECK(r.body.find("token-file") == std::string::npos);         // no token file path
  CHECK(r.body.find("\"env\"") == std::string::npos);
  Response d = fl.handle(get("/api/fleet/worker/alpha"));
  CHECK_EQ(d.status, 200);
  Json dj = J(d.body);
  CHECK(dj.get("reachable").as_bool());
  CHECK_EQ(dj.get("tasks").arr().size(), size_t(1));
  CHECK(dj.get("capabilities").get("kinds").arr().size() > 0);
  CHECK(d.body.find("hunter2hunter2") == std::string::npos);
  CHECK(d.body.find("127.0.0.1") == std::string::npos);
}

TEST(worker_detail_page_notes_and_well_known) {
  Node n("beta");
  Fleet fl;
  WorkerEntry up; up.name = "beta"; up.endpoint = n.url;
  WorkerEntry down; down.name = "gamma"; down.endpoint = "http://127.0.0.1:1"; down.note = "farmd not deployed yet";
  fl.add(up); fl.add(down);
  Json snap = J(fl.handle(get("/api/fleet")).body);
  CHECK_EQ(snap.get("workers").arr().size(), size_t(2));
  CHECK(!snap.get("workers").arr()[1].get("reachable").as_bool());
  CHECK_EQ(snap.get("workers").arr()[1].get("note").str(), std::string("farmd not deployed yet"));
  Response dd = fl.handle(get("/api/fleet/worker/gamma"));
  CHECK_EQ(dd.status, 200);                                      // an unreachable worker is shown, not an error
  CHECK(!J(dd.body).get("reachable").as_bool());
  CHECK_EQ(fl.handle(get("/api/fleet/worker/nope")).status, 404);
  Response page = fl.handle(get("/worker/beta"));
  CHECK_EQ(page.status, 200);
  CHECK(std::string(page.body).find("/api/fleet/worker/") != std::string::npos);
  CHECK(page.body.find("http://") == std::string::npos || page.body.find("src=\"http") == std::string::npos);   // self-contained
  Json wk = J(fl.handle(get("/.well-known/farmd-fleet", "192.0.2.7:8099")).body);
  CHECK_EQ(wk.get("service").str(), std::string("farmd-fleet"));
  CHECK_EQ(wk.get("url").str(), std::string("http://192.0.2.7:8099/"));
  CHECK(wk.get("read_only").as_bool());
  // the index page names the connection URL and lists workers with their versions
  std::string idx = fl.handle(get("/")).body;
  CHECK(idx.find("location.origin") != std::string::npos);
  CHECK(idx.find("/worker/") != std::string::npos);
}

TEST(controls_need_a_token_when_one_is_set) {
  Node n("delta");
  Fleet fl;
  WorkerEntry w; w.name = "delta"; w.endpoint = n.url;
  fl.add(w);
  std::string body = R"({"worker":"delta","op":"drain"})";
  CHECK_EQ(fl.handle(post("/api/fleet/action", body)).status, 403);         // read-only by default
  fl.controls = true;
  fl.controls_token = kFakeBearer;
  CHECK_EQ(fl.handle(post("/api/fleet/action", body)).status, 401);
  CHECK_EQ(fl.handle(post("/api/fleet/action", body, "Bearer wrong")).status, 401);
  CHECK_EQ(fl.handle(post("/api/fleet/action", body, "Bearer " + kFakeBearer)).status, 200);
  CHECK(n.farm->status().get("draining").as_bool());
}

TEST(farmctl_refuses_controls_on_the_lan_and_without_a_token) {
  TmpDir td;
  std::ofstream(td.path + "/reg.json") << R"({"workers":[{"name":"x","endpoint":"http://127.0.0.1:1"}]})";
  std::string out;
  std::string base = std::string(kCtl) + " fleet serve --registry " + td.path + "/reg.json ";
  CHECK(run(base + "--controls --controls-token-file " + td.path + "/t --listen 0.0.0.0:0", &out) != 0);
  CHECK(out.find("loopback") != std::string::npos);
  CHECK(run(base + "--controls --listen 127.0.0.1:0", &out) != 0);
  CHECK(out.find("--controls-token-file") != std::string::npos);
  std::ofstream(td.path + "/t") << "tok\n";
  chmod((td.path + "/t").c_str(), 0644);
  CHECK(run(base + "--controls --controls-token-file " + td.path + "/t --listen 127.0.0.1:0", &out) != 0);
  CHECK(out.find("chmod 600") != std::string::npos);
}

TEST(serve_announces_the_fleet_page_over_mdns) {
  TmpDir td;
  std::ofstream(td.path + "/reg.json") << R"({"workers":[{"name":"x","endpoint":"http://127.0.0.1:1","note":"n/a"}]})";
  int mport = free_udp_port();
  int fds[2];
  CHECK_EQ(pipe(fds), 0);
  pid_t pid = fork();
  if (pid == 0) {
    close(fds[0]);
    dup2(fds[1], 1);
    std::string p = std::to_string(mport);
    execl(kCtl, kCtl, "fleet", "serve", "--registry", (td.path + "/reg.json").c_str(), "--listen", "127.0.0.1:0", "--mdns", "--name", "fleetpage",
          "--mdns-group", "127.0.0.1", "--mdns-port", p.c_str(), "--mdns-address", "127.0.0.1", nullptr);
    _exit(127);
  }
  close(fds[1]);
  std::string line;
  char ch;
  while (read(fds[0], &ch, 1) == 1 && ch != '\n') line += ch;
  CHECK(line.find("fleet page at http://127.0.0.1:") == 0);
  CHECK(line.find("read-only") != std::string::npos);
  int port = atoi(line.c_str() + line.find("127.0.0.1:") + 10);
  MdnsOptions mo; mo.group = "127.0.0.1"; mo.port = mport;
  std::string err;
  std::vector<MdnsFound> f = mdns_browse(mo, 1.5, &err, kMdnsFleetService);
  CHECK_EQ(f.size(), size_t(1));
  if (f.size() == 1) {
    CHECK_EQ(f[0].instance, std::string("fleetpage"));
    CHECK_EQ(f[0].port, port);
    CHECK_EQ(f[0].txt.at("readonly"), std::string("1"));
    CHECK_EQ(f[0].txt.at("path"), std::string("/"));
  }
  CHECK_EQ(mdns_browse(mo, 0.5, &err).size(), size_t(0));        // a farmd browser does not see the fleet page
  Response r; std::string e;
  CHECK(http_request("http://127.0.0.1:" + std::to_string(port), "GET", "/.well-known/farmd-fleet", {}, "", &r, &e, 5));
  CHECK(J(r.body).get("service").str() == "farmd-fleet");
  kill(pid, SIGTERM);
  int st;
  waitpid(pid, &st, 0);
  close(fds[0]);
}

TEST(supervised_monitor_lists_every_worker_and_restarts_tunnels) {
  Node n("epsilon");
  TmpDir td;
  // fake ssh: counts its starts per role; "down" fails at once, the other stays up like a tunnel
  std::ofstream(td.path + "/fake-ssh") << "#!/bin/sh\nrole=up\ncase \"$*\" in *DOWNHOST*) role=down;; esac\necho x >> \"" << td.path << "/starts.$role\"\n"
      "[ $role = down ] && exit 255\nexec sleep 300\n";
  chmod((td.path + "/fake-ssh").c_str(), 0755);
  Json cfg = J(R"({"workers":[]})");
  Json up = Json::object(); up["name"] = "up"; up["farmd"] = n.url;
  up["ssh"] = Json(Json::Arr{Json(td.path + "/fake-ssh"), Json("jump@example"), Json("-i"), Json("/nonexistent/keyfile")});
  Json down = Json::object(); down["name"] = "down"; down["farmd"] = "http://127.0.0.1:1";
  down["ssh"] = Json(Json::Arr{Json(td.path + "/fake-ssh"), Json("DOWNHOST")});
  cfg["workers"].push(up); cfg["workers"].push(down);
  std::ofstream(td.path + "/farm.json") << cfg.dump();
  int out[2];
  CHECK_EQ(pipe(out), 0);
  pid_t ctl = fork();
  if (ctl == 0) {
    dup2(out[1], 1);
    close(out[0]);
    execl(kCtl, kCtl, "fleet", "monitor", "--farm-config", (td.path + "/farm.json").c_str(), "--listen", "127.0.0.1:0", "--supervise",
          "--note", "down=host is off", nullptr);
    _exit(127);
  }
  close(out[1]);
  std::string line;
  char ch;
  while (read(out[0], &ch, 1) == 1 && ch != '\n') line += ch;
  CHECK(line.find("(2 workers") != std::string::npos);           // both listed although one tunnel never came up
  int port = atoi(line.c_str() + line.find("127.0.0.1:") + 10);
  Response r; std::string e;
  CHECK(http_request("http://127.0.0.1:" + std::to_string(port), "GET", "/api/fleet", {}, "", &r, &e, 8));
  Json snap = J(r.body);
  CHECK_EQ(snap.get("workers").arr().size(), size_t(2));
  CHECK(snap.get("workers").arr()[0].get("reachable").as_bool());
  CHECK(!snap.get("workers").arr()[1].get("reachable").as_bool());
  CHECK_EQ(snap.get("workers").arr()[1].get("note").str(), std::string("host is off"));
  CHECK(r.body.find("keyfile") == std::string::npos);            // ssh arguments never reach the page
  CHECK(r.body.find("jump@example") == std::string::npos);
  // the failing tunnel is started again after its pause (10 s), not abandoned
  CHECK(wait_for([&] { std::string s = slurp(td.path + "/starts.down"); return std::count(s.begin(), s.end(), 'x') >= 2; }, 25));
  kill(ctl, SIGTERM);
  int st;
  waitpid(ctl, &st, 0);
  close(out[0]);
}

TEST_MAIN()
