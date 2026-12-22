// SPDX-License-Identifier: BSD-2-Clause
// Runner variants. process everywhere; cgroup on Linux (needs a delegated cgroup2 directory; skipped, loudly, if there is none);
// jail on FreeBSD (needs root; skipped, loudly, otherwise).
#include <sys/stat.h>

#include <cstring>

#include "testutil.hpp"

using namespace tu;
using namespace farmd;

namespace {

Json spec(const char* kind, const std::string& arg) {
  Json s = Json::object();
  s["kind"] = kind;
  s["args"] = Json(Json::Arr{Json(arg)});
  return s;
}

std::string submit(Farm& f, const Json& s) { return f.submit(Client{}, s).get("id").str(); }

bool finished(Farm& f, const std::string& id, std::string* state) {
  *state = f.get(Client{}, id).get("state").str();
  return *state == "succeeded" || *state == "failed" || *state == "cancelled";
}

std::string log_of(Farm& f, const std::string& id) { long long sz; return f.logs(Client{}, id, 0, 65536, &sz); }

bool is_dir(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }

}  // namespace

TEST(runner_config_is_validated) {
  Config c;
  std::string err;
  CHECK(Config::from_json(Json::object(), {}, &c, &err));
  CHECK_EQ(c.runner.kind, std::string("process"));
  Json bad = Json::object(); bad["runner"] = "docker";
  CHECK(!Config::from_json(bad, {}, &c, &err));
  Json ip = Json::object(); ip["runner"] = "jail"; ip["jail"] = Json(Json::Obj{{"ip4", Json("everything")}});
  CHECK(!Config::from_json(ip, {}, &c, &err));
  Json ok = Json::object(); ok["runner"] = "cgroup"; ok["cgroup"] = Json(Json::Obj{{"root", Json("/x")}, {"pids", Json(77)}});
  CHECK(Config::from_json(ok, {}, &c, &err));
  CHECK_EQ(c.runner.cgroup_root, std::string("/x"));
  CHECK_EQ(c.runner.cgroup_pids, 77LL);
}

TEST(runner_unavailable_on_this_platform_is_refused_at_start) {
  TmpDir td;
#ifdef __linux__
  const char* other = "jail";
#else
  const char* other = "cgroup";
#endif
  Json o = Json::object(); o["runner"] = other;
  bool threw = false;
  try { Farm f(make_cfg(td.path + "/s", o)); } catch (const std::exception& e) { threw = std::string(e.what()).find("not available") != std::string::npos; }
  CHECK(threw);
}

TEST(process_runner_is_the_default_and_reports_itself) {
  TmpDir td;
  Farm f(make_cfg(td.path + "/s"));
  CHECK_EQ(f.capabilities(Client{}).get("runner").str(), std::string("process"));
}

#ifdef __linux__

