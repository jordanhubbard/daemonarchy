// SPDX-License-Identifier: BSD-2-Clause
// Real farmd processes on loopback: back-pressure on one makes the requester fail over to the next; restart keeps the backlog.
#include <signal.h>
#include <sys/wait.h>

#include <netinet/in.h>
#include <sys/socket.h>

#include <fcntl.h>
#include <cstring>

#include "http.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
const char* kBin = "system/farmd-cpp/farmd";

int free_port() {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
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

struct Node {
  pid_t pid = 0;
  std::string url, cfgpath;
  int port = 0;
  ~Node() { stop(); }
  void start(const std::string& dir, const std::string& name, Json over = Json::object()) {
    if (!port) port = free_port();
    Json j = Json::object();
    j["node"] = name; j["listen"] = "127.0.0.1:" + std::to_string(port); j["state_dir"] = dir + "/" + name; j["kinds"] = kinds_json();
    j["start_settle"] = 0; j["tick"] = 0.1; j["kill_grace"] = 0.5; j["shutdown_tasks"] = "stop";
    for (const auto& kv : over.obj()) j[kv.first] = kv.second;
    cfgpath = dir + "/" + name + ".json";
    std::ofstream(cfgpath) << j.dump();
    url = "http://127.0.0.1:" + std::to_string(port);
    pid = fork();
    if (pid == 0) {
      int nul = open("/dev/null", O_WRONLY);
      dup2(nul, 1); dup2(nul, 2);
      execl(kBin, kBin, "serve", "--config", cfgpath.c_str(), nullptr);
      _exit(127);
    }
    wait_for([&] { Response r; std::string e; return http_request(url, "GET", "/v1/health", {}, "", &r, &e, 2) && r.status == 200; });
  }
  void stop(int sig = SIGTERM) {
    if (pid > 0) { kill(pid, sig); int st; waitpid(pid, &st, 0); pid = 0; }
  }
  bool alive() { int st; return pid > 0 && waitpid(pid, &st, WNOHANG) == 0; }
  Response call(const std::string& m, const std::string& p, const std::string& body = "") {
    Response r; std::string e;
    if (!http_request(url, m, p, {}, body, &r, &e, 5)) r.status = 0;
    return r;
  }
};

Json body_of(const Response& r) { return J(r.body); }

// The requester's side: walk a worker list and move on at 429/503 or an unreachable node.
struct Pick { int index = -1; Response resp; };
Pick submit_any(const std::vector<std::string>& urls, const std::string& body) {
  Pick last;
  for (size_t i = 0; i < urls.size(); ++i) {
    Response r; std::string e;
    if (!http_request(urls[i], "POST", "/v1/tasks", {}, body, &r, &e, 5)) continue;
    last.resp = r;
    if (r.status == 201) { last.index = static_cast<int>(i); return last; }
    if (r.status != 429 && r.status != 503) return last;
  }
  return last;
}
}  // namespace

TEST(overloaded_worker_503_fails_over_to_second) {
  TmpDir td;
  Node a, b;
  Json th = Json::object(); th["thresholds"] = J(R"({"run":0.0001,"reject":0.0001})");   // any real utilization is at or above reject
  Json calm = Json::object(); calm["thresholds"] = J(R"({"run":1.0,"reject":1.0})"); calm["metrics"] = J(R"(["disk"])");
  a.start(td.path, "a", th); b.start(td.path, "b", calm);
  Response r = a.call("POST", "/v1/tasks", R"({"kind":"echo","args":["x"]})");
  CHECK_EQ(r.status, 503); CHECK_EQ(r.headers["retry-after"], std::string("30"));
  CHECK_EQ(body_of(r).get("error").str(), std::string("overloaded")); CHECK(body_of(r).get("utilization").get("max").as_double() > 0);
  Pick p = submit_any({a.url, b.url}, R"({"kind":"sh","args":["echo from-b"]})");
  CHECK_EQ(p.index, 1);
  std::string id = body_of(p.resp).get("id").str();
  CHECK(wait_for([&] { return body_of(b.call("GET", "/v1/tasks/" + id)).get("state").str() == "succeeded"; }, 30));
  CHECK_EQ(b.call("GET", "/v1/tasks/" + id + "/logs").body, std::string("from-b\n"));
  CHECK_EQ(body_of(a.call("GET", "/v1/status")).get("counters").get("rejected").as_int(), 2LL);
}

TEST(full_backlog_429_fails_over_and_cancels) {
  TmpDir td;
  Node a, b;
  Json o = Json::object(); o["max_running"] = 1; o["max_backlog"] = 1; o["thresholds"] = J(R"({"run":1.0,"reject":1.0})"); o["metrics"] = J(R"(["disk"])");
  a.start(td.path, "a", o);
  Json o2 = Json::object(); o2["thresholds"] = J(R"({"run":1.0,"reject":1.0})"); o2["metrics"] = J(R"(["disk"])");
  b.start(td.path, "b", o2);
  std::string busy = body_of(a.call("POST", "/v1/tasks", R"({"kind":"sleep","args":["30"]})")).get("id").str();
  CHECK(wait_for([&] { return body_of(a.call("GET", "/v1/tasks/" + busy)).get("state").str() == "running"; }));
  std::string waiting = body_of(a.call("POST", "/v1/tasks", R"({"kind":"echo","args":["queued"]})")).get("id").str();
  CHECK_EQ(body_of(a.call("GET", "/v1/tasks/" + waiting)).get("state").str(), std::string("queued"));
  CHECK_EQ(body_of(a.call("GET", "/v1/status")).get("accepting").str(), std::string("reject"));
  Response r = a.call("POST", "/v1/tasks", R"({"kind":"echo"})");
  CHECK_EQ(r.status, 429); CHECK_EQ(body_of(r).get("error").str(), std::string("backlog_full"));
  Pick p = submit_any({a.url, b.url}, R"({"kind":"echo","args":["hi"]})");
  CHECK_EQ(p.index, 1);
  CHECK_EQ(body_of(a.call("POST", "/v1/tasks/" + waiting + "/cancel", "{}")).get("state").str(), std::string("cancelled"));
  CHECK_EQ(body_of(a.call("GET", "/v1/status")).get("backlog").get("length").as_int(), 0LL);
  a.call("POST", "/v1/tasks/" + busy + "/cancel", "{}");
  CHECK(wait_for([&] { return body_of(a.call("GET", "/v1/tasks/" + busy)).get("state").str() == "cancelled"; }));
}

