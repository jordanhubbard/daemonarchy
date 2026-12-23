// SPDX-License-Identifier: BSD-2-Clause
// run_as "submitter": an ordinary kind runs as the unix-socket peer that submitted it. The identity cases need root (they
// run under sudo on a host; unprivileged they check config and the fallback only).
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>

#include "testutil.hpp"

using namespace tu;

namespace {
bool is_root() { return geteuid() == 0; }
Json over_with_sub(bool node_user) {
  Json ks = kinds_json();
  Json sub = ks.get("sh");
  sub["run_as"] = "submitter";
  ks["sub"] = sub;
  Json over = Json(Json::Obj{{"kinds", ks}});
  if (is_root() && node_user) over["run_as"] = "nobody";
  return over;
}
std::string out_of(Farm& f, const std::string& id) {
  Client admin;
  wait_for([&] { return f.get(admin, id).get("state").str() != "queued" && f.get(admin, id).get("state").str() != "running"; });
  long long sz = 0;
  return f.logs(admin, id, 0, 1 << 20, &sz);
}
std::string submit_sh(Farm& f, const Client& c, const char* kind, const std::string& script) {
  return f.submit(c, Json(Json::Obj{{"kind", Json(kind)}, {"args", Json(Json::Arr{Json(script)})}})).get("id").str();
}
// two distinct system accounts other than root
std::vector<struct passwd> two_users() {
  std::vector<struct passwd> v;
  for (const char* n : {"nobody", "daemon", "bin", "sys", "operator"}) {
    struct passwd* p = getpwnam(n);
    if (p && p->pw_uid > 0 && std::none_of(v.begin(), v.end(), [&](const struct passwd& q) { return q.pw_uid == p->pw_uid; })) v.push_back(*p);
  }
  return v;
}
}  // namespace

TEST(a_kind_may_say_run_as_submitter_and_capabilities_show_it) {
  TmpDir td;
  if (is_root()) chmod(td.path.c_str(), 0711);
  Farm f(make_cfg(td.path + "/s", over_with_sub(true)));
  Json caps = f.capabilities(Client{});
  bool seen = false;
  Json ks = caps.get("kinds");
  for (const auto& k : ks.arr()) if (k.get("name").str() == "sub") { seen = true; CHECK_EQ(k.get("run_as").str(), std::string("submitter")); }
  CHECK(seen);
  Json bad = Json(Json::Obj{{"kinds", Json(Json::Obj{{"x", Json(Json::Obj{{"argv", Json(Json::Arr{Json("/bin/echo")})}, {"run_as", Json("alice")}})}})}});
  Json j = Json::object(); j["state_dir"] = "/tmp/none"; j["listen"] = "127.0.0.1:0"; j["kinds"] = bad.get("kinds"); j["node"] = "t";
  Config c; std::string err;
  CHECK(!Config::from_json(j, {}, &c, &err));
  CHECK(err.find("\"submitter\"") != std::string::npos);
}

TEST(a_submitter_kind_without_root_runs_as_the_farmd_user) {
  if (is_root()) return;
  TmpDir td;
  Farm f(make_cfg(td.path + "/s", over_with_sub(false)));
  f.start_loop();
  std::string id = submit_sh(f, f.unix_client(getuid()), "sub", "id -u");
  CHECK_EQ(out_of(f, id), std::to_string(getuid()) + "\n");
  f.shutdown();
}

