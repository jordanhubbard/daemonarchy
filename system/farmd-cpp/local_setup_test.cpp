// SPDX-License-Identifier: BSD-2-Clause
// The farm of one: etc/farmd-local-setup.sh into an alternate root, the generated config, and farmctl's default local socket.
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fstream>
#include <sstream>

#include "api.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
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
bool exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
int mode(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 ? static_cast<int>(st.st_mode & 07777) : -1; }
const char* kSetup = "system/farmd-cpp/etc/farmd-local-setup.sh";
}  // namespace

TEST(setup_makes_a_farm_of_one_in_an_alternate_root_and_keeps_local_edits) {
  TmpDir td;
  std::string bin = td.path + "/bin", root = td.path + "/root", out;
  mkdir(bin.c_str(), 0755); mkdir(root.c_str(), 0755);
  CHECK_EQ(run(std::string("cp system/farmd-cpp/farmd system/farmd-cpp/farmctl system/farmd-cpp/etc/farmd-run ") + bin, &out), 0);
  std::string base = std::string("sh ") + kSetup + " --bindir " + bin + " --root " + root + " --node unit1 --max-running 3 --init rc --no-start";
  CHECK_EQ(run(base, &out), 0);
  CHECK(out.find("farm of one ready") != std::string::npos);
  CHECK(exists(root + "/usr/lib/farmd/bin/farmd") && exists(root + "/usr/lib/farmd/bin/farmd-run") && exists(root + "/usr/bin/farmctl") && exists(root + "/usr/bin/farmc"));
  for (const char* k : {"bazel", "dinst-install", "dinst-pkg"}) CHECK(exists(root + "/usr/share/farmd/kinds.d/" + k + ".json"));
  CHECK_EQ(mode(root + "/etc/rc.d/farmd"), 0555);
  // the service is the supervisor (restart on crash, hang and host changes), not a bare daemon(8) -r around farmd
  CHECK(slurp(root + "/etc/rc.d/farmd").find("farmd supervise --config ${farmd_config} -- ${farmd_dir}/bin/farmd-run") != std::string::npos);
  std::string rc = slurp(root + "/etc/rc.conf.d/farmd");
  CHECK(rc.find("farmd_enable=\"YES\"") != std::string::npos && rc.find("farmd_user=\"root\"") != std::string::npos && rc.find("farmd_rundir=\"/var/run/farmd\"") != std::string::npos);
  std::string cfg = slurp(root + "/etc/farmd/farmd.json");
  CHECK(cfg.find("\"node\": \"unit1\"") != std::string::npos);
  CHECK(cfg.find("\"max_running\": 3") != std::string::npos);
  CHECK(cfg.find("\"unix_socket\": \"/var/run/farmd/farmd.sock\"") != std::string::npos);
  CHECK(cfg.find("\"listen\"") == std::string::npos);                       // joining a farm is opt-in: nothing listens on the network
  CHECK(cfg.find("@") == std::string::npos);                                // every placeholder replaced
  // the generated config is valid for farmd (kinds_dir pointed into the alternate root for the check)
  std::string cfg2 = td.path + "/check.json";
  { std::ofstream(cfg2) << cfg.substr(0, cfg.find("\"kinds_dir\": \"")) << "\"kinds_dir\": \"" << root << "/usr/share/farmd/kinds.d\"" << cfg.substr(cfg.find(",", cfg.find("\"kinds_dir\": \""))); }
  CHECK_EQ(run("system/farmd-cpp/farmd config check " + cfg2, &out), 0);
  // a local edit survives a second run; --force replaces it; --listen opens the opt-in TCP address
  { std::ofstream(root + "/etc/farmd/farmd.json", std::ios::app) << "\n"; }
  std::string before = slurp(root + "/etc/farmd/farmd.json");
  CHECK_EQ(run(base + " --node other", &out), 0);
  CHECK_EQ(slurp(root + "/etc/farmd/farmd.json"), before);
  CHECK_EQ(run(base + " --node other --force --listen 0.0.0.0:7391", &out), 0);
  std::string after = slurp(root + "/etc/farmd/farmd.json");
  CHECK(after.find("\"node\": \"other\"") != std::string::npos && after.find("\"listen\": \"0.0.0.0:7391\",") != std::string::npos);
  // bad arguments
  CHECK_EQ(run(std::string("sh ") + kSetup + " --root " + root, &out), 2);
}

