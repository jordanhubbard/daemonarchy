// SPDX-License-Identifier: BSD-2-Clause
// Per-kind root, verbs, per-kind kill grace, the unix-socket peer identity, and the attach library.
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fstream>
#include <regex>

#include "api.hpp"
#include "auth.hpp"
#include "client.hpp"
#include "http.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
Json root_kind(const std::string& exe, const std::string& verbs_json, const std::string& pattern) {
  Json k = Json::object();
  k["argv"] = Json(Json::Arr{Json(exe)});
  k["run_as"] = "root";
  if (!verbs_json.empty()) k["verbs"] = J(verbs_json);
  if (!pattern.empty()) k["arg_pattern"] = Json(pattern);
  return k;
}
std::string load_error(const Json& over) {
  Json j = Json::object();
  j["state_dir"] = "/tmp/none"; j["listen"] = "127.0.0.1:0"; j["kinds"] = kinds_json(); j["node"] = "t";
  for (const auto& kv : over.obj()) j[kv.first] = kv.second;
  Config c;
  std::string err;
  return Config::from_json(j, {}, &c, &err) ? "" : err;
}
Json with_kind(const std::string& name, const Json& k) {
  Json ks = kinds_json();
  ks[name] = k;
  return Json(Json::Obj{{"kinds", ks}});
}
bool is_root() { return geteuid() == 0; }
// A root farmd refuses ordinary tasks without a task user, so tests that run ordinary kinds name one.
void traversable(const TmpDir& d) { if (is_root()) chmod(d.path.c_str(), 0711); }   // the task user must reach its directories
Json as_user(Json over = Json::object()) { if (is_root()) over["run_as"] = "nobody"; return over; }
}  // namespace

TEST(a_root_kind_without_verbs_and_a_pattern_is_refused_at_load) {
  CHECK(load_error(with_kind("rk", root_kind("/usr/bin/id", "", ""))).find("needs verbs and arg_pattern") != std::string::npos);
  CHECK(load_error(with_kind("rk", root_kind("/usr/bin/id", "[\"-u\"]", ""))).find("needs verbs and arg_pattern") != std::string::npos);
  CHECK(load_error(with_kind("rk", root_kind("/usr/bin/id", "", "[a-z]+"))).find("needs verbs and arg_pattern") != std::string::npos);
  CHECK_EQ(load_error(with_kind("rk", root_kind("/usr/bin/id", "[\"-u\"]", "[a-z]+"))), std::string(""));
  // interpreters and wrappers cannot be root kinds
  for (const char* sh : {"/bin/sh", "/usr/bin/env", "/usr/bin/python3", "/usr/local/bin/lua5.4", "/usr/bin/sudo"})
    CHECK(load_error(with_kind("rk", root_kind(sh, "[\"x\"]", "[a-z]+"))).find("interpreter or wrapper") != std::string::npos);
  // a relative program, a bad verb, a bad regex, a bad run_as
  CHECK(!load_error(with_kind("rk", root_kind("id", "[\"x\"]", "[a-z]+"))).empty());
  CHECK(load_error(with_kind("rk", root_kind("/usr/bin/id", "[\"a b\"]", "[a-z]+"))).find("bad verb") != std::string::npos);
  CHECK(load_error(with_kind("rk", root_kind("/usr/bin/id", "[\"x\"]", "[a-z"))).find("regular expression") != std::string::npos);
  Json bad = root_kind("/usr/bin/id", "[\"x\"]", "[a-z]+"); bad["run_as"] = "alice";
  CHECK(load_error(with_kind("rk", bad)).find("may only be") != std::string::npos);
  // there is no global root switch any more
  CHECK(load_error(Json(Json::Obj{{"allow_root_tasks", Json(true)}})).find("removed") != std::string::npos);
  // kill grace bounds, socket mode
  Json g = Json::object(); g["argv"] = Json(Json::Arr{Json("/bin/echo")}); g["kill_grace_seconds"] = -2;
  CHECK(load_error(with_kind("g", g)).find("kill_grace_seconds") != std::string::npos);
  CHECK(!load_error(Json(Json::Obj{{"unix_socket_mode", Json("0666")}})).empty());
  CHECK(!load_error(Json(Json::Obj{{"unix_socket_mode", Json("0660")}})).empty());   // needs a group
  CHECK_EQ(load_error(Json(Json::Obj{{"unix_socket_mode", Json("0660")}, {"unix_socket_group", Json("wheel")}})), std::string(""));
}