TEST(all_workers_refusing_and_unreachable_worker_skipped) {
  TmpDir td;
  Node a, b;
  Json th = Json::object(); th["thresholds"] = J(R"({"run":0.0001,"reject":0.0001})");
  a.start(td.path, "a", th); b.start(td.path, "b", th);
  Pick p = submit_any({a.url, b.url}, R"({"kind":"echo"})");
  CHECK_EQ(p.index, -1); CHECK_EQ(p.resp.status, 503);                 // everyone refused: the caller sees the back-pressure
  Node c;
  Json calm = Json::object(); calm["thresholds"] = J(R"({"run":1.0,"reject":1.0})"); calm["metrics"] = J(R"(["disk"])");
  c.start(td.path, "c", calm);
  Pick q = submit_any({"http://127.0.0.1:" + std::to_string(free_port()), c.url}, R"({"kind":"echo"})");
  CHECK_EQ(q.index, 1);
}

TEST(sigterm_stops_tasks_and_restart_keeps_the_backlog) {
  TmpDir td;
  Node a;
  Json o = Json::object(); o["max_running"] = 1; o["max_backlog"] = 5; o["thresholds"] = J(R"({"run":1.0,"reject":1.0})"); o["metrics"] = J(R"(["disk"])");
  a.start(td.path, "a", o);
  std::string run = body_of(a.call("POST", "/v1/tasks", R"({"kind":"sleep","args":["30"]})")).get("id").str();
  std::string q = body_of(a.call("POST", "/v1/tasks", R"({"kind":"echo","args":["later"]})")).get("id").str();
  CHECK(wait_for([&] { return body_of(a.call("GET", "/v1/tasks/" + run)).get("state").str() == "running"; }));
  a.stop();
  Json st = J(slurp(td.path + "/a/tasks/" + run + "/task.json"));
  CHECK_EQ(st.get("state").str(), std::string("failed")); CHECK_EQ(st.get("error").str(), std::string("farmd stopping"));
  a.start(td.path, "a", o);
  CHECK(wait_for([&] { return body_of(a.call("GET", "/v1/tasks/" + q)).get("state").str() == "succeeded"; }, 30));
}

TEST(keep_mode_readopts_running_task_across_process_restart) {
  TmpDir td;
  Node a;
  Json o = Json::object(); o["shutdown_tasks"] = "keep"; o["thresholds"] = J(R"({"run":1.0,"reject":1.0})"); o["metrics"] = J(R"(["disk"])");
  a.start(td.path, "a", o);
  std::string id = body_of(a.call("POST", "/v1/tasks", R"({"kind":"sleep","args":["30"]})")).get("id").str();
  CHECK(wait_for([&] { return body_of(a.call("GET", "/v1/tasks/" + id)).get("state").str() == "running"; }));
  int pgid = static_cast<int>(J(slurp(td.path + "/a/tasks/" + id + "/task.json")).get("pid").as_int());
  a.stop();
  CHECK_EQ(kill(-pgid, 0), 0);                                          // the task outlived its farmd
  a.start(td.path, "a", o);
  CHECK_EQ(body_of(a.call("GET", "/v1/tasks/" + id)).get("state").str(), std::string("running"));
  a.call("POST", "/v1/tasks/" + id + "/cancel", "{}");
  CHECK(wait_for([&] { return body_of(a.call("GET", "/v1/tasks/" + id)).get("state").str() == "cancelled"; }));
}

TEST(enforce_auth_without_tokens_refuses_to_start_and_token_cli) {
  TmpDir td;
  std::string cfg = td.path + "/c.json";
  std::ofstream(cfg) << R"({"enforce_auth":true,"listen":"127.0.0.1:0"})";
  pid_t p = fork();
  if (p == 0) { int nul = open("/dev/null", O_WRONLY); dup2(nul, 2); execl(kBin, kBin, "serve", "--config", cfg.c_str(), nullptr); _exit(127); }
  int st; waitpid(p, &st, 0);
  CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 2);
  std::string tf = td.path + "/t.json";
  pid_t q = fork();
  if (q == 0) { int nul = open("/dev/null", O_WRONLY); dup2(nul, 1); execl(kBin, kBin, "token", "create", "a", "--tokens-file", tf.c_str(), nullptr); _exit(127); }
  waitpid(q, &st, 0);
  CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
  struct stat s;
  CHECK_EQ(stat(tf.c_str(), &s), 0); CHECK_EQ(s.st_mode & 0777, mode_t(0600));
}

TEST_MAIN()
