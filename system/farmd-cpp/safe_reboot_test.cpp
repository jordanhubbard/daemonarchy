// SPDX-License-Identifier: BSD-2-Clause
// Branch coverage for the reboot guard with a fake home, a fake farmd probe and a fake reboot hook. Touches nothing real.
#include <sys/stat.h>
#include <utime.h>

#include "api.hpp"
#include "safe_reboot.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {

struct Host {
  TmpDir td;
  std::string transcript, rebooted;
  std::vector<std::string> argv;
  std::string out;
  Host() {
    std::string proj = td.path + "/home/u/.claude/projects/p";
    system(("mkdir -p " + proj + " " + td.path + "/state").c_str());
    transcript = proj + "/s.jsonl";
  }
  void touch(long age) {
    std::ofstream(transcript) << "";
    struct utimbuf t;
    t.actime = t.modtime = time(nullptr) - age;
    utime(transcript.c_str(), &t);
  }
  void fresh() { touch(0); }
  void stale() { touch(2 * 3600); }
  RebootConfig cfg(const std::string& probe = "true", const std::string& maxd = "360") {
    std::map<std::string, std::string> env = {{"USERS", "u"}, {"HOMES_ROOT", td.path + "/home"}, {"STATE_DIR", td.path + "/state"},
                                               {"SAFE_REBOOT_CONF", "/nonexistent"}, {"LOCAL_SOCK", td.path + "/none.sock"},
                                               {"REBOOT_CMD", "touch " + td.path + "/rebooted"}, {"MAX_DEFER_MINUTES", maxd}, {"FARMD_PROBE_CMD", probe}};
    return load_reboot_config(env);
  }
  int run(RebootMode m, const RebootConfig& c, long uptime = 1000000) {
    std::ostringstream o;
    RebootHooks h;
    argv.clear();
    h.reboot = [this](const std::vector<std::string>& a) { argv = a; std::ofstream(td.path + "/rebooted") << "x"; };
    h.syslog = [](const std::string&) {};
    int rc = safe_reboot(c, m, time(nullptr), uptime, o, h);
    out = o.str();
    return rc;
  }
  bool did_reboot() { return access((td.path + "/rebooted").c_str(), F_OK) == 0; }
  std::string state(const std::string& n) { return td.path + "/state/" + n; }
};

}  // namespace

TEST(check_reports_idle_and_busy) {
  Host h;
  h.stale();
  CHECK_EQ(h.run(RebootMode::Check, h.cfg()), 0);                          // idle host is free
  h.fresh();
  CHECK_EQ(h.run(RebootMode::Check, h.cfg()), 1);                          // a transcript written now is busy
  CHECK(h.out.find("agent transcript") != std::string::npos);              // ...and says why
  h.stale();
  CHECK_EQ(h.run(RebootMode::Check, h.cfg("echo w1 1 0")), 1);             // a running farmd job is busy
  CHECK(h.out.find("farmd w1: 1 running") != std::string::npos);           // ...and names the worker
  CHECK_EQ(h.run(RebootMode::Check, h.cfg("echo w2 0 3")), 1);             // a queued job is busy
  CHECK_EQ(h.run(RebootMode::Check, h.cfg("echo w3 0 0")), 0);             // idle workers are free
}

TEST(free_host_reboots_and_leaves_a_note) {
  Host h;
  h.stale();
  CHECK_EQ(h.run(RebootMode::Run, h.cfg()), 0);
  CHECK(h.did_reboot());
  CHECK(h.argv.size() == 2 && h.argv[0] == "touch");
  CHECK(!slurp(h.state("last-reboot.json")).empty());
}

TEST(busy_host_defers_and_remembers_when_it_began) {
  Host h;
  h.fresh();
  CHECK_EQ(h.run(RebootMode::Run, h.cfg()), 75);
  CHECK(!h.did_reboot());
  CHECK(!slurp(h.state("first-deferred")).empty());
}