TEST(verbs_and_the_pattern_constrain_every_argument) {
  TmpDir td;
  traversable(td);
  Json k = Json::object();
  k["argv"] = Json(Json::Arr{Json("/bin/echo")}); k["verbs"] = J("[\"install\",\"remove\"]"); k["arg_pattern"] = Json("[a-z0-9._-]+");
  Farm f(make_cfg(td.path + "/s", as_user(with_kind("pkg", k))));
  Json ok = Json(Json::Obj{{"kind", Json("pkg")}, {"args", J("[\"install\",\"gzip\"]")}});
  CHECK_EQ(f.submit(Client{}, ok).get("kind").str(), std::string("pkg"));
  CHECK_EQ(expect_error([&] { f.submit(Client{}, Json(Json::Obj{{"kind", Json("pkg")}, {"args", J("[\"rm\",\"gzip\"]")}})); }).status, 400);
  CHECK_EQ(expect_error([&] { f.submit(Client{}, Json(Json::Obj{{"kind", Json("pkg")}})); }).status, 400);                      // no verb
  CHECK_EQ(expect_error([&] { f.submit(Client{}, Json(Json::Obj{{"kind", Json("pkg")}, {"args", J("[\"install\",\"a;b\"]")}})); }).status, 400);
  CHECK_EQ(expect_error([&] { f.submit(Client{}, Json(Json::Obj{{"kind", Json("pkg")}, {"args", J("[\"install\",\"--x y\"]")}})); }).status, 400);
  f.shutdown();
}

TEST(root_kinds_need_a_root_farmd_and_are_hidden_from_clients_that_may_not_run_them) {
  TmpDir td;
  traversable(td);
  Farm f(make_cfg(td.path + "/s", as_user(with_kind("rk", root_kind("/usr/bin/id", "[\"-u\"]", "-u")))));
  Json spec = Json(Json::Obj{{"kind", Json("rk")}, {"args", J("[\"-u\"]")}});
  if (!is_root()) {
    ApiError e = expect_error([&] { f.submit(f.unix_client(getuid()), spec); });
    CHECK_EQ(e.status, 503);                                        // honoured only when farmd itself is root
  }
  auto has_kind = [&](const Client& c) { Json caps = f.capabilities(c); for (const auto& k : caps.get("kinds").arr()) if (k.get("name").str() == "rk") return true; return false; };
  CHECK(!has_kind(Client{}));                                       // an anonymous (open TCP) client never sees or runs it
  CHECK(has_kind(f.unix_client(0)));                                // root on the socket does
  CHECK(has_kind(f.unix_client(getuid())));                         // and so does farmd's own user
  Client tok; tok.scopes = {"submit"}; tok.kinds = {"*"};
  CHECK(!has_kind(tok));                                            // a token with "*" is not enough
  tok.kinds = {"rk"};
  CHECK(has_kind(tok));                                             // a token must name the kind
  Json caps;
  Json all = f.capabilities(f.unix_client(0));
  for (const auto& k : all.get("kinds").arr()) if (k.get("name").str() == "rk") caps = k;
  CHECK_EQ(caps.get("run_as").str(), std::string("root"));
  CHECK_EQ(caps.get("verbs").arr().size(), size_t(1));
  f.shutdown();
}

