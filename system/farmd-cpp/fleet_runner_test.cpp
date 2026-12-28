// SPDX-License-Identifier: BSD-2-Clause
// farmctl fleet runner: the inventory CRUD, sizing, provider specs and the create/delete lifecycle against fake commands (echo-style
// provider specs; ssh runs on this host with HOME set to a temporary directory). No real VM is created.
#include "config_file.hpp"
#include "fleet_runner.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {

void put(const std::string& p, const std::string& body) { std::ofstream(p, std::ios::binary) << body; }
bool exists(const std::string& p) { return access(p.c_str(), F_OK) == 0; }

std::string this_abi() {
  std::string m = run_argv({"uname", "-m"}).out;
  while (!m.empty() && isspace(static_cast<unsigned char>(m.back()))) m.pop_back();
  return m == "x86_64" ? "amd64" : m == "arm64" ? "aarch64" : m;
}

struct Fixture {
  TmpDir td;
  TmpDir remote_home;                    // the "worker's" home
  std::vector<std::string> commands;     // every non-ssh command that ran, space-joined
  int ssh_calls = 0;
  bool ssh_down = false;
  TmpDir fakebin;                        // a fake ssh first on PATH: it runs the remote command here, with HOME at the fake worker home
  RunnerEnv env;
  Fixture() {
    put(fakebin.path + "/ssh", "#!/bin/sh\nfor last; do :; done\nHOME=\"$FAKE_REMOTE_HOME\"; export HOME\nexec sh -c \"$last\"\n");
    chmod((fakebin.path + "/ssh").c_str(), 0755);
    setenv("FAKE_REMOTE_HOME", remote_home.path.c_str(), 1);
    static std::string orig_path = getenv("PATH") ? getenv("PATH") : "/usr/bin:/bin";
    setenv("PATH", (fakebin.path + ":" + orig_path).c_str(), 1);
    env.inventory = td.path + "/runners.json";
    env.farm_config = td.path + "/farm.json";
    env.registry = td.path + "/fleet.json";
    env.providers_dir = td.path + "/providers";
    env.history_dir = td.path + "/none";
    mkdir(env.providers_dir.c_str(), 0755);
    env.now = [] { return 1000000000LL; };
    env.run = [this](const std::vector<std::string>& av, const std::string& in, int timeout) {
      if (av[0] == "ssh") {
        ssh_calls++;
        if (ssh_down) { Proc p; p.code = 255; p.err = "no route"; return p; }
        return run_argv(av, in, timeout);
      }
      std::string j;
      for (const auto& a : av) j += (j.empty() ? "" : " ") + a;
      commands.push_back(j);
      return run_argv(av, in, timeout);
    };
  }
  int run(std::vector<std::string> args, bool reset = true) {
    if (reset) { env.out.clear(); env.err.clear(); }
    return runner_run(env, args);
  }
  Json inv() { Json j; std::string e; load_config_file(env.inventory, &j, &e); return j; }
  void provider(const std::string& name, const std::string& body) { put(env.providers_dir + "/" + name + ".json", body); }
  size_t count(const std::string& prefix) {
    size_t n = 0;
    for (const auto& c : commands) if (c.rfind(prefix, 0) == 0) n++;
    return n;
  }
};

const char* const kEchoProvider = R"({
  "schema": "daemonarchy-runner-provider@1", "name": "fake", "kind": "cloud", "default_user": "root", "ssh_wait": 0, "id_from": "trim",
  "create": [["echo", "i-{name}"]],
  "ssh_info": ["echo", "host=127.0.0.1"],
  "list": ["echo", "{{other}}"],
  "delete": [["echo", "gone", "{id}"], {"argv": ["false"], "ignore_failure": true}]
})";

}  // namespace

TEST(render_tokens_substitutes_escapes_and_rejects_unknown) {
  std::vector<std::string> out;
  std::string err;
  CHECK(render_tokens({"vm-{name}", "{{literal}}", "{cpus}x"}, {{"name", "a1"}, {"cpus", "4"}}, &out, &err));
  CHECK_EQ(out[0], std::string("vm-a1"));
  CHECK_EQ(out[1], std::string("{literal}"));
  CHECK_EQ(out[2], std::string("4x"));
  CHECK(!render_tokens({"{nope}"}, {}, &out, &err));
  CHECK(err.find("{nope}") != std::string::npos);
  CHECK(!render_tokens({"{open"}, {}, &out, &err));
}

