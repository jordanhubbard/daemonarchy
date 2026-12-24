// SPDX-License-Identifier: BSD-2-Clause
// Update protocol: version rules, bundle format and hardening, verification (pinned digest and ssh signature with throwaway
// keys), atomic install, rollback by the launcher, drain, pull from a directory, and push through the API.
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstring>

#include "api.hpp"
#include "sha256.hpp"
#include "testutil.hpp"
#include "update.hpp"
#include "version.hpp"

using namespace tu;
using namespace farmd;

namespace {
const char* kFarmd = "system/farmd-cpp/farmd";
const char* kLauncher = "system/farmd-cpp/etc/farmd-run";

Client admin() { return Client{}; }

std::string put(const std::string& path, const std::string& data, mode_t mode = 0644) {
  { std::ofstream f(path, std::ios::binary); f << data; }
  chmod(path.c_str(), mode);
  return path;
}

std::string link_target(const std::string& p) {
  char buf[256];
  ssize_t n = readlink(p.c_str(), buf, sizeof buf - 1);
  if (n <= 0) return "";
  buf[n] = 0;
  std::string s = buf;
  return s.substr(s.rfind('/') + 1);
}

// A bundle holding the real farmd (so its self-test is real) announced as VERSION.
std::string real_bundle(const std::string& dir, const std::string& version) {
  std::string out = dir + "/farmd-" + version + ".tar";
  write_bundle(out, {{"VERSION", version + "\n", false}, {"farmd", slurp(kFarmd), true}});
  return out;
}

std::string raw_tar_member(const std::string& name, char type, const std::string& data = "") {
  std::string h(512, '\0');
  memcpy(&h[0], name.data(), name.size());
  snprintf(&h[100], 8, "%07o", 0644);
  snprintf(&h[124], 12, "%011llo", static_cast<unsigned long long>(data.size()));
  memset(&h[148], ' ', 8);
  h[156] = type;
  memcpy(&h[257], "ustar", 5);
  unsigned sum = 0;
  for (char c : h) sum += static_cast<unsigned char>(c);
  snprintf(&h[148], 8, "%06o", sum);
  h[154] = 0; h[155] = ' ';
  std::string out = h + data;
  out.append((512 - data.size() % 512) % 512, '\0');
  return out;
}

std::string slurp_cmd(const std::string& cmd) {
  FILE* p = popen(cmd.c_str(), "r");
  std::string o;
  char b[512];
  size_t n;
  while ((n = fread(b, 1, sizeof b, p)) > 0) o.append(b, n);
  pclose(p);
  return o;
}

UpdateConfig cfg_for(const std::string& root) {
  UpdateConfig c;
  c.install_root = root;
  return c;
}

bool have_ssh_keygen() { return system("ssh-keygen -? >/dev/null 2>&1; [ $? -ne 127 ]") == 0; }
}  // namespace

TEST(versions_and_pins) {
  CHECK(version_newer("1.7.1", "1.7.0")); CHECK(version_newer("1.10.0", "1.9.9")); CHECK(!version_newer("1.7.0", "1.7.0")); CHECK(!version_newer("1.6.9", "1.7.0"));
  for (const char* bad : {"", "1..2", "a.b", "1.2.3-rc1", "../1", "1.2.3.4.5.6.7.8.9.0.1.2.3.4.5.6.7.8.9.0.1.2.3.4.5.6.7.8.9"}) {
    bool threw = false;
    try { parse_version(bad); } catch (const UpdateError&) { threw = true; }
    CHECK(threw);
  }
  TmpDir td;
  put(td.path + "/pins", "# comment\n" + std::string(64, 'A') + " 1.7.1  # trailing\nshort 1.7.2\n" + std::string(64, 'b') + " 1.7.3 extra\n");
  auto pins = load_pins(td.path + "/pins");
  CHECK_EQ(pins.size(), size_t(1));
  CHECK_EQ(pins[0].first, std::string("1.7.1")); CHECK_EQ(pins[0].second, std::string(64, 'a'));
}