TEST(a_root_farmd_runs_root_kinds_as_root_and_other_kinds_as_the_task_user) {
  if (!is_root()) { fprintf(stderr, "skipped: not root\n"); return; }
  TmpDir td;
  traversable(td);
  Json over = with_kind("rk", root_kind("/usr/bin/id", "[\"-u\"]", "-u"));
  over["run_as"] = "nobody";
  Farm f(make_cfg(td.path + "/s", over));
  f.start_loop();
  Json spec = Json(Json::Obj{{"kind", Json("rk")}, {"args", J("[\"-u\"]")}});
  CHECK_EQ(expect_error([&] { f.submit(Client{}, spec); }).status, 403);   // anonymous: no
  Client root = f.unix_client(0);
  std::string id = f.submit(root, spec).get("id").str();
  CHECK(wait_for([&] { return f.get(root, id).get("state").str() == "succeeded"; }));
  long long sz = 0;
  CHECK_EQ(f.logs(root, id, 0, 100, &sz), std::string("0\n"));
  Json other = Json(Json::Obj{{"kind", Json("sh")}, {"args", J("[\"id -u\"]")}});
  std::string id2 = f.submit(root, other).get("id").str();
  CHECK(wait_for([&] { return f.get(root, id2).get("state").str() == "succeeded"; }));
  CHECK(f.logs(root, id2, 0, 100, &sz) != std::string("0\n"));              // dropped to nobody
  f.shutdown();
  // root without run_as: ordinary kinds are refused, root kinds still run
  TmpDir td2;
  traversable(td2);
  Farm g(make_cfg(td2.path + "/s", with_kind("rk", root_kind("/usr/bin/id", "[\"-u\"]", "-u"))));
  CHECK_EQ(expect_error([&] { g.submit(g.unix_client(0), other); }).status, 503);
  CHECK_EQ(g.submit(g.unix_client(0), spec).get("kind").str(), std::string("rk"));
  g.shutdown();
}

TEST(kill_grace_is_per_kind_with_the_node_value_as_the_default) {
  TmpDir td;
  traversable(td);
  Json kk = kinds_json();
  Json quick = kk.get("sh"); quick["kill_grace_seconds"] = 0.3;
  kk["quick"] = quick;
  Json over = Json::object(); over["kinds"] = kk; over["kill_grace"] = 4.0;
  Farm f(make_cfg(td.path + "/s", as_user(over)));
  f.start_loop();
  Json body = Json(Json::Obj{{"args", J("[\"trap '' TERM; echo up; while :; do sleep 0.1; done\"]")}});
  auto submit = [&](const char* kind) { Json b = body; b["kind"] = kind; return f.submit(Client{}, b).get("id").str(); };
  std::string q = submit("quick"), s = submit("sh");
  auto logs = [&](const std::string& id) { long long sz = 0; return f.logs(Client{}, id, 0, 100, &sz); };
  CHECK(wait_for([&] { return logs(q) == "up\n" && logs(s) == "up\n"; }));
  f.cancel(Client{}, q);
  CHECK(wait_for([&] { return f.get(Client{}, q).get("state").str() == "cancelled"; }, 3));          // 0.3 s grace, then KILL
  f.cancel(Client{}, s);                                                                                // after q, so a slow host cannot eat s's grace
  usleep(500 * 1000);
  if (f.get(Client{}, s).get("state").str() != "running") fprintf(stderr, "s: %s\n", f.get(Client{}, s).dump().c_str());
  CHECK_EQ(f.get(Client{}, s).get("state").str(), std::string("running"));                             // the node's 4 s grace still runs
  CHECK(wait_for([&] { return f.get(Client{}, s).get("state").str() == "cancelled"; }, 10));
  f.shutdown();
}

