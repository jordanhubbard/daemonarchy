// SPDX-License-Identifier: BSD-2-Clause
// fleet deploy, tune, rc-install and the service unit against a fake ssh: the remote commands run here, in a temporary home.
#include "fleet_ops.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {

// ssh invocation whose "remote" is this host with HOME set to a temporary directory. $1 is the remote command, as with ssh.
std::vector<std::string> fake_ssh(const std::string& home) {
  return {"sh", "-c", "HOME=" + home + "; export HOME; case \"$1\" in *'sudo -n true'*|*'doas -n true'*) exit 1;; esac; exec sh -c \"$1\"", "fakessh"};
}

void write_file(const std::string& p, const std::string& body) { std::ofstream(p, std::ios::binary) << body; }

struct Bin {
  TmpDir td;
  Bin(bool version) {
    write_file(td.path + "/farmd", "#!/bin/sh\necho farmd\n");
    write_file(td.path + "/farmctl", "#!/bin/sh\necho farmctl\n");
    if (version) write_file(td.path + "/VERSION", "9.9.9\n");
  }
};

bool executable(const std::string& p) { return access(p.c_str(), X_OK) == 0; }

}  // namespace

TEST(run_argv_passes_arguments_without_a_shell_and_feeds_stdin) {
  Proc p = run_argv({"printf", "%s|", "a b", "c'd", "$HOME;x"});
  CHECK_EQ(p.code, 0);
  CHECK_EQ(p.out, std::string("a b|c'd|$HOME;x|"));
  Proc c = run_argv({"cat"}, std::string(300000, 'x'));   // larger than a pipe buffer: no deadlock
  CHECK_EQ(c.out.size(), 300000u);
  CHECK_EQ(run_argv({"sh", "-c", "echo e >&2; exit 3"}).code, 3);
  CHECK_EQ(run_argv({"/nonexistent/prog"}).code, 127);
  CHECK_EQ(run_argv({"sleep", "30"}, "", 1).code, 124);
}

TEST(make_tar_is_read_back_by_tar) {
  TmpDir td;
  std::string body(1000, 'z');
  write_file(td.path + "/a.tar", make_tar({{"farmd", body}, {"VERSION", "1\n"}}));
  Proc l = run_argv({"tar", "tf", td.path + "/a.tar"});
  CHECK_EQ(l.out, std::string("farmd\nVERSION\n"));
  CHECK_EQ(run_argv({"tar", "xOf", td.path + "/a.tar", "farmd"}).out, body);
}

TEST(deploy_install_only_lays_down_binaries_version_launcher_and_config) {
  Bin b(true);
  TmpDir home;
  DeployOptions o;
  o.node = "w-test"; o.maxrun = 6; o.bindir = b.td.path; o.install_only = true;
  std::string out, err;
  CHECK_EQ(fleet_deploy(o, fake_ssh(home.path), &out, &err), 0);
  CHECK_MSG(out == "installed (not started)\n", err);
  std::string bd = home.path + "/farmd/bin";
  for (const char* n : {"farmd", "farmctl", "farmd-run", "VERSION"}) CHECK_MSG(access((bd + "/" + n).c_str(), F_OK) == 0, n);
  CHECK(executable(bd + "/farmd"));   // chmod 755 on everything laid down
  CHECK_EQ(slurp(bd + "/VERSION"), std::string("9.9.9\n"));
  Json cfg = J(slurp(home.path + "/farmd/etc/farmd.json"));
  CHECK_EQ(cfg.get("node").str(), std::string("w-test"));
  CHECK_EQ(cfg.get("max_running").as_int(), 6);
  CHECK_EQ(cfg.get("listen").str(), std::string("0.0.0.0:7391"));   // a worker answers on the LAN directly
  CHECK(cfg.get("state_dir").str().rfind(home.path, 0) == 0);   // @HOME@ became the worker's home
  CHECK(access((home.path + "/farmd/state").c_str(), F_OK) == 0);
}