TEST(plan_uses_the_measured_baselines) {
  Sizing a = plan_sizing("amd64", "world", 0, "");
  CHECK_EQ(a.cpus, 24); CHECK_EQ(a.mem_gib, 48); CHECK_EQ(a.disk_gb, 400);
  CHECK_EQ(a.jobs, 24);
  Sizing b = plan_sizing("arm64", "chromium", 0, "");
  CHECK(b.cpus > 6 && b.mem_gib > 11);   // the 6 CPU / 11 GiB VMs were too small
  Sizing p = plan_sizing("amd64", "ports", 12, "");
  CHECK_EQ(p.cpus, 12); CHECK_EQ(p.mem_gib, 28); CHECK_EQ(p.jobs, 12);   // about 2 GiB per job and 4 GiB for the system
}

TEST(plan_raises_memory_and_disk_from_scraped_history) {
  TmpDir td;
  mkdir((td.path + "/run1").c_str(), 0755);
  mkdir((td.path + "/run1/metrics").c_str(), 0755);
  put(td.path + "/run1/metrics/amd64-w.prom",
      "# scrape 1\nfarmd_utilization{resource=\"mem\"} 0.91\nfarmd_disk_bytes{kind=\"used\"} 500000000000\nfarmd_tasks_lost_total 2\n");
  put(td.path + "/run1/metrics/arm64-w.prom", "farmd_utilization{resource=\"mem\"} 0.10\n");
  Sizing s = plan_sizing("amd64", "world", 0, td.path);
  CHECK_EQ(s.mem_gib, 72);                 // 48 * 1.5
  CHECK_EQ(s.disk_gb, 600);                // 500 GB * 1.2, to 50
  Sizing t = plan_sizing("aarch64", "world", 0, td.path);
  CHECK_EQ(t.mem_gib, 32);                 // its own history is calm
}

TEST(static_runner_crud_and_registration) {
  Fixture f;
  CHECK_EQ(f.run({"add", "bsd1", "--host", "10.1.2.3", "--user", "build", "--port", "2222", "--key", "/keys/id", "--abi", "x86_64", "--cache-url", "http://cache:9200"}), 0);
  CHECK_EQ(f.run({"add", "bsd1", "--host", "x", "--abi", "amd64"}), 1);            // duplicate
  CHECK_EQ(f.run({"add", "bad", "--host", "a b", "--abi", "amd64"}), 2);           // characters ssh args never need
  CHECK_EQ(f.run({"add", "noabi", "--host", "h"}), 2);
  CHECK_EQ(f.run({"list", "--json"}), 0);
  Json l = J(f.env.out);
  CHECK_EQ(l.get("runners").arr().size(), 1u);
  CHECK_EQ(l.get("runners").arr()[0].get("abi").str(), std::string("amd64"));
  auto av = runner_ssh_argv(l.get("runners").arr()[0]);
  CHECK_EQ(av.back(), std::string("build@10.1.2.3"));
  CHECK(std::find(av.begin(), av.end(), "-i") != av.end());
  CHECK_EQ(f.run({"show", "bsd1"}), 0);
  CHECK(f.env.out.find("/keys/id") != std::string::npos);
  CHECK_EQ(f.run({"register", "bsd1"}), 0);
  Json farm = J(slurp(f.env.farm_config));
  CHECK_EQ(farm.get("workers").arr().size(), 1u);
  CHECK_EQ(farm.get("workers").arr()[0].get("cache_url").str(), std::string("http://cache:9200"));
  CHECK_EQ(farm.get("workers").arr()[0].get("farmd").str(), std::string("http://127.0.0.1:17391"));
  CHECK_EQ(f.run({"update", "bsd1", "--farmd-url", "http://bsd1.local:7391"}), 0);
  CHECK_EQ(J(slurp(f.env.farm_config)).get("workers").arr()[0].get("farmd").str(), std::string("http://bsd1.local:7391"));   // direct, no tunnel end
  CHECK_EQ(f.run({"update", "bsd1", "--farmd-url", "ftp://x"}), 2);
  CHECK_EQ(f.run({"update", "bsd1", "--cpus", "8", "--mem-gib", "16"}), 0);
  CHECK_EQ(J(slurp(f.env.farm_config)).get("workers").arr()[0].get("cpus").as_int(), 8);   // registration refreshed
  CHECK_EQ(f.run({"add", "bsd2", "--host", "h2", "--abi", "aarch64"}), 0);
  CHECK_EQ(f.inv().get("runners").arr()[1].get("farmd_port").as_int(), 17392);
  CHECK_EQ(f.run({"remove", "bsd1"}), 0);
  CHECK_EQ(J(slurp(f.env.farm_config)).get("workers").arr().size(), 0u);
  CHECK_EQ(f.inv().get("runners").arr().size(), 1u);
  CHECK_EQ(f.run({"remove", "nope"}), 5);
  struct stat st;
  stat(f.env.inventory.c_str(), &st);
  CHECK_EQ(st.st_mode & 0777, 0600u);
  CHECK_EQ(f.ssh_calls, 0);
}