TEST(bundle_roundtrip_and_hardening) {
  TmpDir td;
  write_bundle(td.path + "/b.tar", {{"VERSION", "2.0.0\n", false}, {"farmd", "#!/bin/sh\nexit 0\n", true}});
  extract_tar(td.path + "/b.tar", td.path + "/x");
  CHECK_EQ(slurp(td.path + "/x/VERSION"), std::string("2.0.0\n"));
  struct stat st;
  CHECK_EQ(stat((td.path + "/x/farmd").c_str(), &st), 0); CHECK((st.st_mode & 0111) != 0);
  int n = 0;
  for (std::string evil : {raw_tar_member("../escape", '0', "x"), raw_tar_member("/abs", '0', "x"), raw_tar_member("link", '2'), raw_tar_member("dev", '3'),
                           raw_tar_member("sub/file", '0', "x"), raw_tar_member("a..b/../c", '0', "x")}) {
    put(td.path + "/evil" + std::to_string(n) + ".tar", evil + std::string(1024, '\0'));
    bool threw = false;
    try { extract_tar(td.path + "/evil" + std::to_string(n) + ".tar", td.path + "/ex" + std::to_string(n)); } catch (const UpdateError&) { threw = true; }
    CHECK(threw);
    CHECK(access((td.path + "/escape").c_str(), F_OK) != 0);
    n++;
  }
  std::string corrupt = slurp(td.path + "/b.tar");
  corrupt[10] ^= 1;   // the header checksum no longer matches
  put(td.path + "/corrupt.tar", corrupt);
  bool threw = false;
  try { extract_tar(td.path + "/corrupt.tar", td.path + "/exc"); } catch (const UpdateError&) { threw = true; }
  CHECK(threw);
}

TEST(verification_pinned_digest_and_signature) {
  TmpDir td;
  std::string bundle = real_bundle(td.path, "3.0.0");
  UpdateConfig none;
  CHECK_EQ(verify_bundle(bundle, "3.0.0", "", none), std::string("unverified"));
  bool ok = false;
  std::string digest = sha256_file_hex(bundle, &ok);
  UpdateConfig pin;
  pin.pinned_digests = put(td.path + "/pins", digest + " 3.0.0\n");
  CHECK_EQ(verify_bundle(bundle, "3.0.0", "", pin), std::string("verified"));
  bool threw = false;
  try { verify_bundle(bundle, "3.0.1", "", pin); } catch (const UpdateError&) { threw = true; }   // pinned for another version
  CHECK(threw);
  put(td.path + "/pins2", std::string(64, '0') + " 3.0.0\n");
  UpdateConfig wrong;
  wrong.pinned_digests = td.path + "/pins2";
  threw = false;
  try { verify_bundle(bundle, "3.0.0", "", wrong); } catch (const UpdateError&) { threw = true; }
  CHECK(threw);
  if (!have_ssh_keygen()) return;
  // Throwaway key in the temp dir; only the PUBLIC half is given to the verifier.
  std::string k = td.path + "/key";
  CHECK_EQ(system(("ssh-keygen -q -t ed25519 -N '' -C test -f " + k + " >/dev/null 2>&1").c_str()), 0);
  put(td.path + "/allowed", "farmd-release " + slurp(k + ".pub"));
  unlink((bundle + ".sig").c_str());   // ssh-keygen -Y sign prompts before overwriting an existing .sig
  CHECK_EQ(system(("ssh-keygen -q -Y sign -f " + k + " -n farmd-update@daemonarchy " + bundle + " >/dev/null 2>&1").c_str()), 0);
  UpdateConfig sig;
  sig.allowed_signers = td.path + "/allowed";
  CHECK_EQ(verify_bundle(bundle, "3.0.0", bundle + ".sig", sig), std::string("verified"));
  threw = false;
  try { verify_bundle(bundle, "3.0.0", "", sig); } catch (const UpdateError&) { threw = true; }   // signature missing
  CHECK(threw);
  std::string tampered = slurp(bundle);
  tampered[600] ^= 1;
  put(td.path + "/t.tar", tampered);
  put(td.path + "/t.tar.sig", slurp(bundle + ".sig"));
  threw = false;
  try { verify_bundle(td.path + "/t.tar", "3.0.0", td.path + "/t.tar.sig", sig); } catch (const UpdateError&) { threw = true; }
  CHECK(threw);
}