TEST(deferred_past_the_cap_reboots_anyway_and_says_so) {
  Host h;
  h.fresh();
  std::ofstream(h.state("first-deferred")) << (time(nullptr) - 7 * 3600) << "\n";
  CHECK_EQ(h.run(RebootMode::Run, h.cfg()), 0);
  CHECK(h.did_reboot());
  std::string note = slurp(h.state("last-reboot.json"));
  CHECK(note.find("\"forced\":1") != std::string::npos);
  CHECK(note.find("agent transcript") != std::string::npos);
  CHECK(access(h.state("first-deferred").c_str(), F_OK) != 0);             // the deferral clock is cleared
}

TEST(a_host_that_just_booted_is_left_alone) {
  Host h;
  h.stale();
  RebootConfig c = h.cfg();
  c["MIN_UPTIME_MINUTES"] = "99999999";
  CHECK_EQ(h.run(RebootMode::Run, c), 0);
  CHECK(!h.did_reboot());
}

TEST(dry_run_never_reboots) {
  Host h;
  h.stale();
  CHECK_EQ(h.run(RebootMode::DryRun, h.cfg()), 0);
  CHECK(!h.did_reboot());
  CHECK(h.out.find("would run") != std::string::npos);
  CHECK(access(h.state("last-reboot.json").c_str(), F_OK) != 0);
}

TEST(a_conf_file_overrides_the_environment_as_a_sourced_file_did) {
  TmpDir td;
  std::ofstream(td.path + "/conf") << "# comment\nACTIVE_MINUTES=1\nexport MAX_DEFER_MINUTES='5'\nUNKNOWN=1\n";
  RebootConfig c = load_reboot_config({{"SAFE_REBOOT_CONF", td.path + "/conf"}, {"ACTIVE_MINUTES", "99"}, {"STATE_DIR", "/x"}});
  CHECK_EQ(c["ACTIVE_MINUTES"], std::string("1"));       // the file wins
  CHECK_EQ(c["MAX_DEFER_MINUTES"], std::string("5"));
  CHECK_EQ(c["STATE_DIR"], std::string("/x"));           // unset in the file: the environment
  CHECK_EQ(c["USERS"], std::string("jkh"));              // unset anywhere: the default
  CHECK(!c.count("UNKNOWN"));
}

TEST(shell_split_words) {
  auto w = shell_split("touch \"/a b/c\" 'd e' f\\ g");
  CHECK_EQ(w.size(), 4u);
  CHECK_EQ(w[1], std::string("/a b/c"));
  CHECK_EQ(w[2], std::string("d e"));
  CHECK_EQ(w[3], std::string("f g"));
}

TEST(a_real_farmd_endpoint_counts_and_an_unreachable_one_is_logged) {
  Host h;
  h.stale();
  HttpServer srv([](const Request& rq) {
    Response r;
    r.body = rq.path == "/v1/tasks" ? R"({"tasks":[{"state":"running"},{"state":"queued"},{"state":"queued"},{"state":"succeeded"}]})" : "{}";
    return r;
  });
  std::string err;
  CHECK(srv.listen_tcp("127.0.0.1:0", &err));
  srv.start();
  RebootConfig c = h.cfg("");
  std::string url = "http://127.0.0.1:" + std::to_string(srv.port());
  c["FLEET_ENDPOINTS"] = url + " http://127.0.0.1:1";
  std::ostringstream log;
  auto fs = farmd_counts(c, log);   // other ssh -L tunnels of this host may be counted too: look at ours
  srv.stop();
  const Farmd* ours = nullptr;
  for (const auto& f : fs) if (f.name == url) ours = &f;
  CHECK(ours != nullptr);
  if (ours) { CHECK_EQ(ours->running, 1L); CHECK_EQ(ours->queued, 2L); }
  CHECK(log.str().find("http://127.0.0.1:1 unreachable") != std::string::npos);
}

TEST_MAIN()
