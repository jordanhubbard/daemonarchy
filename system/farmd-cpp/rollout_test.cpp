// SPDX-License-Identifier: BSD-2-Clause
// End to end: two real farmd processes under the launcher, a bundle made by `farmd bundle`, and `farmctl fleet update` pushing it
// to each in turn; each restarts into the new release (exit 75), reports the new version, and marks itself healthy.
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <cstring>

#include "http.hpp"
#include "testutil.hpp"
#include "update.hpp"
#include "version.hpp"

using namespace tu;
using namespace farmd;

namespace {
const char* kFarmd = "system/farmd-cpp/farmd";
const char* kCtl = "system/farmd-cpp/farmctl";
const char* kLauncher = "system/farmd-cpp/etc/farmd-run";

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

// A node supervised like rc.d/systemd do: the launcher is restarted when it exits 75.
struct Node {
  std::string root, url;
  int port = 0;
  pid_t sup = 0;
  void start(const std::string& dir, const std::string& name) {
    root = dir + "/" + name;
    mkdir(root.c_str(), 0755); mkdir((root + "/bin").c_str(), 0755);
    std::string bin = root + "/bin/farmd";
    CHECK_EQ(system(("cp " + std::string(kFarmd) + " " + bin).c_str()), 0);
    port = free_port();
    Json j = Json::object();
    j["node"] = name; j["listen"] = "127.0.0.1:" + std::to_string(port); j["state_dir"] = root + "/state"; j["start_settle"] = 0;
    j["metrics"] = J(R"(["disk"])"); j["thresholds"] = J(R"({"run":1.0,"reject":1.0})");
    j["update"] = Json(Json::Obj{{"install_root", Json(root)}});
    j["kinds"] = kinds_json();
    std::ofstream(root + "/farmd.json") << j.dump();
    url = "http://127.0.0.1:" + std::to_string(port);
    sup = fork();
    if (sup == 0) {
      setsid();
      int nul = open("/dev/null", O_RDWR);
      dup2(nul, 0); dup2(nul, 1); dup2(nul, 2);
      std::string cmd = "while :; do sh " + std::string(kLauncher) + " " + root + " " + root + "/farmd.json; rc=$?; [ $rc -eq 75 ] || exit $rc; done";
      execl("/bin/sh", "sh", "-c", cmd.c_str(), nullptr);
      _exit(127);
    }
    wait_for([&] { return version() != ""; }, 20);
  }
  std::string version() {
    Response r; std::string e;
    if (!http_request(url, "GET", "/v1/health", {}, "", &r, &e, 2) || r.status != 200) return "";
    return J(r.body).get("farmd_version").str();
  }
  ~Node() { if (sup > 0) { kill(-sup, SIGTERM); int st; waitpid(sup, &st, 0); } }
};
}  // namespace

TEST(fleet_update_rolls_a_bundle_through_two_nodes) {
  TmpDir td;
  Node a, b;
  a.start(td.path, "a"); b.start(td.path, "b");
  CHECK_EQ(a.version(), std::string(kVersion)); CHECK_EQ(b.version(), std::string(kVersion));
  std::string bundle = td.path + "/farmd-9.9.9.tar";
  CHECK_EQ(system((std::string(kFarmd) + " bundle " + bundle + " --version 9.9.9 --farmd " + kFarmd + " --farmctl " + kCtl).c_str()), 0);
  Json reg = Json::object();
  reg["workers"] = Json(Json::Arr{Json(Json::Obj{{"name", Json("a")}, {"endpoint", Json(a.url)}}), Json(Json::Obj{{"name", Json("b")}, {"endpoint", Json(b.url)}})});
  std::ofstream(td.path + "/reg.json") << reg.dump();
  std::string cmd = std::string(kCtl) + " fleet update --registry " + td.path + "/reg.json --bundle " + bundle + " --version 9.9.9 2>&1";
  FILE* p = popen(cmd.c_str(), "r");
  std::string out;
  char buf[1024];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.append(buf, n);
  int rc = pclose(p);
  CHECK(WIFEXITED(rc) && WEXITSTATUS(rc) == 0);
  CHECK(out.find((std::string("a                ") + kVersion + " -> 9.9.9")) != std::string::npos);
  CHECK(out.find((std::string("b                ") + kVersion + " -> 9.9.9")) != std::string::npos);
  CHECK_EQ(a.version(), std::string("9.9.9")); CHECK_EQ(b.version(), std::string("9.9.9"));
  // both run the installed release and report healthy after a few seconds, clearing the pending marker
  CHECK(wait_for([&] { return read_state(a.root).pending.empty() && read_state(b.root).pending.empty(); }, 20));
  char link[256];
  ssize_t k = readlink((a.root + "/current").c_str(), link, sizeof link - 1);
  CHECK(k > 0);
  // a second run has nothing to do
  p = popen(cmd.c_str(), "r");
  out.clear();
  while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.append(buf, n);
  pclose(p);
  CHECK(out.find("already 9.9.9") != std::string::npos);
}

TEST_MAIN()