TEST(setup_for_systemd_writes_the_unit_enables_it_and_uses_the_linux_state_directory) {
  TmpDir td;
  std::string bin = td.path + "/bin", root = td.path + "/root", out;
  mkdir(bin.c_str(), 0755); mkdir(root.c_str(), 0755);
  CHECK_EQ(run(std::string("cp system/farmd-cpp/farmd system/farmd-cpp/farmctl system/farmd-cpp/etc/farmd-run ") + bin, &out), 0);
  std::string base = std::string("sh ") + kSetup + " --bindir " + bin + " --root " + root + " --node sd1 --init systemd --no-start";
  CHECK_EQ(run(base + " --group wheel", &out), 0);
  std::string unit = slurp(root + "/etc/systemd/system/farmd.service");
  CHECK(unit.find("ExecStart=/usr/lib/farmd/bin/farmd supervise --config /etc/farmd/farmd.json -- /usr/lib/farmd/bin/farmd-run /usr/lib/farmd /etc/farmd/farmd.json") != std::string::npos);
  CHECK(unit.find("KillMode=process") != std::string::npos && unit.find("RuntimeDirectory=farmd") != std::string::npos && unit.find("WantedBy=multi-user.target") != std::string::npos);
  CHECK(unit.find("@") == std::string::npos);
  char link[256];
  ssize_t n = readlink((root + "/etc/systemd/system/multi-user.target.wants/farmd.service").c_str(), link, sizeof link - 1);   // enabled at boot
  CHECK(n > 0);
  CHECK(!exists(root + "/etc/rc.conf.d/farmd"));                            // no rc files for a systemd host
  std::string cfg = slurp(root + "/etc/farmd/farmd.json");
  CHECK(cfg.find("\"state_dir\": \"/var/lib/farmd\"") != std::string::npos);
  CHECK(cfg.find("\"unix_socket_mode\": \"0660\"") != std::string::npos && cfg.find("\"unix_socket_group\": \"wheel\"") != std::string::npos);
  CHECK(cfg.find("\"listen\"") == std::string::npos && cfg.find("@") == std::string::npos);
  // no group at all: the socket is root only
  TmpDir td2;
  CHECK_EQ(run(base + " --force --root " + td2.path + " --group ''", &out), 0);   // the group is detected (wheel or sudo), else 0600
  CHECK(slurp(td2.path + "/etc/farmd/farmd.json").find("\"unix_socket_mode\"") != std::string::npos);
  CHECK_EQ(run("sh " + std::string(kSetup) + " --bindir " + bin + " --root " + td.path + " --init bogus", &out), 2);
  // the unit passes systemd's own syntax check when systemd-analyze is here (its ExecStart path is made real first)
  if (run("command -v systemd-analyze >/dev/null", &out) == 0) {
    std::string u = td.path + "/farmd.service";
    std::string text = slurp(root + "/etc/systemd/system/farmd.service");
    for (size_t at; (at = text.find("/usr/lib/farmd")) != std::string::npos;) text.replace(at, 14, bin);
    { std::ofstream(u) << text; }
    run("systemd-analyze verify " + u, &out);
    CHECK(out.find("Unknown key") == std::string::npos && out.find("Unknown section") == std::string::npos && out.find("Failed to parse") == std::string::npos);
  }
}

TEST(the_package_config_is_valid_and_names_the_node_after_the_host) {
  TmpDir td;
  std::string raw = slurp("system/farmd-cpp/etc/farmd.base.json");
  CHECK(!raw.empty());
  Json j = J(raw);
  CHECK_EQ(j.get("node").str(), std::string("@hostname"));
  CHECK_EQ(j.get("unix_socket").str(), std::string("/var/run/farmd/farmd.sock"));
  CHECK(!j.has("listen"));                                                  // nothing listens on the network
  j["state_dir"] = td.path + "/s";
  j["kinds_dir"] = "system/farmd-cpp/etc/kinds.d";                           // the shipped kinds, where the test can see them
  Config c;
  std::string err;
  CHECK(Config::from_json(j, {}, &c, &err));
  if (!err.empty()) fprintf(stderr, "base config: %s\n", err.c_str());
  char h[256] = "";
  gethostname(h, sizeof h - 1);
  std::string host = h;
  CHECK_EQ(c.node, host.substr(0, host.find('.')));
  CHECK_EQ(c.unix_socket_mode, 0660);
  CHECK(c.kinds.count("dinst-install") == 1 && c.kinds.count("dinst-pkg") == 1 && c.kinds.count("bazel") == 1 && c.kinds.count("cp") == 1 && c.kinds.count("mkdir") == 1);
  std::string rc = slurp("system/farmd-cpp/etc/farmd.base.rc.conf");
  CHECK(rc.find("farmd_enable=\"YES\"") != std::string::npos && rc.find("farmd_rundir=\"/var/run/farmd\"") != std::string::npos);
}