TEST(reported_version_comes_from_the_release_not_only_the_build) {
  TmpDir td;
  auto ver = [&](const std::string& bin) { return slurp_cmd(bin + " version 2>&1"); };
  mkdir((td.path + "/bin").c_str(), 0755);
  CHECK_EQ(system((std::string("cp ") + kFarmd + " " + td.path + "/bin/farmd").c_str()), 0);
  std::string built_in = ver(td.path + "/bin/farmd");
  CHECK_EQ(built_in, std::string(kVersion) + "\n");           // no VERSION beside it: the build's own version
  put(td.path + "/bin/VERSION", "9.8.7\n");
  CHECK_EQ(ver(td.path + "/bin/farmd"), std::string("9.8.7\n"));   // a deploy directory with a VERSION reports it
  // install_root/current/VERSION (an installed update) wins over the one beside the executable
  mkdir((td.path + "/root").c_str(), 0755);
  mkdir((td.path + "/root/current").c_str(), 0755);
  put(td.path + "/root/current/VERSION", "9.9.9\n");
  CHECK_EQ(running_version(td.path + "/root"), std::string("9.9.9"));
  CHECK_EQ(running_version(""), std::string(kVersion));          // this test binary has no VERSION beside it
}

TEST(bundle_check_runs_the_updaters_checks_without_installing) {
  TmpDir td;
  std::string bundle = real_bundle(td.path, "3.1.0");
  bool ok = false;
  std::string digest = sha256_file_hex(bundle, &ok);
  std::string run = std::string(kFarmd) + " bundle-check " + bundle;
  CHECK_EQ(system((run + " >" + td.path + "/out 2>&1").c_str()), 0);
  CHECK(slurp(td.path + "/out").find("bundle ok: version 3.1.0, unverified, farmd selftest passed") != std::string::npos);
  put(td.path + "/pins", digest + " 3.1.0\n");
  CHECK_EQ(system((run + " --version 3.1.0 --pins " + td.path + "/pins >" + td.path + "/out 2>&1").c_str()), 0);
  CHECK(slurp(td.path + "/out").find("3.1.0, verified") != std::string::npos);
  put(td.path + "/pins2", std::string(64, '0') + " 3.1.0\n");
  CHECK(system((run + " --pins " + td.path + "/pins2 >" + td.path + "/out 2>&1").c_str()) != 0);   // digest not pinned
  CHECK(system((run + " --version 3.2.0 >" + td.path + "/out 2>&1").c_str()) != 0);                 // announced version differs
  // a bundle whose farmd fails its own selftest is refused
  std::string bad = td.path + "/bad.tar";
  write_bundle(bad, {{"VERSION", "3.3.0\n", false}, {"farmd", "#!/bin/sh\nexit 1\n", true}});
  CHECK(system((std::string(kFarmd) + " bundle-check " + bad + " >" + td.path + "/out 2>&1").c_str()) != 0);
  CHECK(slurp(td.path + "/out").find("self-test") != std::string::npos);
}

TEST(install_switches_atomically_keeps_previous_and_prunes) {
  TmpDir td;
  UpdateConfig c = cfg_for(td.path + "/root");
  c.keep = 2;
  CHECK_EQ(install_release(c, real_bundle(td.path, "4.0.0"), "4.0.0"), std::string(""));
  CHECK_EQ(link_target(td.path + "/root/current"), std::string("4.0.0"));
  UpdateState st = read_state(td.path + "/root");
  CHECK_EQ(st.pending, std::string("4.0.0"));
  mark_healthy(td.path + "/root");
  CHECK_EQ(read_state(td.path + "/root").pending, std::string(""));
  CHECK_EQ(install_release(c, real_bundle(td.path, "4.0.1"), "4.0.1"), std::string("4.0.0"));
  CHECK_EQ(read_state(td.path + "/root").previous, std::string("4.0.0"));
  install_release(c, real_bundle(td.path, "4.0.2"), "4.0.2");
  CHECK_EQ(link_target(td.path + "/root/current"), std::string("4.0.2"));
  CHECK(access((td.path + "/root/releases/4.0.1").c_str(), F_OK) == 0);   // previous kept
  CHECK(access((td.path + "/root/releases/4.0.0").c_str(), F_OK) != 0);   // pruned beyond keep
  // announced version must match the bundle's own VERSION; a failed self-test leaves current alone
  bool threw = false;
  try { install_release(c, real_bundle(td.path, "4.0.3"), "4.0.4"); } catch (const UpdateError&) { threw = true; }
  CHECK(threw);
  write_bundle(td.path + "/broken.tar", {{"VERSION", "4.0.5\n", false}, {"farmd", "#!/bin/sh\nexit 1\n", true}});
  threw = false;
  try { install_release(c, td.path + "/broken.tar", "4.0.5"); } catch (const UpdateError&) { threw = true; }
  CHECK(threw);
  CHECK_EQ(link_target(td.path + "/root/current"), std::string("4.0.2"));
  CHECK(access((td.path + "/root/releases/4.0.5.new").c_str(), F_OK) != 0);
}