TEST(deploy_without_a_version_file_ships_none_and_a_missing_binary_is_refused) {
  Bin b(false);
  TmpDir home;
  DeployOptions o;
  o.node = "n"; o.maxrun = 1; o.bindir = b.td.path; o.install_only = true;
  std::string out, err;
  CHECK_EQ(fleet_deploy(o, fake_ssh(home.path), &out, &err), 0);
  CHECK(access((home.path + "/farmd/bin/VERSION").c_str(), F_OK) != 0);
  unlink((b.td.path + "/farmctl").c_str());
  std::string out2, err2;
  CHECK_EQ(fleet_deploy(o, fake_ssh(home.path), &out2, &err2), 1);
  CHECK(err2.find("has no farmctl") != std::string::npos);
}

TEST(deploy_stops_with_the_remote_error) {
  Bin b(false);
  DeployOptions o;
  o.node = "n"; o.maxrun = 1; o.bindir = b.td.path; o.install_only = true;
  std::string out, err;
  CHECK_EQ(fleet_deploy(o, {"sh", "-c", "echo no route >&2; exit 255", "x"}, &out, &err), 1);
  CHECK(err.find("installing the binaries failed (exit 255): no route") != std::string::npos);
}

TEST(tune_patch_and_nested_keys) {
  TuneOptions t;
  t.per_cpu = 2.5; t.metrics = "cpu,mem"; t.have_start_settle = true; t.start_settle = 0.5; t.mesh_src_dir = "/x/shards";
  Json p = tune_patch(t, 8);
  CHECK_EQ(p.get("max_running").as_int(), 20);
  CHECK_EQ(p.get("metrics").arr().size(), 2u);
  CHECK_EQ(p.get("mesh.src_dir").str(), std::string("/x/shards"));
  t.max_running = 3;
  CHECK_EQ(tune_patch(t, 8).get("max_running").as_int(), 3);   // an explicit --max-running wins
  TuneOptions mem;
  mem.max_mem_mib = 6144;
  CHECK_EQ(tune_patch(mem, 2).get("limits.mem_bytes").as_int(), 6LL << 30);   // the per-worker ceiling for one task's memory
  CHECK(!tune_patch(TuneOptions(), 2).has("limits.mem_bytes"));                   // not given: the worker's own config stays
  Json lim = J(R"({"limits":{"mem_bytes":4294967296,"wall_seconds":28800}})");
  apply_patch(&lim, tune_patch(mem, 2));
  CHECK_EQ(lim.get("limits").get("mem_bytes").as_int(), 6LL << 30);
  CHECK_EQ(lim.get("limits").get("wall_seconds").as_int(), 28800);               // its siblings are kept
  TuneOptions tiny;
  tiny.per_cpu = 0.1;
  CHECK_EQ(tune_patch(tiny, 2).get("max_running").as_int(), 1);   // never below one
  Json cfg = J(R"({"max_running":4,"mesh":{"peers":["a"]},"keep":true})");
  apply_patch(&cfg, p);
  CHECK_EQ(cfg.get("mesh").get("src_dir").str(), std::string("/x/shards"));
  CHECK_EQ(cfg.get("mesh").get("peers").arr().size(), 1u);   // the rest of mesh survives
  CHECK(cfg.get("keep").as_bool());
  Json blank = Json::object();
  apply_patch(&blank, J(R"({"a.b.c":1})"));
  CHECK_EQ(blank.get("a").get("b").get("c").as_int(), 1);
}

TEST(tune_edits_the_deployed_config_in_place) {
  Bin b(false);
  TmpDir home;
  DeployOptions d;
  d.node = "w1"; d.maxrun = 2; d.bindir = b.td.path; d.install_only = true;
  std::string out, err;
  CHECK_EQ(fleet_deploy(d, fake_ssh(home.path), &out, &err), 0);
  TuneOptions t;
  t.node = "w1"; t.per_cpu = 2; t.mesh_src_dir = "/srv/shards"; t.no_restart = true;
  out.clear(); err.clear();
  CHECK_MSG(fleet_tune(t, fake_ssh(home.path), &out, &err) == 0, err);
  CHECK_MSG(out.rfind("w1: {", 0) == 0, "[" + out + "] [" + err + "]");
  Json cfg = J(slurp(home.path + "/farmd/etc/farmd.json"));
  CHECK(cfg.get("max_running").as_int() >= 2);
  CHECK_EQ(cfg.get("mesh").get("src_dir").str(), std::string("/srv/shards"));
  CHECK_EQ(cfg.get("node").str(), std::string("w1"));          // everything else kept
  CHECK_EQ(cfg.get("shutdown_tasks").str(), std::string("keep"));
  CHECK(access((home.path + "/farmd/etc/farmd.json.new").c_str(), F_OK) != 0);
  TuneOptions none;
  none.node = "w1";
  std::string o2, e2;
  CHECK_EQ(fleet_tune(none, fake_ssh(home.path), &o2, &e2), 1);
  CHECK(e2.find("nothing to change") != std::string::npos);
}