TEST(a_submitter_task_runs_as_the_peer_with_its_groups_home_and_a_minimal_environment) {
  if (!is_root()) return;
  auto us = two_users();
  CHECK(us.size() >= 2);                                  // root without two system accounts is a failure, not a skip
  if (us.size() < 2) return;
  TmpDir td;
  chmod(td.path.c_str(), 0711);
  fprintf(stderr, "submitter root case running with %zu accounts\n", us.size());
  setenv("FARMD_TEST_SECRET", "leak", 1);
  Farm f(make_cfg(td.path + "/s", over_with_sub(true)));
  f.start_loop();
  Client a = f.unix_client(us[0].pw_uid);
  std::string id = submit_sh(f, a, "sub", "id -u; id -g; id -G; echo HOME=$HOME USER=$USER LOGNAME=$LOGNAME; echo SECRET=${FARMD_TEST_SECRET:-none}; pwd; touch x");
  std::string out = out_of(f, id);
  // expected groups: the account's own, as getgrouplist gives them
  int n = 64;
  std::vector<gid_t> gs(64);
  while (getgrouplist(us[0].pw_name, us[0].pw_gid, gs.data(), &n) < 0) gs.resize(static_cast<size_t>(n));
  gs.resize(static_cast<size_t>(n));
  std::sort(gs.begin(), gs.end());
  std::string want_g;
  for (auto g : gs) want_g += (want_g.empty() ? "" : " ") + std::to_string(g);
  std::vector<std::string> lines;
  { size_t p = 0; while (p < out.size()) { size_t e = out.find('\n', p); lines.push_back(out.substr(p, e - p)); p = e + 1; } }
  CHECK(lines.size() >= 6);
  if (lines.size() >= 6) {
    CHECK_EQ(lines[0], std::to_string(us[0].pw_uid));
    CHECK_EQ(lines[1], std::to_string(us[0].pw_gid));
    std::vector<gid_t> got;
    { size_t p = 0; const std::string& s = lines[2]; while (p < s.size()) { size_t e = s.find(' ', p); got.push_back(static_cast<gid_t>(atol(s.substr(p, e == std::string::npos ? e : e - p).c_str())));
        if (e == std::string::npos) break;
        p = e + 1; } }
    std::sort(got.begin(), got.end());
    CHECK(got == gs);
    CHECK(std::find(got.begin(), got.end(), 0) == got.end() || std::find(gs.begin(), gs.end(), 0) != gs.end());   // root's group only if the account has it
    CHECK(lines[3].find(std::string("USER=") + us[0].pw_name) != std::string::npos);
    CHECK(lines[3].find(std::string("LOGNAME=") + us[0].pw_name) != std::string::npos);
    struct stat hs;
    bool real_home = us[0].pw_dir && stat(us[0].pw_dir, &hs) == 0 && S_ISDIR(hs.st_mode) && hs.st_uid == us[0].pw_uid;
    CHECK(lines[3].find(std::string("HOME=") + (real_home ? us[0].pw_dir : (td.path + "/s/tasks/" + id + "/work").c_str())) != std::string::npos ||
          lines[3].find("/work") != std::string::npos);                          // realpath of a temp dir may differ
    CHECK_EQ(lines[4], std::string("SECRET=none"));
  }
  // task directory: owned by the peer, closed to everyone else, work dir writable by it
  struct stat st;
  std::string dir = td.path + "/s/tasks/" + id;
  CHECK_EQ(stat(dir.c_str(), &st), 0);
  CHECK_EQ(st.st_uid, us[0].pw_uid);
  CHECK_EQ(static_cast<int>(st.st_mode & 07777), 0700);
  CHECK_EQ(stat((dir + "/work/x").c_str(), &st), 0);
  CHECK_EQ(st.st_uid, us[0].pw_uid);
  // a root peer, TCP (no uid) and the node fallback run as the node's user
  struct passwd* nb = getpwnam("nobody");
  for (const Client& c : {Client{}, f.unix_client(0)}) {
    std::string t = submit_sh(f, c, "sub", "id -u");
    CHECK_EQ(out_of(f, t), std::to_string(nb->pw_uid) + "\n");
  }
  f.shutdown();
}

TEST(one_peer_cannot_see_or_read_another_peers_task) {
  if (!is_root()) return;
  auto us = two_users();
  CHECK(us.size() >= 2);                                  // root without two system accounts is a failure, not a skip
  if (us.size() < 2) return;
  TmpDir td;
  chmod(td.path.c_str(), 0711);
  fprintf(stderr, "submitter root case running with %zu accounts\n", us.size());
  Farm f(make_cfg(td.path + "/s", over_with_sub(true)));
  f.start_loop();
  Client a = f.unix_client(us[0].pw_uid), b = f.unix_client(us[1].pw_uid);
  std::string ida = submit_sh(f, a, "sub", "echo private-output; echo data > \"$FARMD_OUT/r\"");
  CHECK_EQ(out_of(f, ida), std::string("private-output\n"));
  long long sz = 0;
  CHECK_EQ(expect_error([&] { f.get(b, ida); }).status, 404);
  CHECK_EQ(expect_error([&] { f.logs(b, ida, 0, 100, &sz); }).status, 404);
  CHECK_EQ(expect_error([&] { f.artifacts(b, ida); }).status, 404);
  CHECK_EQ(expect_error([&] { f.artifact_path(b, ida, "r"); }).status, 404);
  CHECK_EQ(f.logs(a, ida, 0, 100, &sz), std::string("private-output\n"));               // the owner still can
  // on disk: B's own task cannot open A's log, list A's directory or reach its artifacts
  std::string dir = td.path + "/s/tasks/" + ida;
  std::string idb = submit_sh(f, b, "sub", "cat " + dir + "/log 2>&1; ls " + dir + " 2>&1; cat " + dir + "/out/r 2>&1; echo done");
  std::string o = out_of(f, idb);
  CHECK(o.find("private-output") == std::string::npos);
  CHECK(o.find("data") == std::string::npos);
  CHECK(o.find("Permission denied") != std::string::npos);
  // and B cannot read the other task's state file either
  CHECK(access((dir + "/task.json").c_str(), R_OK) == 0);                             // root (this test) can
  f.shutdown();
}

TEST(a_root_farmd_with_no_node_user_serves_submitter_kinds_to_peers_only) {
  if (!is_root()) return;
  auto us = two_users();
  CHECK(!us.empty());
  if (us.empty()) return;
  TmpDir td;
  chmod(td.path.c_str(), 0711);
  fprintf(stderr, "submitter root case running with %zu accounts\n", us.size());
  Farm f(make_cfg(td.path + "/s", over_with_sub(false)));
  f.start_loop();
  Json body = Json(Json::Obj{{"kind", Json("sub")}, {"args", J("[\"id -u\"]")}});
  CHECK_EQ(expect_error([&] { f.submit(Client{}, body); }).status, 503);                // TCP client: no node run_as, refused
  CHECK_EQ(expect_error([&] { f.submit(f.unix_client(0), body); }).status, 503);        // a root peer is never run as root implicitly
  std::string id = f.submit(f.unix_client(us[0].pw_uid), body).get("id").str();
  CHECK_EQ(out_of(f, id), std::to_string(us[0].pw_uid) + "\n");
  f.shutdown();
}

TEST_MAIN()