TEST(launcher_rolls_back_a_version_that_never_becomes_healthy) {
  TmpDir td;
  std::string root = td.path + "/root";
  mkdir(root.c_str(), 0755); mkdir((root + "/releases").c_str(), 0755);
  for (const char* v : {"1.0.0", "1.0.1"}) { mkdir((root + "/releases/" + v).c_str(), 0755); }
  put(root + "/releases/1.0.0/farmd", "#!/bin/sh\necho good > \"" + td.path + "/ran\"\nexit 0\n", 0755);
  put(root + "/releases/1.0.1/farmd", "#!/bin/sh\necho bad >> \"" + td.path + "/ran\"\nexit 1\n", 0755);
  CHECK_EQ(symlink("releases/1.0.1", (root + "/current").c_str()), 0);
  put(root + "/update-state", "pending=1.0.1\nprevious=1.0.0\nattempts=0\nfailed=\nrolled_back=\n");
  auto run = [&] { return system(("sh " + std::string(kLauncher) + " " + root + " /nonexistent.json >/dev/null 2>&1").c_str()); };
  CHECK(run() != 0); CHECK_EQ(read_state(root).attempts, 1);
  CHECK(run() != 0); CHECK_EQ(read_state(root).attempts, 2);
  CHECK_EQ(link_target(root + "/current"), std::string("1.0.1"));
  CHECK_EQ(run(), 0);   // third start: attempts >= 2, rolls back, runs 1.0.0
  CHECK_EQ(link_target(root + "/current"), std::string("1.0.0"));
  UpdateState st = read_state(root);
  CHECK_EQ(st.pending, std::string("")); CHECK_EQ(st.rolled_back, std::string("1.0.1"));
  CHECK_EQ(st.failed.size(), size_t(1)); CHECK_EQ(st.failed[0], std::string("1.0.1"));
  // an old-style service file passes the binary itself as ROOT
  put(td.path + "/oldbin", "#!/bin/sh\nexit 0\n", 0755);
  CHECK_EQ(system(("sh " + std::string(kLauncher) + " " + td.path + "/oldbin /x.json >/dev/null 2>&1").c_str()), 0);
}

TEST(push_through_the_api_installs_drains_and_refuses_downgrades) {
  TmpDir td;
  UtilVar u;
  Farm farm(make_cfg(td.path + "/state"), u.fn());
  Updater up(cfg_for(td.path + "/root"), &farm, "1.7.0");
  farm.set_updater(&up);
  Auth auth("", "");
  farm.set_auth_open(true);
  auto call = [&](const std::string& m, const std::string& path, const std::string& body = "", const std::string& ver = "") {
    Request rq; rq.method = m; rq.path = path; rq.body = body;
    if (!ver.empty()) rq.headers["x-farmd-version"] = ver;
    return handle_request(farm, auth, rq);
  };
  CHECK(J(call("GET", "/v1/update").body).get("enabled").as_bool());
  CHECK_EQ(J(call("GET", "/v1/update").body).get("verification").str(), std::string("none"));
  Response down = call("POST", "/v1/update/push", slurp(real_bundle(td.path, "1.6.0")), "1.6.0");
  CHECK_EQ(down.status, 422); CHECK_EQ(J(down.body).get("result").str(), std::string("error"));
  CHECK(!up.restart_requested());
  // a running task delays the install and drains the node
  std::string id = farm.submit(admin(), J(R"({"kind":"sleep","args":["30"]})")).get("id").str();
  CHECK(wait_for([&] { return farm.get(admin(), id).get("state").str() == "running"; }));
  Response held = call("POST", "/v1/update/push", slurp(real_bundle(td.path, "1.8.0")), "1.8.0");
  CHECK_EQ(held.status, 200); CHECK_EQ(J(held.body).get("result").str(), std::string("draining"));
  CHECK(farm.status().get("draining").as_bool());
  CHECK(!up.restart_requested());
  farm.cancel(admin(), id);
  CHECK(wait_for([&] { return farm.get(admin(), id).get("state").str() == "cancelled"; }));
  up.tick();   // idle now: installs
  CHECK(up.restart_requested());
  CHECK_EQ(link_target(td.path + "/root/current"), std::string("1.8.0"));
  CHECK_EQ(J(call("GET", "/v1/update").body).get("last").get("result").str(), std::string("installed; restarting"));
}