TEST(cgroup_runner_confines_a_task_and_removes_its_group) {
  TmpDir td;
  // a dedicated, empty cgroup under this process's own (delegated to the user on a systemd host)
  std::string own;
  { std::string s = slurp("/proc/self/cgroup"); size_t p = s.find("0::"); if (p != std::string::npos) own = "/sys/fs/cgroup" + s.substr(p + 3, s.find('\n', p) - p - 3); }
  // a sibling of it: the parent has the controllers enabled for its children, and an empty cgroup can pass them on
  if (own.rfind('/') != std::string::npos) own = own.substr(0, own.rfind('/'));
  std::string root = own + "/farmd-test-" + std::to_string(getpid());
  if (own.empty() || mkdir(root.c_str(), 0755) != 0) { std::cerr << "SKIP cgroup_runner: no writable cgroup2 directory at " << own << "\n"; return; }
  Json o = Json::object();
  o["runner"] = "cgroup"; o["cgroup"] = Json(Json::Obj{{"root", Json(root)}, {"pids", Json(123)}});
  std::unique_ptr<Farm> f;
  try { f.reset(new Farm(make_cfg(td.path + "/s", o))); } catch (const std::exception& e) {
    std::cerr << "SKIP cgroup_runner: " << e.what() << "\n";
    rmdir(root.c_str());
    return;
  }
  f->start_loop();
  CHECK_EQ(f->capabilities(Client{}).get("runner").str(), std::string("cgroup"));
  std::string id = submit(*f, spec("sh", "cat /proc/self/cgroup; cat /sys/fs/cgroup$(sed 's/0:://' /proc/self/cgroup)/memory.max; cat /sys/fs/cgroup$(sed 's/0:://' /proc/self/cgroup)/pids.max"));
  std::string st;
  CHECK(wait_for([&] { return finished(*f, id, &st); }));
  CHECK_EQ(st, std::string("succeeded"));
  std::string log = log_of(*f, id);
  CHECK(log.find("/farmd-test-" + std::to_string(getpid()) + "/t-" + id) != std::string::npos);
  CHECK(log.find("123") != std::string::npos);                       // pids.max
  CHECK(log.find(std::to_string(Limits().mem_bytes)) != std::string::npos);   // memory.max is the task's default limit
  CHECK(wait_for([&] { return !is_dir(root + "/t-" + id); }));         // the group is gone once the task is
  // cancel kills everything in the group, including a process that left the process group
  std::string id2 = submit(*f, spec("sh", "setsid sleep 300 & sleep 300"));
  CHECK(wait_for([&] { return slurp(root + "/t-" + id2 + "/cgroup.procs").size() > 6; }));   // sh, setsid'd sleep, sleep
  CHECK(f->cancel(Client{}, id2).get("state").str() != "");
  CHECK(wait_for([&] { return finished(*f, id2, &st); }));
  CHECK(wait_for([&] { return !is_dir(root + "/t-" + id2); }));
  f->shutdown();
  f.reset();
  rmdir((root + "/farmd-main").c_str());
  rmdir(root.c_str());
}

#endif

#ifdef __FreeBSD__

TEST(jail_runner_confines_a_task_and_removes_its_jail) {
  if (geteuid() != 0) { std::cerr << "SKIP jail_runner: needs root\n"; return; }
  TmpDir td;
  chmod(td.path.c_str(), 0711);   // the task user traverses it to the state directory
  Json o = Json::object();
  o["runner"] = "jail";
  o["run_as"] = "nobody";   // a root daemon refuses to run root tasks; the jail is entered before dropping to this user
  std::unique_ptr<Farm> f;
  try { f.reset(new Farm(make_cfg(td.path + "/s", o))); } catch (const std::exception& e) { std::cerr << "SKIP jail_runner: " << e.what() << "\n"; return; }
  f->start_loop();
  CHECK_EQ(f->capabilities(Client{}).get("runner").str(), std::string("jail"));
  std::string id = submit(*f, spec("sh", "sysctl -n security.jail.jailed; hostname >/dev/null; ps ax 2>/dev/null | wc -l"));
  std::string st;
  CHECK(wait_for([&] { return finished(*f, id, &st); }));
  std::string log = log_of(*f, id);
  if (log.rfind("1\n", 0) != 0) std::cerr << "jail task " << st << ": " << f->get(Client{}, id).get("error").str() << " log: " << log << "\n";
  CHECK(log.rfind("1\n", 0) == 0);                                   // security.jail.jailed is 1 inside
  CHECK(system(("jls -j farmd-" + id + " >/dev/null 2>&1").c_str()) != 0);   // the jail is gone with its task
  std::string id2 = submit(*f, spec("sh", "sleep 300"));
  CHECK(wait_for([&] { return system(("jls -j farmd-" + id2 + " >/dev/null 2>&1").c_str()) == 0; }));
  f->cancel(Client{}, id2);
  CHECK(wait_for([&] { return finished(*f, id2, &st); }));
  CHECK(wait_for([&] { return system(("jls -j farmd-" + id2 + " >/dev/null 2>&1").c_str()) != 0; }));
  f->shutdown();
}

#endif

TEST_MAIN()