TEST(rc_install_stops_where_sudo_needs_a_password) {
  TmpDir home;
  std::string out, err;
  CHECK_EQ(fleet_rc_install("", fake_ssh(home.path), &out, &err), 1);
  CHECK(err.find("passwordless sudo or doas is not available") != std::string::npos);
}

TEST(service_unit_text) {
  CHECK_EQ(unit_quote("a\"b\\c%d"), std::string("\"a\\\"b\\\\c%%d\""));
  std::string line = unit_exec_line("/h/bin/farmctl", "/h/fleet.json", "/h/farm.json", "10.0.0.5:8099", "28391", "sparky", {"--note", "a=b c"});
  CHECK(unit_exec_line("/h/bin/farmctl", "/h/fleet.json", "/h/farm.json", "10.0.0.5:8099", "", "sparky", {}).find("--tunnel-base") == std::string::npos);   // direct addressing is the default
  std::string u = unit_render(line, "/h");
  CHECK(u.find("ExecStart=/h/bin/farmctl fleet monitor --registry \"/h/fleet.json\" --farm-config \"/h/farm.json\" --listen 10.0.0.5:8099 --supervise --tunnel-base 28391 --mdns") != std::string::npos);
  CHECK(u.find("--name \"sparky\" \"--note\" \"a=b c\"") != std::string::npos);
  CHECK(u.find("Restart=always") != std::string::npos);
  CHECK(u.find("--controls") == std::string::npos);   // the page is read-only
  // a new install is registry-only: no farm config needed
  std::string r = unit_exec_line("/h/bin/farmctl", "/h/fleet.json", "", "10.0.0.5:8099", "", "sparky", {});
  CHECK(r.find("fleet monitor --registry \"/h/fleet.json\" --listen") != std::string::npos);
  CHECK(r.find("--farm-config") == std::string::npos);
}

TEST(events_service_unit_follows_the_registry) {
  std::string line = unit_exec_line_events("/h/bin/farmd-fleet", "/h/.config/farmctl/fleet.json", "10.0.0.5:8099", "sparky", {"--allow-publish"});
  CHECK_EQ(line, "\"/h/bin/farmd-fleet\" --registry \"/h/.config/farmctl/fleet.json\" --listen 10.0.0.5:8099 --mdns --name \"sparky\" \"--allow-publish\"");
  std::string u = unit_render(line, "/h");
  CHECK(u.find("--controls") == std::string::npos);   // read-only unless the operator adds it
  CHECK(u.find("Restart=always") != std::string::npos);
  ServiceOptions o;
  std::string out, err;
  o.command = "install-events";
  CHECK_EQ(fleet_service(o, &out, &err), 2);
  o.farmctl = "/nonexistent/farmd-fleet";
  CHECK_EQ(fleet_service(o, &out, &err), 1);
}

TEST(service_install_refuses_bad_input) {
  ServiceOptions o;
  std::string out, err;
  o.command = "install";
  CHECK_EQ(fleet_service(o, &out, &err), 2);
  o.farmctl = "/nonexistent/farmctl";
  CHECK_EQ(fleet_service(o, &out, &err), 1);
  CHECK(err.find("is not an executable") != std::string::npos);
  o.command = "bogus";
  CHECK_EQ(fleet_service(o, &out, &err), 2);
}

TEST_MAIN()