TEST(the_linux_package_config_and_sysusers_entry_match_the_unit) {
  TmpDir td;
  Json j = J(slurp("system/farmd-cpp/etc/farmd.linux.json"));
  CHECK_EQ(j.get("state_dir").str(), std::string("/var/lib/farmd"));          // the unit's StateDirectory=farmd
  CHECK_EQ(j.get("unix_socket").str(), std::string("/var/run/farmd/farmd.sock"));   // its RuntimeDirectory=farmd
  CHECK(!j.has("listen"));
  std::string group = j.get("unix_socket_group").str();
  CHECK(slurp("system/farmd-cpp/etc/farmd.sysusers.conf").find("g " + group + " -") != std::string::npos);   // the group exists at boot
  std::string unit = slurp("system/farmd-cpp/etc/farmd-system.service");
  CHECK(unit.find("StateDirectory=farmd") != std::string::npos && unit.find("RuntimeDirectory=farmd") != std::string::npos);
  CHECK(unit.find("/etc/farmd/farmd.json") != std::string::npos);
  j["state_dir"] = td.path + "/s";
  j["kinds_dir"] = "system/farmd-cpp/etc/kinds.d";
  Config c;
  std::string err;
  CHECK(Config::from_json(j, {}, &c, &err));
  if (!err.empty()) fprintf(stderr, "linux config: %s\n", err.c_str());
}

TEST(the_shipped_host_configs_default_to_one_gib_so_a_two_gib_guest_can_run_a_job) {
  for (const char* n : {"farmd.base.json", "farmd.linux.json", "farmd.system.json"}) {
    std::string raw = slurp(std::string("system/farmd-cpp/etc/") + n);
    auto mem = [&](const char* section) {                         // "mem_bytes" inside the named object
      size_t p = raw.find(std::string("\"") + section + "\"");
      p = p == std::string::npos ? p : raw.find("\"mem_bytes\":", p);
      return p == std::string::npos ? -1LL : atoll(raw.c_str() + p + 12);
    };
    CHECK(mem("default_limits") > 0 && mem("default_limits") <= (1LL << 30));
    CHECK(mem("limits") >= (4LL << 30));                              // a submit may still ask for more
  }
}

TEST(farmctl_uses_the_hosts_own_socket_when_no_endpoint_is_given) {
  struct ShortDir { std::string p; ShortDir() { char t[] = "/tmp/fdsXXXXXX"; p = mkdtemp(t) ? t : ""; } ~ShortDir() { rmrf(p); } } sd;
  TmpDir td;
  Farm f(make_cfg(td.path + "/s"));
  Auth auth("", "");
  f.set_auth_open(true);
  f.start_loop();
  HttpServer srv([&](const Request& rq) { return handle_request(f, auth, rq); });
  std::string err, sock = sd.p + "/farmd.sock", out;
  CHECK(srv.listen_unix(sock, &err));
  srv.start();
  CHECK_EQ(run("env -u FARMD_ENDPOINT FARMD_SOCKET=" + sock + " system/farmd-cpp/farmctl status", &out), 0);
  CHECK(out.find("accepting") != std::string::npos);
  CHECK_EQ(run("env -u FARMD_ENDPOINT FARMD_SOCKET=" + sock + " system/farmd-cpp/farmctl task run echo local", &out), 0);
  CHECK(out.find("local") != std::string::npos);
  // an explicit endpoint still wins: nothing listens there
  CHECK_EQ(run("env FARMD_SOCKET=" + sock + " FARMD_ENDPOINT=http://127.0.0.1:1 system/farmd-cpp/farmctl --timeout 1 status", &out), 4);
  srv.stop();                    // (the loopback fallback is not asserted: a worker host really listens on 7391)
  f.shutdown();
}

TEST_MAIN()