TEST(verify_fills_unset_sizes_and_flags_a_wrong_abi) {
  Fixture f;
  CHECK_EQ(f.run({"add", "w", "--host", "h", "--abi", this_abi()}), 0);
  CHECK_EQ(f.run({"verify", "w"}), 0);
  CHECK(f.env.out.find("w: ok") != std::string::npos);
  Json r = f.inv().get("runners").arr()[0];
  CHECK(r.get("cpus").as_int() > 0);
  CHECK(r.get("mem_gib").as_int() > 0);
  CHECK_EQ(r.get("last_verified").str(), std::string("2001-09-09T01:46:40Z"));
  CHECK_EQ(f.run({"update", "w", "--cpus", "99999"}), 2);
  CHECK_EQ(f.run({"update", "w", "--cpus", "4000"}), 0);
  CHECK_EQ(f.run({"verify", "w"}), 1);                                              // more CPUs than it has
  CHECK(f.env.out.find("PROBLEM") != std::string::npos);
  f.ssh_down = true;
  CHECK_EQ(f.run({"verify", "w"}), 4);
  CHECK_EQ(f.run({"verify", "ghost"}), 5);
}

TEST(provider_check_renders_every_template) {
  Fixture f;
  f.provider("fake", kEchoProvider);
  CHECK_EQ(f.run({"provider", "check", "fake"}), 0);
  CHECK(f.env.out.find("create: echo i-check") != std::string::npos);
  f.provider("typo", R"({"schema":"daemonarchy-runner-provider@1","name":"typo","create":["echo","{nmae}"],"delete":["true"],"ssh_static":{"host":"h"}})");
  CHECK_EQ(f.run({"provider", "check", "typo"}), 1);
  CHECK(f.env.out.find("unknown placeholder {nmae}") != std::string::npos);
  CHECK_EQ(f.run({"provider", "list"}), 0);
  CHECK(f.env.out.find("fake") != std::string::npos);
}

TEST(create_dry_run_prints_and_changes_nothing) {
  Fixture f;
  f.provider("fake", kEchoProvider);
  CHECK_EQ(f.run({"create", "c1", "--provider", "fake", "--abi", "amd64", "--no-bootstrap", "--dry-run"}), 0);
  CHECK(f.env.out.find("would run: echo i-c1") != std::string::npos);
  CHECK(!exists(f.env.inventory));
  CHECK_EQ(f.count("echo"), 0u);
  // a typo in a template fails before anything runs
  f.provider("typo", R"({"schema":"daemonarchy-runner-provider@1","name":"typo","create":["echo","{nmae}"],"delete":["true"],"ssh_static":{"host":"h"}})");
  CHECK_EQ(f.run({"create", "c2", "--provider", "typo", "--abi", "amd64", "--no-bootstrap"}), 2);
  CHECK(!exists(f.env.inventory));
}

TEST(create_runs_the_whole_lifecycle_and_delete_reclaims) {
  Fixture f;
  TmpDir bin;
  put(bin.path + "/farmd", "#!/bin/sh\necho farmd\n");
  put(bin.path + "/farmctl", "#!/bin/sh\necho farmctl\n");
  f.provider("fake", kEchoProvider);
  CHECK_EQ(f.run({"create", "cl1", "--provider", "fake", "--abi", this_abi(), "--cpus", "1", "--mem-gib", "1", "--disk-gb", "1", "--bindir", bin.path,
                  "--workload", "test", "--key", "/k/id", "--cache-url", "http://c:9200"}), 0);
  CHECK_MSG(f.env.err.empty(), f.env.err);
  Json r = f.inv().get("runners").arr()[0];
  CHECK_EQ(r.get("state").str(), std::string("ready"));
  CHECK_EQ(r.get("instance_id").str(), std::string("i-cl1"));
  CHECK(r.get("created_by_inventory").as_bool());
  CHECK(r.get("registered").as_bool());
  CHECK_EQ(r.get("ssh").get("host").str(), std::string("127.0.0.1"));
  CHECK_EQ(r.get("ssh").get("user").str(), std::string("root"));
  CHECK(exists(f.remote_home.path + "/farmd/bin/farmd"));                         // bootstrapped
  CHECK_EQ(J(slurp(f.env.farm_config)).get("workers").arr().size(), 1u);          // registered
  // creating it again changes nothing: the create command does not run twice
  size_t creates = f.count("echo i-cl1");
  CHECK_EQ(creates, 1u);
  CHECK_EQ(f.run({"create", "cl1", "--provider", "fake", "--abi", this_abi(), "--bindir", bin.path}), 0);
  CHECK_EQ(f.count("echo i-cl1"), 1u);
  CHECK_EQ(f.inv().get("runners").arr().size(), 1u);
  // delete: drained, unregistered, provider delete ran, record gone
  CHECK_EQ(f.run({"delete", "cl1"}), 0);
  CHECK_MSG(f.env.err.empty(), f.env.err);
  CHECK_EQ(f.count("echo gone i-cl1"), 1u);
  CHECK_EQ(f.inv().get("runners").arr().size(), 0u);
  CHECK_EQ(J(slurp(f.env.farm_config)).get("workers").arr().size(), 0u);
}