TEST(the_unix_socket_names_the_peer_needs_no_token_and_tcp_keeps_its_token) {
  TmpDir td;
  traversable(td);
  std::string tokfile = td.path + "/shared";
  { std::ofstream(tokfile) << "throwaway-" << getpid() << "-token\n"; }
  chmod(tokfile.c_str(), 0600);
  Auth auth("", tokfile);
  Farm f(make_cfg(td.path + "/s", as_user()));
  f.set_auth_open(false);
  f.start_loop();
  auto handler = [&](const Request& rq) { return handle_request(f, auth, rq); };
  HttpServer tcp(handler), us(handler);
  std::string err;
  CHECK(tcp.listen_tcp("127.0.0.1:0", &err));
  struct ShortDir { std::string p; ShortDir() { char tmpl[] = "/tmp/fdsXXXXXX"; p = mkdtemp(tmpl) ? tmpl : ""; } ~ShortDir() { rmrf(p); } } sd;   // sun_path is short
  std::string sock = sd.p + "/farmd.sock";
  CHECK(us.listen_unix(sock, &err)); if (!err.empty()) fprintf(stderr, "listen_unix: %s\n", err.c_str());
  tcp.start(); us.start();
  struct stat st;
  CHECK_EQ(stat(sock.c_str(), &st), 0);
  CHECK_EQ(static_cast<int>(st.st_mode & 07777), 0600);
  CHECK_EQ(st.st_uid, geteuid());
  FarmClient t("http://127.0.0.1:" + std::to_string(tcp.port()), "", 5), u("unix:" + sock, "", 5);
  CHECK_EQ(t.status().status, 401);                                        // TCP: no token, no service
  CHECK_EQ(u.status().status, 200);                                        // unix: the socket's permissions are the credential
  Reply r = u.submit(Json(Json::Obj{{"kind", Json("echo")}, {"args", J("[\"hi\"]")}}));
  CHECK(r.ok());
  // the owner is the kernel-reported peer, e.g. "unix:alice", not anything the client said
  struct passwd* pw = getpwuid(getuid());
  Client me = f.unix_client(getuid());
  CHECK_EQ(me.name, std::string("unix:") + (pw ? pw->pw_name : std::to_string(getuid())));
  CHECK_EQ(f.get(me, r.body.get("id").str()).get("kind").str(), std::string("echo"));
  Client stranger = f.unix_client(getuid() == 4242 ? 4243 : 4242);       // some other uid: its own name, no admin
  CHECK(!stranger.admin());
  CHECK(expect_error([&] { f.get(stranger, r.body.get("id").str()); }).status == 404);   // cannot see another user's task
  // a made-up header cannot turn a TCP request into a unix peer
  Reply spoof = t.call("GET", "/v1/status", "", {{"X-Unix-Peer", "0"}});
  CHECK_EQ(spoof.status, 401);
  tcp.stop(); us.stop();
  CHECK_EQ(stat(sock.c_str(), &st), -1);                                   // the socket file is removed on stop
  f.shutdown();
  // a group-restricted socket: 0660 owned by the run user, group set
  HttpServer g2(handler);
  struct group* gr = getgrgid(getgid());
  if (gr) {
    CHECK(g2.listen_unix(sd.p + "/g.sock", &err, 0660, gr->gr_name));
    CHECK_EQ(stat((sd.p + "/g.sock").c_str(), &st), 0);
    CHECK_EQ(static_cast<int>(st.st_mode & 07777), 0660);
    CHECK_EQ(st.st_gid, getgid());
    g2.stop();
  }
  HttpServer g3(handler);
  CHECK(!g3.listen_unix(sd.p + "/x.sock", &err, 0666));
  CHECK(!g3.listen_unix(sd.p + "/x.sock", &err, 0660, ""));
}

TEST(the_attach_library_streams_chunks_and_returns_the_final_task) {
  TmpDir td;
  traversable(td);
  Farm f(make_cfg(td.path + "/s", as_user()));
  Auth auth("", "");
  f.set_auth_open(true);
  f.start_loop();
  HttpServer srv([&](const Request& rq) { return handle_request(f, auth, rq); });
  std::string err;
  CHECK(srv.listen_tcp("127.0.0.1:0", &err));
  srv.start();
  FarmClient c("http://127.0.0.1:" + std::to_string(srv.port()), "", 5);
  std::string id = c.submit(Json(Json::Obj{{"kind", Json("sh")}, {"args", J("[\"echo one; sleep 0.5; echo two; exit 3\"]")}})).body.get("id").str();
  std::string got;
  int chunks = 0;
  AttachOptions o;
  o.detach_key = 0; o.handle_signals = false;
  o.on_log = [&](const std::string& s) { got += s; ++chunks; };
  AttachResult r = attach_task(c, id, o);
  CHECK(r.outcome == AttachResult::Finished);
  CHECK_EQ(got, std::string("one\ntwo\n"));
  CHECK(chunks >= 2);                                                      // streamed, not one blob at the end
  CHECK_EQ(r.task.get("state").str(), std::string("failed"));
  CHECK_EQ(r.task.get("exit_code").as_int(), 3LL);
  got.clear();
  AttachResult again = attach_task(c, id, o);                              // reattach: the whole persisted log again
  CHECK_EQ(got, std::string("one\ntwo\n"));
  CHECK(again.outcome == AttachResult::Finished);
  AttachResult missing = attach_task(c, "nosuchid", o);
  CHECK(missing.outcome == AttachResult::Error);
  CHECK_EQ(missing.reply.status, 404);
  srv.stop();
  f.shutdown();
}

