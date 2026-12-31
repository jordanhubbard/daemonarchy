// SPDX-License-Identifier: BSD-2-Clause
// The supervisor around a real farmd process: a killed farmd comes back, a farmd that stops answering (SIGSTOP: its port still accepts) is
// terminated, killed and replaced, and a replaced config file restarts it. Tasks survive that (shutdown_tasks keep) is covered in update_test/farm_test.
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <cstring>

#include "config_file.hpp"
#include "http.hpp"
#include "supervisor.hpp"
#include "testutil.hpp"

using namespace farmd;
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
bool healthy(const std::string& url) { Response r; std::string e; return http_request(url, "GET", "/v1/health", {}, "", &r, &e, 1) && r.status == 200; }
}  // namespace

TEST(the_supervisor_keeps_a_real_farmd_up_through_a_kill_a_hang_and_a_config_change) {
  TmpDir td;
  int port = free_port();
  std::string url = "http://127.0.0.1:" + std::to_string(port), cfg = td.path + "/farmd.json";
  auto write = [&](const std::string& node) {
    Json j = Json::object();
    j["node"] = node; j["listen"] = "127.0.0.1:" + std::to_string(port); j["state_dir"] = td.path + "/state"; j["kinds"] = kinds_json();
    j["start_settle"] = 0; j["tick"] = 0.1; j["shutdown_tasks"] = "keep";
    j["supervisor"] = Json(Json::Obj{{"probe_timeout", Json(1)}});
    std::ofstream(cfg, std::ios::trunc) << j.dump();
  };
  write("one");
  Json j;
  std::string err;
  CHECK(load_config_file(cfg, &j, &err));
  auto env = make_system_env(cfg, j, {kBin, "serve", "--config", cfg});
  SupervisorOptions o;
  o.probe_interval = 0.3; o.start_grace = 1; o.hang_after = 2; o.term_grace = 1; o.min_up = 0.1; o.backoff_initial = 0.1; o.debounce = 0.5;
  o.watch_network = false; o.watch_disk = false;
  std::vector<std::string> log;
  Supervisor sup(o, env.get(), [&](const std::string& m) { log.push_back(m); });
  auto drive = [&](double secs, const std::function<bool()>& until) { double end = env->now() + secs; while (env->now() < end && !until()) { sup.step(); env->sleep(0.05); } };

  drive(20, [&] { return healthy(url); });
  CHECK(healthy(url));
  pid_t first = sup.child();

  kill(first, SIGKILL);                                         // a crash
  drive(20, [&] { return sup.child() != first && sup.child() > 0 && healthy(url); });
  pid_t second = sup.child();
  CHECK(second != first && healthy(url));
  CHECK(sup.stats().crashes >= 1);

  kill(second, SIGSTOP);                                        // a hang: the port still accepts, nothing answers
  drive(30, [&] { return sup.child() != second && sup.child() > 0 && healthy(url); });
  pid_t third = sup.child();
  CHECK(third != second);
  CHECK(healthy(url));
  CHECK_EQ(sup.stats().hangs, 1);

  write("two");                                                 // the config changed
  drive(20, [&] { return sup.child() != third && sup.child() > 0 && healthy(url); });
  CHECK(sup.child() != third);
  CHECK(healthy(url));
  CHECK_EQ(sup.stats().triggered, 1);

  pid_t last = sup.child();                                     // stop supervising: the child goes with SIGTERM
  kill(getpid(), 0);
  kill(last, SIGTERM);
  int st;
  waitpid(last, &st, 0);
}

TEST_MAIN()