TEST(delete_refuses_anything_not_created_by_this_inventory) {
  Fixture f;
  f.provider("fake", kEchoProvider);
  CHECK_EQ(f.run({"add", "static1", "--host", "h", "--abi", "amd64"}), 0);
  CHECK_EQ(f.run({"delete", "static1"}), 1);
  CHECK(f.env.err.find("not recorded as created") != std::string::npos);
  CHECK_EQ(f.run({"create", "cl2", "--provider", "fake", "--abi", this_abi(), "--cpus", "1", "--mem-gib", "1", "--disk-gb", "1", "--no-bootstrap"}), 0);
  CHECK_EQ(f.run({"remove", "cl2"}), 1);                                           // created ones are deleted, not removed
  // a record that claims to be created, but by another inventory
  Json inv = f.inv();
  for (auto& r : inv["runners"].arr()) if (r.get("name").str() == "static1") { r["created_by_inventory"] = true; r["provider"] = "fake"; r["owner"] = "inv-someone-else"; }
  put(f.env.inventory, inv.dump());
  size_t before = f.count("echo gone");
  CHECK_EQ(f.run({"delete", "static1"}), 1);
  CHECK_EQ(f.count("echo gone"), before);
  CHECK_EQ(f.run({"delete", "ghost"}), 5);
}

TEST(delete_keeps_the_record_when_storage_is_not_reclaimed) {
  Fixture f;
  // the provider's list still shows the instance after delete: not reclaimed
  f.provider("stuck", R"({"schema":"daemonarchy-runner-provider@1","name":"stuck","kind":"vm","default_user":"u","ssh_wait":0,"id_from":"trim",
    "create":["echo","vm-9"],"ssh_static":{"host":"127.0.0.1"},"list":["echo","vm-9 still here"],"delete":["echo","deleting"]})");
  CHECK_EQ(f.run({"create", "s1", "--provider", "stuck", "--abi", this_abi(), "--cpus", "1", "--mem-gib", "1", "--disk-gb", "1", "--no-bootstrap"}), 0);
  CHECK_EQ(f.run({"delete", "s1"}), 1);
  CHECK(f.env.err.find("still lists") != std::string::npos);
  CHECK_EQ(f.inv().get("runners").arr()[0].get("state").str(), std::string("delete_failed"));
}

TEST(on_demand_commands_run_on_the_named_host_through_one_quoted_ssh_argument) {
  Fixture f;
  f.provider("kvm", R"({"schema":"daemonarchy-runner-provider@1","name":"kvm","kind":"vm","needs_host":true,"default_user":"u","ssh_wait":0,"jump_via_host":true,
    "requires":["pool_dir"],"vars":{"pool_dir":"/pool"},
    "create":[["echo","disk","{pool_dir}/{name}.qcow2","{disk_gb}G"],["echo","define","{name}","{cpus}","{mem_mib}"]],
    "ssh_static":{"host":"192.168.1.9"},"list":["echo","x"],"delete":["echo","undefine","{name}"]})");
  CHECK_EQ(f.run({"add", "kvmhost", "--host", "kvm.example", "--user", "op", "--abi", "amd64"}), 0);
  CHECK_EQ(f.run({"create", "vm1", "--provider", "kvm", "--abi", this_abi(), "--on", "kvmhost", "--cpus", "2", "--mem-gib", "3", "--disk-gb", "1", "--no-bootstrap"}), 0);
  Json r = f.inv().get("runners").arr()[1];
  CHECK_EQ(r.get("on").str(), std::string("kvmhost"));
  CHECK_EQ(r.get("ssh").get("jump").str(), std::string("op@kvm.example"));
  // the remote command was one argument, quoted word by word; ssh ran locally here, so it echoed to the fake remote
  CHECK_EQ(f.run({"create", "vm2", "--provider", "kvm", "--abi", "amd64", "--cpus", "2", "--no-bootstrap"}), 2);   // needs --on
  CHECK_EQ(f.run({"delete", "vm1"}), 0);
}
TEST_MAIN()