TEST(kinds_dir_merges_files_and_refuses_unsafe_or_duplicate_ones_and_the_shipped_kinds_load) {
  TmpDir td;
  std::string dir = td.path + "/kinds.d";
  mkdir(dir.c_str(), 0755);
  auto put = [&](const std::string& n, const std::string& body, int mode = 0644) { std::string p = dir + "/" + n; { std::ofstream(p) << body; } chmod(p.c_str(), static_cast<mode_t>(mode)); };
  put("a.json", "{\"kinds\":{\"hello\":{\"argv\":[\"/bin/echo\"],\"verbs\":[\"hi\"]}}}");
  Json over = Json::object(); over["kinds_dir"] = dir;
  CHECK_EQ(load_error(over), std::string(""));
  Farm f(make_cfg(td.path + "/s", as_user(over)));
  f.start_loop();
  traversable(td);
  CHECK_EQ(f.submit(Client{}, Json(Json::Obj{{"kind", Json("hello")}, {"args", J("[\"hi\"]")}})).get("kind").str(), std::string("hello"));
  f.shutdown();
  // a name defined in two places, a kind file others can write, a directory others can write, and a root kind without constraints
  put("b.json", "{\"kinds\":{\"hello\":{\"argv\":[\"/bin/echo\"]}}}");
  CHECK(load_error(over).find("defined twice") != std::string::npos);
  unlink((dir + "/b.json").c_str());
  put("c.json", "{\"kinds\":{\"x\":{\"argv\":[\"/bin/echo\"]}}}", 0666);
  CHECK(load_error(over).find("not writable by group or others") != std::string::npos);
  unlink((dir + "/c.json").c_str());
  put("d.json", "{\"kinds\":{\"r\":{\"argv\":[\"/usr/bin/id\"],\"run_as\":\"root\"}}}");
  CHECK(load_error(over).find("needs verbs and arg_pattern") != std::string::npos);
  unlink((dir + "/d.json").c_str());
  chmod(dir.c_str(), 0777);
  CHECK(load_error(over).find("kinds_dir") != std::string::npos);
  chmod(dir.c_str(), 0755);
  // the kinds that ship with farmd load, and the root ones carry the constraints
  Json ship = Json::object(); ship["kinds_dir"] = "system/farmd-cpp/etc/kinds.d";
  struct stat st;
  if (stat("system/farmd-cpp/etc/kinds.d", &st) == 0 && st.st_uid == geteuid() && !(st.st_mode & (S_IWGRP | S_IWOTH))) {
    Json j = Json::object();
    j["state_dir"] = td.path + "/s2"; j["listen"] = "127.0.0.1:0"; j["kinds_dir"] = "system/farmd-cpp/etc/kinds.d";
    Config c;
    std::string err;
    CHECK(Config::from_json(j, {}, &c, &err));
    if (!err.empty()) fprintf(stderr, "shipped kinds: %s\n", err.c_str());
    for (const char* n : {"bazel", "dinst-install", "dinst-pkg"}) CHECK(c.kinds.count(n) == 1);
    CHECK(c.kinds["dinst-install"].run_as_root && c.kinds["dinst-pkg"].run_as_root && !c.kinds["bazel"].run_as_root);
    CHECK_EQ(c.kinds["dinst-install"].kill_grace, 60.0);
    // option injection: a value may not start with a dash, only the listed flags may
    std::regex re(c.kinds["dinst-install"].arg_pattern);
    CHECK(std::regex_match("--config", re) && std::regex_match("/etc/install.json", re) && std::regex_match("sda", re));
    fprintf(stderr, "shipped kinds checked\n");
    CHECK(!std::regex_match("--evil", re) && !std::regex_match("-x", re) && !std::regex_match("a b", re) && !std::regex_match("a;b", re));
    std::regex rp(c.kinds["dinst-pkg"].arg_pattern);
    CHECK(std::regex_match("--identity", rp) && std::regex_match("gzip", rp) && !std::regex_match("--force", rp) && !std::regex_match("-y", rp));
  }
}

TEST_MAIN()