TEST(apply_now_installs_with_a_task_running_and_the_restart_keeps_it) {
  TmpDir td;
  UtilVar u;
  Json over = Json::object(); over["shutdown_tasks"] = "keep";
  Farm farm(make_cfg(td.path + "/state", over), u.fn());
  Updater up(cfg_for(td.path + "/root"), &farm, "1.7.0");
  farm.set_updater(&up);
  Auth auth("", "");
  farm.set_auth_open(true);
  auto call = [&](const std::string& body, const std::string& ver, bool now) {
    Request rq; rq.method = "POST"; rq.path = "/v1/update/push"; rq.body = body;
    rq.headers["x-farmd-version"] = ver;
    if (now) rq.headers["x-farmd-apply"] = "now";
    return handle_request(farm, auth, rq);
  };
  std::string id = farm.submit(admin(), J(R"({"kind":"sleep","args":["30"]})")).get("id").str();
  CHECK(wait_for([&] { return farm.get(admin(), id).get("state").str() == "running"; }));
  Response r = call(slurp(real_bundle(td.path, "1.8.0")), "1.8.0", true);
  CHECK_MSG(r.status == 200, r.body);
  CHECK_EQ(J(r.body).get("result").str(), std::string("installed; restarting (tasks keep running)"));
  CHECK(up.restart_requested());
  CHECK_EQ(link_target(td.path + "/root/current"), std::string("1.8.0"));
  CHECK_EQ(farm.get(admin(), id).get("state").str(), std::string("running"));   // the install did not touch the task
  CHECK_EQ(up.installs_.load(), 1LL); CHECK_EQ(up.installs_now_.load(), 1LL);
  farm.cancel(admin(), id);
}

TEST(apply_now_is_refused_when_a_restart_would_stop_the_tasks) {
  TmpDir td;
  UtilVar u;
  Json over = Json::object(); over["shutdown_tasks"] = "stop";
  Farm farm(make_cfg(td.path + "/state", over), u.fn());
  Updater up(cfg_for(td.path + "/root"), &farm, "1.7.0");
  farm.set_updater(&up);
  Auth auth("", "");
  farm.set_auth_open(true);
  Request rq; rq.method = "POST"; rq.path = "/v1/update/push"; rq.body = slurp(real_bundle(td.path, "1.8.0"));
  rq.headers["x-farmd-version"] = "1.8.0"; rq.headers["x-farmd-apply"] = "now";
  Response r = handle_request(farm, auth, rq);
  CHECK_EQ(r.status, 422);
  CHECK(J(r.body).get("error").str().find("shutdown_tasks=keep") != std::string::npos);
  CHECK(!up.restart_requested());
}

TEST(pull_from_a_directory_and_failed_versions_are_not_retried) {
  TmpDir td;
  UtilVar u;
  Farm farm(make_cfg(td.path + "/state"), u.fn());
  std::string dir = td.path + "/dist";
  mkdir(dir.c_str(), 0755);
  UpdateConfig c = cfg_for(td.path + "/root");
  c.url = dir;
  Updater up(c, &farm, "1.7.0");
  put(dir + "/latest.json", R"({"version":"1.7.0"})");
  CHECK_EQ(up.check_now().get("result").str(), std::string("up to date"));
  put(dir + "/latest.json", R"({"version":"1.7.5"})");
  write_bundle(dir + "/farmd-1.7.5.tar", {{"VERSION", "1.7.5\n", false}, {"farmd", "#!/bin/sh\nexit 1\n", true}});   // fails its self-test
  Json r = up.check_now();
  CHECK_EQ(r.get("result").str(), std::string("install failed"));
  CHECK(!up.restart_requested());
  CHECK_EQ(read_state(td.path + "/root").failed.size(), size_t(1));
  CHECK_EQ(up.check_now().get("result").str(), std::string("version previously failed"));
  put(dir + "/latest.json", R"({"version":"1.7.6"})");
  put(dir + "/farmd-1.7.6.tar", slurp(real_bundle(td.path, "1.7.6")));
  CHECK_EQ(up.check_now().get("result").str(), std::string("installed; restarting"));
  CHECK(up.restart_requested());
  CHECK_EQ(link_target(td.path + "/root/current"), std::string("1.7.6"));
}

TEST(updates_disabled_without_an_install_root) {
  TmpDir td;
  UtilVar u;
  Farm farm(make_cfg(td.path + "/state"), u.fn());
  Updater up(UpdateConfig{}, &farm, "1.7.0");
  CHECK(!up.enabled());
  CHECK_EQ(up.push("x", "9.9.9", "").get("result").str(), std::string("error"));
}

TEST_MAIN()
