// SPDX-License-Identifier: BSD-2-Clause
// Port of the Python reference tests/test_farm.py: tasks, limits, cancellation, recovery, leases, GC, accounting.
#include <sys/wait.h>

#include <future>

#include "resources.hpp"
#include "sha256.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
Client admin() { return Client{}; }
bool terminal(Farm& f, const std::string& id) { auto t = f.find(id); return t && t->terminal(); }
std::string submit_id(Farm& f, const std::string& body) { return f.submit(admin(), J(body)).get("id").str(); }
}  // namespace

TEST(run_logs_artifacts_and_usage) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  Json body = J(R"({"kind":"sh","args":["echo hello; echo data > $FARMD_OUT/r.txt; cat $FARMD_IN/a.txt"],"inputs":{"a.txt":"aW5wdXQK"}})");
  std::string id = f.submit(admin(), body).get("id").str();
  CHECK(wait_for([&] { return terminal(f, id); }));
  Json d = f.get(admin(), id);
  CHECK_EQ(d.get("state").str(), std::string("succeeded"));
  long long size;
  CHECK_EQ(f.logs(admin(), id, 0, 1 << 20, &size), std::string("hello\ninput\n"));
  Json arts = f.artifacts(admin(), id).get("artifacts");
  CHECK_EQ(arts.arr().size(), size_t(1));
  CHECK_EQ(arts.arr()[0].get("path").str(), std::string("r.txt"));
  CHECK_EQ(slurp(f.artifact_path(admin(), id, "r.txt")), std::string("data\n"));
  CHECK(d.get("usage").has("cpu_user"));
}

TEST(failure_exit_code) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::string id = submit_id(f, R"({"kind":"sh","args":["exit 3"]})");
  CHECK(wait_for([&] { return terminal(f, id); }));
  Json d = f.get(admin(), id);
  CHECK_EQ(d.get("state").str(), std::string("failed")); CHECK_EQ(d.get("exit_code").as_int(), 3LL);
}

TEST(environment_is_scrubbed) {
  TmpDir td; UtilVar u;
  setenv("FARMD_SECRET_TEST", "leak", 1);
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::string id = submit_id(f, R"({"kind":"sh","args":["env"]})");
  CHECK(wait_for([&] { return terminal(f, id); }));
  long long size;
  std::string log = f.logs(admin(), id, 0, 1 << 20, &size);
  CHECK(log.find("leak") == std::string::npos);
  std::set<std::string> keys, want{"HOME", "TMPDIR", "LANG", "PATH", "PWD", "FARMD_EXIT_FILE", "FARMD_TASK_ID", "FARMD_OUT", "FARMD_IN"};
  std::istringstream is(log);
  std::string line;
  while (std::getline(is, line)) { size_t e = line.find('='); if (e != std::string::npos) keys.insert(line.substr(0, e)); }
  keys.erase("OLDPWD"); keys.erase("_");
  CHECK(keys == want);
  CHECK(log.find("FARMD_TASK_ID=" + id) != std::string::npos);
}

TEST(a_shared_task_is_told_its_share_of_the_node) {
  TmpDir td; UtilVar u;
  Json o = Json::object(); o["share_settle"] = 0;
  Farm f(make_cfg(td.path + "/s", o), u.fn());
  std::string id = submit_id(f, R"({"kind":"sh","args":["echo $FARMD_SHARE_TOKENS/$FARMD_SHARE_SLOTS"],"labels":{"share.slots":"5"}})");
  CHECK(wait_for([&] { f.tick(); return terminal(f, id); }));
  long long size;
  CHECK_EQ(f.logs(admin(), id, 0, 1 << 20, &size), std::string("4/5\n"));
}

TEST(unknown_kind_shell_off_and_on) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  for (const char* k : {"shell", "nope"}) CHECK_EQ(expect_error([&] { f.submit(admin(), J(std::string("{\"kind\":\"") + k + "\",\"args\":[\"id\"]}")); }).status, 422);
  Json o = Json::object(); o["allow_shell"] = true;
  TmpDir t2;
  Farm g(make_cfg(t2.path + "/s", o), u.fn());
  bool has = false;
  Json caps = g.capabilities(admin());
  for (const auto& k : caps.get("kinds").arr()) has = has || k.get("name").str() == "shell";
  CHECK(has);
}

TEST(arg_pattern_enforced) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  CHECK_EQ(expect_error([&] { f.submit(admin(), J(R"({"kind":"sleep","args":["1; rm -rf /"]})")); }).status, 400);
}

TEST(cancel_running_kills_only_its_process_group) {
  TmpDir td; UtilVar u;
  pid_t by = fork();
  if (by == 0) { execl("/bin/sleep", "sleep", "30", nullptr); _exit(1); }
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::string id = submit_id(f, R"({"kind":"sh","args":["sleep 30 & sleep 30; wait"]})");
  CHECK(wait_for([&] { auto t = f.find(id); return t && t->state == "running" && t->pid > 0; }));
  int pgid = f.find(id)->pid;
  usleep(300000);
  f.cancel(admin(), id);
  CHECK(wait_for([&] { return terminal(f, id); }));
  CHECK_EQ(f.get(admin(), id).get("state").str(), std::string("cancelled"));
  CHECK_EQ(kill(by, 0), 0);                                   // the bystander lives
  CHECK(kill(-pgid, 0) != 0 && errno == ESRCH);               // the whole group, children included, is gone
  kill(by, SIGKILL); waitpid(by, nullptr, 0);
}

TEST(cancel_queued) {
  TmpDir td; UtilVar u; u.set(0.9);
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::string id = submit_id(f, R"({"kind":"echo","args":["x"]})");
  CHECK_EQ(f.find(id)->state, std::string("queued"));
  CHECK_EQ(f.cancel(admin(), id).get("state").str(), std::string("cancelled"));
  u.set(0); f.pump();
  CHECK_EQ(f.find(id)->state, std::string("cancelled"));
  CHECK_EQ(expect_error([&] { f.cancel(admin(), id); }).status, 409);
}

TEST(wall_output_and_disk_limits) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::string a = submit_id(f, R"({"kind":"sleep","args":["30"],"resources":{"wall_seconds":1}})");
  CHECK(wait_for([&] { return terminal(f, a); }));
  CHECK_EQ(f.find(a)->error, std::string("wall time limit exceeded"));
  std::string b = submit_id(f, R"({"kind":"sh","args":["yes"],"resources":{"log_bytes":5000}})");
  CHECK(wait_for([&] { return terminal(f, b); }));
  CHECK_EQ(f.find(b)->error, std::string("output limit exceeded"));
  std::string c = submit_id(f, R"({"kind":"sh","args":["head -c 3000000 /dev/zero > $FARMD_OUT/big; sleep 30"],"resources":{"disk_bytes":1000000}})");
  CHECK(wait_for([&] { return terminal(f, c); }));
  CHECK_EQ(f.find(c)->error, std::string("disk quota exceeded"));
}

TEST(limits_cannot_exceed_node_maximum) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  auto e = expect_error([&] { f.submit(admin(), J(R"({"kind":"echo","resources":{"wall_seconds":1000000000}})")); });
  CHECK_EQ(e.status, 422); CHECK_EQ(e.code, std::string("exceeds_capacity"));
  CHECK_EQ(expect_error([&] { f.submit(admin(), J(R"({"kind":"echo","resources":{"cpus":1000000}})")); }).status, 422);
}

TEST(crud_update_priority_labels_resources) {
  TmpDir td; UtilVar u; u.set(0.9);
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::string a = f.submit(admin(), J(R"({"kind":"echo","args":["a"],"labels":{"x":"1"}})")).get("id").str();
  std::string b = submit_id(f, R"({"kind":"echo","args":["b"]})");
  f.update(admin(), b, J(R"({"priority":5,"labels":{"y":"2"},"resources":{"cpus":2}})"));
  Json got = f.get(admin(), b);
  CHECK_EQ(got.get("priority").as_int(), 5LL); CHECK_EQ(got.get("labels").get("y").str(), std::string("2")); CHECK_EQ(got.get("resources").get("cpus").as_int(), 2LL);
  auto q = f.scheduler().queue();
  CHECK_EQ(q[0]->id, b); CHECK_EQ(q[1]->id, a);
  CHECK_EQ(f.list(admin(), "", "x:1", 10).get("tasks").arr().size(), size_t(1));
  CHECK_EQ(expect_error([&] { f.update(admin(), b, J(R"({"kind":"sleep"})")); }).status, 400);
  u.set(0); f.pump();
  CHECK(wait_for([&] { return terminal(f, a) && terminal(f, b); }));
  CHECK_EQ(expect_error([&] { f.update(admin(), b, J(R"({"resources":{"cpus":1}})")); }).status, 409);
  f.remove(admin(), b);
  CHECK(access(f.task_dir(b).c_str(), F_OK) != 0);
  CHECK_EQ(expect_error([&] { f.get(admin(), b); }).status, 404);
}

TEST(delete_active_refused) {
  TmpDir td; UtilVar u; u.set(0.9);
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::string id = submit_id(f, R"({"kind":"echo"})");
  CHECK_EQ(expect_error([&] { f.remove(admin(), id); }).status, 409);
}

TEST(idempotency_key_and_replay_flag) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  Json a = f.submit(admin(), J(R"({"kind":"echo","idempotency_key":"k-1"})"));
  Json b = f.submit(admin(), J(R"({"kind":"echo","request_id":"k-1"})"));
  CHECK_EQ(a.get("id").str(), b.get("id").str());
  CHECK(b.get("idempotent_replay").as_bool()); CHECK(!a.has("idempotent_replay"));
}

TEST(clients_are_isolated) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  Client bob; bob.name = "bob"; bob.scopes = {"submit"};
  std::string id = submit_id(f, R"({"kind":"echo"})");
  CHECK_EQ(expect_error([&] { f.get(bob, id); }).status, 404);
  CHECK_EQ(f.list(bob, "", "", 10).get("tasks").arr().size(), size_t(0));
}

TEST(rejection_is_explicit_and_counted) {
  TmpDir td; UtilVar u; u.set(0.97);
  Farm f(make_cfg(td.path + "/s"), u.fn());
  auto e = expect_error([&] { f.submit(admin(), J(R"({"kind":"echo"})")); });
  CHECK_EQ(e.status, 503); CHECK_EQ(e.code, std::string("overloaded"));
  CHECK_EQ(e.extra.get("retry_after").as_int(), 30LL); CHECK_EQ(e.extra.get("utilization").get("max").as_double(), 0.97);
  CHECK_EQ(e.extra.get("state").str(), std::string("rejected"));
  CHECK_EQ(f.status().get("counters").get("rejected").as_int(), 1LL);
  CHECK_EQ(f.list(admin(), "", "", 10).get("tasks").arr().size(), size_t(0));
}

TEST(restart_keeps_queue_and_reconciles_dead_running_task) {
  TmpDir td; UtilVar u; u.set(0.9);
  std::string a, b;
  std::string state = td.path + "/s";
  {
    Farm f(make_cfg(state), u.fn());
    a = submit_id(f, R"({"kind":"echo","args":["a"]})");
    b = submit_id(f, R"({"kind":"echo","args":["b"],"priority":3})");
  }
  auto write_ghost = [&](const std::string& id, bool exit_file) {
    std::string d = state + "/tasks/" + id;
    mkdir(d.c_str(), 0700);
    std::ofstream(d + "/task.json") << R"({"id":")" << id << R"(","client":"anonymous","kind":"echo","state":"running","pid":999999,"proc_start":"never","seq":99})";
    if (exit_file) std::ofstream(d + "/exit") << "0\n";
  };
  write_ghost("1000000000-00000001", false);
  write_ghost("1000000000-00000002", true);
  Farm f2(make_cfg(state), u.fn());
  auto q = f2.scheduler().queue();
  CHECK_EQ(q.size(), size_t(2)); CHECK_EQ(q[0]->id, b); CHECK_EQ(q[1]->id, a);
  CHECK_EQ(f2.find("1000000000-00000001")->state, std::string("failed"));
  CHECK_EQ(f2.find("1000000000-00000001")->error.substr(0, 5), std::string("lost:"));
  CHECK_EQ(f2.find("1000000000-00000002")->state, std::string("succeeded"));
}

TEST(running_task_is_readopted_after_restart_and_can_be_cancelled) {
  TmpDir td; UtilVar u;
  std::string state = td.path + "/s", id;
  int pid;
  {
    Json o = Json::object(); o["shutdown_tasks"] = "keep";
    Farm f(make_cfg(state, o), u.fn());
    id = submit_id(f, R"({"kind":"sleep","args":["30"]})");
    CHECK(wait_for([&] { auto t = f.find(id); return t && t->state == "running" && !t->proc_start.empty(); }));
    pid = f.find(id)->pid;
    f.shutdown();                       // keep: nothing is stopped
    CHECK_EQ(kill(-pid, 0), 0);
  }
  Farm f2(make_cfg(state), u.fn());
  CHECK_EQ(f2.find(id)->state, std::string("running"));
  CHECK_EQ(f2.scheduler().running_count(), size_t(1));
  f2.cancel(admin(), id);
  CHECK(wait_for([&] { return terminal(f2, id); }));
  CHECK_EQ(f2.find(id)->state, std::string("cancelled"));
  CHECK(kill(-pid, 0) != 0);
  waitpid(pid, nullptr, WNOHANG);
}

TEST(readopted_task_that_exits_gets_its_recorded_status) {
  TmpDir td; UtilVar u;
  std::string state = td.path + "/s", id;
  {
    Json o = Json::object(); o["shutdown_tasks"] = "keep";
    Farm f(make_cfg(state, o), u.fn());
    id = submit_id(f, R"({"kind":"sh","args":["sleep 1; exit 4"]})");
    CHECK(wait_for([&] { auto t = f.find(id); return t && t->state == "running" && !t->proc_start.empty(); }));
    f.shutdown();
  }
  Farm f2(make_cfg(state), u.fn());
  CHECK(wait_for([&] { return terminal(f2, id); }));
  CHECK_EQ(f2.find(id)->state, std::string("failed")); CHECK_EQ(f2.find(id)->error, std::string("exit status 4"));
  waitpid(-1, nullptr, WNOHANG);
}

TEST(lease_expiry_cancels_and_heartbeat_renews) {
  TmpDir td; UtilVar u; u.set(0.9);
  auto offset = std::make_shared<double>(0);
  Farm f(make_cfg(td.path + "/s"), u.fn(), [offset] { return static_cast<double>(time(nullptr)) + *offset; });
  std::string id = submit_id(f, R"({"kind":"echo","lease_seconds":100})");
  *offset = 50;
  CHECK(f.heartbeat(admin(), id).get("lease_expires").as_double() > static_cast<double>(time(nullptr)) + 140);
  *offset = 300;
  f.tick();
  CHECK_EQ(f.find(id)->state, std::string("cancelled")); CHECK_EQ(f.find(id)->error, std::string("lease expired"));
  CHECK_EQ(expect_error([&] { f.heartbeat(admin(), id); }).status, 409);
  std::string nl = submit_id(f, R"({"kind":"echo"})");
  CHECK_EQ(expect_error([&] { f.heartbeat(admin(), nl); }).status, 409);
}

TEST(drain_and_readiness) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  Json body;
  CHECK(f.ready(&body));
  f.drain(true);
  CHECK(!f.ready(&body)); CHECK(body.get("draining").as_bool());
  auto e = expect_error([&] { f.submit(admin(), J(R"({"kind":"echo"})")); });
  CHECK_EQ(e.status, 503); CHECK_EQ(e.code, std::string("draining"));
  f.drain(false);
  CHECK(f.ready(&body));
}

TEST(metrics_text) {
  TmpDir td; UtilVar u; u.set(0.9);
  Farm f(make_cfg(td.path + "/s"), u.fn());
  submit_id(f, R"({"kind":"echo"})");
  std::string m = f.metrics();
  for (const char* n : {"farmd_utilization{resource=\"cpu\"}", "farmd_tasks{state=\"queued\"} 1", "farmd_backlog_max 64", "farmd_submitted_total 1",
                        "farmd_rejected_total 0", "farmd_info{version="})
    CHECK(m.find(n) != std::string::npos);
}

TEST(storage_is_reported_in_status_and_metrics) {
  TmpDir td; UtilVar u;
  Json o = Json::object(); o["gc"] = J(R"({"state_scan_interval":0.05})");
  Farm f(make_cfg(td.path + "/s", o), u.fn());
  std::string ok = submit_id(f, R"({"kind":"echo"})");
  CHECK(wait_for([&] { return terminal(f, ok); }));
  CHECK(wait_for([&] { return f.status().get("storage").get("state_bytes").as_int() > 0; }));
  Json st = f.status().get("storage");
  CHECK(st.get("disk_total").as_int() > 0);
  CHECK(st.get("disk_free").as_int() > 0);
  CHECK(st.get("disk_used").as_int() == st.get("disk_total").as_int() - st.get("disk_free").as_int());
  CHECK(st.get("state_bytes").as_int() > 0);   // the finished task's task.json and log are in the store (measured off the request path)
  CHECK(st.get("task_io_write_bytes").as_int() >= 0 && st.get("task_output_bytes").as_int() >= 0);
  CHECK(f.status().get("admission").has("mem_estimate_bytes"));
  CHECK(f.metrics().find("# TYPE farmd_task_mem_estimate_bytes gauge") != std::string::npos);
  long long hr = 0, hw = 0;
  const bool have_io = disk_io(&hr, &hw);   // the host's disks since boot: FreeBSD devstat or Linux /proc/diskstats
  CHECK(!have_io || (st.get("io_read_bytes").as_int() >= 0 && st.get("io_write_bytes").as_int() >= 0));
  CHECK(!have_io || f.metrics().find("farmd_disk_io_bytes_total{dir=\"write\"} ") != std::string::npos);
  std::string m = f.metrics();
  for (const char* n : {"farmd_disk_bytes{kind=\"total\"} ", "farmd_disk_bytes{kind=\"free\"} ", "farmd_disk_bytes{kind=\"used\"} ", "farmd_state_bytes ",
                        "# TYPE farmd_task_io_bytes_total counter", "farmd_task_io_bytes_total{kind=\"echo\",dir=\"write\"} ",
                        "farmd_task_output_bytes_total{kind=\"echo\"} "})
    CHECK_MSG(m.find(n) != std::string::npos, n);
}

TEST(metrics_account_for_finished_tasks_by_kind_with_duration_and_wait) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::string ok = submit_id(f, R"({"kind":"echo"})");
  CHECK(wait_for([&] { return terminal(f, ok); }));
  std::string m = f.metrics();
  for (const char* n : {"farmd_tasks_finished_total{kind=\"echo\",state=\"succeeded\"} 1", "farmd_task_run_seconds_bucket{kind=\"echo\",le=\"+Inf\"} 1",
                        "farmd_task_run_seconds_count{kind=\"echo\"} 1", "farmd_task_wait_seconds_count{kind=\"echo\"} 1",
                        "# TYPE farmd_task_run_seconds histogram", "farmd_task_cpu_seconds_total{kind=\"echo\",mode=\"user\"}",
                        "farmd_lease_expired_total 0", "farmd_tasks_adopted_total 0", "farmd_oldest_task_age_seconds{state=\"running\"} 0"})
    CHECK_MSG(m.find(n) != std::string::npos, n);
  // histogram buckets are cumulative: a task that ran under a second is in every bucket
  CHECK(m.find("farmd_task_run_seconds_bucket{kind=\"echo\",le=\"1\"} 1") != std::string::npos);
  CHECK(m.find("farmd_task_run_seconds_bucket{kind=\"echo\",le=\"14400\"} 1") != std::string::npos);
  // a saved terminal task is counted once, however often it is saved again
  f.metrics();
  CHECK(f.metrics().find("farmd_tasks_finished_total{kind=\"echo\",state=\"succeeded\"} 1") != std::string::npos);
}

TEST(metrics_count_a_task_cancelled_while_queued_as_a_wait_not_a_run) {
  TmpDir td; UtilVar u; u.set(0.9);     // above the run threshold: tasks stay queued
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::string id = submit_id(f, R"({"kind":"echo"})");
  f.cancel(admin(), id);
  std::string m = f.metrics();
  CHECK(m.find("farmd_tasks_finished_total{kind=\"echo\",state=\"cancelled\"} 1") != std::string::npos);
  CHECK(m.find("farmd_task_wait_seconds_count{kind=\"echo\"} 1") != std::string::npos);
  CHECK(m.find("farmd_task_run_seconds_count{kind=\"echo\"}") == std::string::npos);
}

TEST(a_process_is_recognised_by_its_start_and_not_by_a_pid_alone) {
  std::string mine = proc_start(getpid());
  CHECK(!mine.empty());
  CHECK(proc_start_matches(getpid(), mine));
  CHECK(!proc_start_matches(getpid(), mine + "9"));      // another start, same pid
  CHECK(!proc_start_matches(getpid(), ""));
  CHECK(!proc_start_matches(2147480000, mine));          // no such process
}

TEST(artifacts_url_when_shared_store_configured) {
  TmpDir td; UtilVar u;
  Json o = Json::object(); o["artifact_base_url"] = "https://store.example/results/";
  Farm f(make_cfg(td.path + "/s", o), u.fn());
  std::string id = submit_id(f, R"({"kind":"echo"})");
  CHECK(wait_for([&] { return terminal(f, id); }));
  CHECK_EQ(f.get(admin(), id).get("artifacts_url").str(), "https://store.example/results/" + id);
}

TEST(config_file_and_env) {
  Config c; std::string err;
  CHECK(Config::from_json(J(R"({"listen":"127.0.0.1:1"})"), {{"FARMD_LISTEN", "0.0.0.0:9"}, {"FARMD_MAX_BACKLOG", "5"}, {"FARMD_THRESHOLDS", R"({"run":0.5,"reject":0.9})"}, {"OTHER", "x"}}, &c, &err));
  CHECK_EQ(c.listen, std::string("0.0.0.0:9")); CHECK_EQ(c.sched.max_backlog, 5); CHECK_EQ(c.sched.run, 0.5);
  CHECK(!c.state_dir.empty()); CHECK(!c.require_tls); CHECK(!c.enforce_auth); CHECK(c.tokens_file.empty());
  Config bad;
  CHECK(!Config::from_json(J(R"({"thresholds":{"run":0.9,"reject":0.5}})"), {}, &bad, &err));
  CHECK(!Config::from_json(J(R"({"kinds":{"x":{"argv":["relative"]}}})"), {}, &bad, &err));
}

TEST(many_concurrent_tasks_all_reach_a_terminal_state) {
  TmpDir td; UtilVar u;
  Json o = Json::object(); o["max_running"] = 8; o["max_backlog"] = 100;
  Farm f(make_cfg(td.path + "/s", o), u.fn());
  std::vector<std::string> ids;
  for (int i = 0; i < 60; ++i) ids.push_back(f.submit(admin(), J("{\"kind\":\"echo\",\"args\":[\"" + std::to_string(i) + "\"]}")).get("id").str());
  for (int i = 0; i < 60; ++i) { try { f.update(admin(), ids[i], J("{\"labels\":{\"n\":\"" + std::to_string(i) + "\"}}")); } catch (const ApiError&) {} }
  CHECK(wait_for([&] { for (auto& id : ids) if (!terminal(f, id)) return false; return true; }, 60));
  for (auto& id : ids) CHECK_EQ(f.find(id)->state, std::string("succeeded"));
}

TEST(gc_by_age_size_and_never_deletes_foreign) {
  TmpDir td; UtilVar u;
  auto now = std::make_shared<double>(1000000);
  Json o = Json::object(); o["gc"] = J(R"({"max_age_seconds":1000,"max_total_bytes":2500,"interval":1000000})");
  Farm f(make_cfg(td.path + "/s", o), u.fn(), [now] { return *now; });
  std::vector<std::string> ids;
  *now = 1000000;
  for (int i = 0; i < 4; ++i) { ids.push_back(submit_id(f, R"({"kind":"sh","args":["head -c 1000 /dev/zero > $FARMD_OUT/f"]})")); }
  CHECK(wait_for([&] { for (auto& id : ids) if (!terminal(f, id)) return false; return true; }));
  for (size_t i = 0; i < ids.size(); ++i) f.find(ids[i])->finished = 1000000 - 100 + static_cast<double>(i);
  // foreign directory (id-shaped, no task.json) and a symlink planted by a task must survive
  std::string foreign = f.task_dir("1000000009-0000000a");
  mkdir(foreign.c_str(), 0700);
  std::ofstream(foreign + "/precious") << "keep";
  std::string outside = td.path + "/outside";
  mkdir(outside.c_str(), 0700);
  std::ofstream(outside + "/precious") << "keep";
  symlink(outside.c_str(), (f.task_dir(ids[0]) + "/out/link").c_str());
  auto gone = f.collect();                 // total > 2500: oldest first until it fits
  CHECK(gone.size() >= 1);
  CHECK_EQ(gone[0], ids[0]);
  CHECK(access((foreign + "/precious").c_str(), F_OK) == 0);
  CHECK(access((outside + "/precious").c_str(), F_OK) == 0);
  *now = 1000000 + 5000;                    // now everything is older than max_age
  f.collect();
  for (auto& id : ids) CHECK(f.find(id) == nullptr);
  CHECK(access((foreign + "/precious").c_str(), F_OK) == 0);
}

TEST(traversal_ids_and_paths_rejected) {
  CHECK(!safe_relpath("../x")); CHECK(!safe_relpath("/etc/passwd")); CHECK(!safe_relpath("a//b")); CHECK(!safe_relpath("."));
  CHECK(!safe_relpath("a/../b")); CHECK(!safe_relpath("")); CHECK(safe_relpath("dir/file-1.txt"));
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  CHECK_EQ(expect_error([&] { f.task_dir("../etc"); }).status, 404);
}

TEST(resource_sampling_and_helpers) {
  TmpDir td;
  Resources r(td.path);
  Util u = r.sample();
  CHECK(u.cpu >= 0 && u.cpu <= 1 && u.mem >= 0 && u.mem <= 1 && u.disk >= 0 && u.disk <= 1);
  CHECK_EQ(u.max, std::max(u.cpu, std::max(u.mem, u.disk)));
  Resources d(td.path, {"disk"});
  CHECK_EQ(d.sample().max, d.sample().disk);
  HostTotals t = r.totals();
  CHECK(t.cpus >= 1); CHECK(t.mem_total > 0); CHECK(t.disk_total > 0);
  std::string big = td.path + "/big", dd = td.path + "/d";
  mkdir(big.c_str(), 0700); mkdir(dd.c_str(), 0700);
  std::ofstream(big + "/f") << std::string(5000, 'x');
  symlink(big.c_str(), (dd + "/l").c_str());
  CHECK(tree_size(dd) < 5000);
  pid_t p = fork();
  if (p == 0) { setsid(); execl("/bin/sleep", "sleep", "5", nullptr); _exit(1); }
  CHECK(wait_for([&] { return group_rss(p) > 0 && !proc_start(p).empty(); }));
  CHECK(proc_start(999999).empty());
  kill(p, SIGKILL); waitpid(p, nullptr, 0);
}

TEST(sha256_known_answers) {
  CHECK_EQ(sha256_hex(""), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
  CHECK_EQ(sha256_hex("abc"), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
  CHECK_EQ(sha256_hex(std::string(1000, 'a')), std::string("41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3"));
}

TEST(per_kind_limits_raise_the_cap_for_that_kind_only) {
  TmpDir td; UtilVar u;
  Json o = Json::object();
  o["limits"] = J(R"({"mem_bytes":1048576})");
  Json kinds = kinds_json();
  kinds["big"] = J(R"({"argv":["/bin/echo"],"limits":{"mem_bytes":4194304},"default_limits":{"mem_bytes":2097152}})");
  o["kinds"] = kinds;
  Farm f(make_cfg(td.path + "/s", o), u.fn());
  CHECK_EQ(expect_error([&] { f.submit(admin(), J(R"({"kind":"echo","args":["x"],"resources":{"mem_bytes":2097152}})")); }).status, 422);  // node cap
  Json t = f.submit(admin(), J(R"({"kind":"big","args":["x"],"resources":{"mem_bytes":3145728}})"));
  CHECK_EQ(t.get("resources").get("mem_bytes").as_int(), 3145728LL);
  CHECK_EQ(f.submit(admin(), J(R"({"kind":"big","args":["y"]})")).get("resources").get("mem_bytes").as_int(), 2097152LL);  // kind default
  CHECK_EQ(expect_error([&] { f.submit(admin(), J(R"({"kind":"big","args":["z"],"resources":{"mem_bytes":8388608}})")); }).status, 422);  // kind cap
  bool shown = false;
  Json caps = f.capabilities(admin());
  for (const auto& k : caps.get("kinds").arr()) if (k.get("name").str() == "big") shown = k.get("limits").get("mem_bytes").as_int() == 4194304LL;
  CHECK(shown);
}

namespace {
Util raw_util(double cpu, double mem = 0.2, double disk = 0.3) { Util u; u.cpu = cpu; u.mem = mem; u.disk = disk; return u; }
TaskPtr probe_task(int i) { auto t = std::make_shared<Task>(); t->id = "p" + std::to_string(i); t->seq = i; return t; }
}  // namespace

TEST(rolling_means_gate_admission_a_spike_is_accepted_and_sustained_load_refuses) {
  TmpDir td;
  Resources r(td.path, {"cpu", "mem", "disk", "io"});
  r.set_windows(60, 300, 60);
  const double t0 = 1e7;
  Util cur;
  SchedConfig sc; sc.max_backlog = 100; sc.backlog_ratio = 1000;
  Scheduler sched(sc, [&] { return cur; });
  double t = t0;
  for (int i = 0; i < 55; ++i, t += 1) cur = r.observe(raw_util(0.35), 0.35, t);    // 55 s of ordinary work
  for (int i = 0; i < 5; ++i, t += 1) cur = r.observe(raw_util(1.0), 1.0, t);      // then a 5 s burst to 100% (a Bazel server starting)
  cur = r.observe(raw_util(1.0), 1.0, t);
  CHECK(cur.has_means);
  CHECK_EQ(cur.cpu, 1.0);                                  // now is still the peak
  CHECK(std::abs(cur.mean_1m.cpu - (55 * 0.35 + 5 * 1.0) / 60) < 1e-9);   // about 40%
  CHECK(cur.mean_5m.cpu < cur.mean_1m.cpu + 1e-9);
  CHECK(std::abs(cur.gate - cur.mean_1m.cpu) < 1e-9 || cur.gate >= 0.3);
  CHECK(!sched.admit(probe_task(1)).has_value());           // accepted: the mean is far below the reject threshold
  CHECK_EQ(sched.accepting() == "reject", false);
  Json j = cur.to_json();
  CHECK_EQ(j.get("now").get("cpu").as_double(), 1.0);
  CHECK(j.get("mean_1m").get("cpu").as_double() < 0.5);
  CHECK(j.has("mean_5m")); CHECK(j.has("windows")); CHECK(j.get("mean_1m").has("load"));
  for (int i = 0; i < 65; ++i, t += 1) cur = r.observe(raw_util(1.0), 1.0, t);     // sustained for over a minute
  CHECK(cur.mean_1m.cpu > 0.99);
  auto rej = sched.admit(probe_task(2));
  CHECK(rej.has_value());
  if (rej) { CHECK_EQ(rej->code, std::string("overloaded")); CHECK_EQ(rej->status, 503); }
  CHECK_EQ(sched.accepting(), std::string("reject"));
}

TEST(memory_and_disk_space_still_refuse_at_once) {
  TmpDir td;
  Resources r(td.path, {"cpu", "mem", "disk", "io"});
  Util cur;
  Scheduler sched(SchedConfig{}, [&] { return cur; });
  double t = 2e7;
  for (int i = 0; i < 30; ++i, t += 1) cur = r.observe(raw_util(0.1), 0.1, t);
  CHECK(!sched.admit(probe_task(1)).has_value());
  cur = r.observe(raw_util(0.1, 0.99), 0.1, t); t += 1;     // memory exhausted this second
  auto a = sched.admit(probe_task(2));
  CHECK(a.has_value());
  cur = r.observe(raw_util(0.1, 0.2, 0.99), 0.1, t);        // disk space exhausted
  CHECK(sched.admit(probe_task(3)).has_value());
}

TEST(reject_window_and_mean_windows_are_configurable) {
  TmpDir td;
  Config c = make_cfg(td.path + "/s", J(R"({"reject_window":30,"mean_window_1m":45,"mean_window_5m":200})"));
  CHECK_EQ(c.sched.reject_window, 30.0); CHECK_EQ(c.sched.mean_window_1m, 45.0); CHECK_EQ(c.sched.mean_window_5m, 200.0);
  Config d = make_cfg(td.path + "/s");
  CHECK_EQ(d.sched.reject_window, 60.0);
  Json o = Json::object(); o["state_dir"] = td.path + "/s"; o["reject_window"] = 0;
  Config bad; std::string err;
  CHECK(!Config::from_json(o, {}, &bad, &err));
  Farm f(c, nullptr);
  Json st = f.status();
  CHECK(st.get("utilization").has("now")); CHECK(st.get("utilization").has("mean_1m")); CHECK(st.get("utilization").has("mean_5m"));
  CHECK_EQ(st.get("utilization").get("windows").get("1m").as_double(), 45.0);
  CHECK(f.metrics().find("farmd_utilization_mean{signal=\"cpu\",window=\"1m\"}") != std::string::npos);
  CHECK(f.metrics().find("farmd_utilization_mean{signal=\"io\",window=\"5m\"}") != std::string::npos);
}

TEST(a_listing_past_its_limit_keeps_what_is_running_and_says_what_it_left_out) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s"), u.fn());
  std::vector<std::string> done;
  for (int i = 0; i < 3; i++) done.push_back(submit_id(f, R"({"kind":"echo","args":["x"]})"));
  CHECK(wait_for([&] { return terminal(f, done[0]) && terminal(f, done[1]) && terminal(f, done[2]); }));
  std::string live = submit_id(f, R"({"kind":"sh","args":["sleep 30"]})");
  CHECK(wait_for([&] { return f.get(admin(), live).get("state").str() == "running"; }));
  Json l = f.list(admin(), "", "", 2);
  CHECK_EQ(l.get("tasks").arr().size(), size_t(2));
  CHECK_EQ(l.get("tasks").arr()[0].get("id").str(), done[2]);   // the newest finished one
  CHECK_EQ(l.get("tasks").arr()[1].get("id").str(), live);
  CHECK(l.get("tasks").arr()[1].has("log_age_s"));
  CHECK_EQ(l.get("omitted").as_int(), 2LL);
  f.cancel(admin(), live);
  CHECK(wait_for([&] { return terminal(f, live); }));
}

namespace {
Json stall_cfg() { return J(R"({"stall_seconds":3,"stall_cpu_seconds":0.2,"limit_check":0.2,"allow_shell":true,"max_running":4})"); }
std::string state_of(Farm& f, const std::string& id) { return f.get(admin(), id).get("state").str(); }
}  // namespace

TEST(the_cpu_a_tasks_processes_use_is_counted_on_this_system) {
  pid_t child = fork();
  if (child == 0) { setpgid(0, 0); for (volatile unsigned long long i = 0;; i++) {} }
  setpgid(child, child);
  auto cpu = [&] { for (const auto& p : task_procs(child, {})) if (p.pid == child) return p.cpu_ms; return -1LL; };
  const long long first = cpu();
  CHECK(first >= 0);                                        // the process is found
  CHECK(wait_for([&] { return cpu() >= first + 100; }, 30));   // and its CPU time grows
  kill(child, SIGKILL);
  waitpid(child, nullptr, 0);
}

TEST(a_stuck_task_is_killed_and_one_that_is_safe_to_repeat_runs_once_more) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s", stall_cfg()), u.fn());
  std::string plain = submit_id(f, R"({"kind":"sh","args":["sleep 60"]})");
  std::string again = submit_id(f, R"({"kind":"sh","args":["echo run; sleep 60"],"on_stall":"retry"})");
  CHECK(wait_for([&] { return terminal(f, plain) && terminal(f, again); }, 40));
  CHECK_EQ(state_of(f, plain), std::string("failed"));
  CHECK(f.get(admin(), plain).get("error").str().rfind("stalled: ", 0) == 0);
  CHECK_EQ(f.get(admin(), plain).get("attempts").as_int(0), 0LL);
  CHECK_EQ(state_of(f, again), std::string("failed"));                       // stuck twice: given up
  CHECK_EQ(f.get(admin(), again).get("attempts").as_int(0), 1LL);
  long long size;
  const std::string log = f.logs(admin(), again, 0, 1 << 20, &size);
  CHECK(log.find("running it again (attempt 2)") != std::string::npos);
  CHECK(log.find("run", log.find("attempt 2")) != std::string::npos);
}

TEST(a_task_that_is_silent_but_working_or_slow_but_talking_is_not_stuck) {
  TmpDir td; UtilVar u;
  Farm f(make_cfg(td.path + "/s", stall_cfg()), u.fn());
  std::string busy = submit_id(f, R"({"kind":"sh","args":["while :; do :; done"]})");
  std::string talking = submit_id(f, R"({"kind":"sh","args":["for i in 1 2 3 4 5 6; do echo $i; sleep 1; done"]})");
  // the work is in a process that left the task's group, as a build server does; its command line names the task's output root
  std::string served = submit_id(f, R"({"kind":"sh","args":["S=$(command -v setsid || echo 'daemon -f'); $S sh -c 'end=$(($(date +%s)+7)); while [ $(date +%s) -lt $end ]; do :; done' x --output_base=/tmp/stall-marker-7f3 & sleep 7; : --output_base=/tmp/stall-marker-7f3"]})");
  CHECK(wait_for([&] { return terminal(f, talking) && terminal(f, served); }, 40));
  CHECK_EQ(state_of(f, talking), std::string("succeeded"));
  CHECK_EQ(state_of(f, served), std::string("succeeded"));
  CHECK_EQ(state_of(f, busy), std::string("running"));
  f.cancel(admin(), busy);
  CHECK(wait_for([&] { return terminal(f, busy); }));
}

// The host requirements of a task ("requires"): the package commands here are true and false, so nothing is installed.
TEST(a_task_whose_host_requirements_cannot_be_met_is_refused_without_running) {
  TmpDir td; UtilVar u;
  Json o = Json::object();
  o["host_packages"] = J(R"({"check":["/bin/false"],"plan":[],"install":["/bin/false"]})");
  Farm f(make_cfg(td.path + "/s", o), u.fn());
  std::string id = submit_id(f, R"({"kind":"sh","args":["echo ran"],"requires":{"packages":["rust","llvm22"]}})");
  CHECK(wait_for([&] { return terminal(f, id); }));
  Json d = f.get(admin(), id);
  CHECK_EQ(d.get("state").str(), std::string("cancelled"));
  CHECK(d.get("error").str().rfind("refused: cannot install host packages llvm22 rust", 0) == 0);
  CHECK_EQ(d.get("requires").get("packages").arr().size(), size_t(2));
  long long size;
  CHECK(f.logs(admin(), id, 0, 1 << 20, &size).find("ran") == std::string::npos);
  CHECK_EQ(expect_error([&] { f.submit(admin(), J(R"({"kind":"echo","requires":{"packages":["-f"]}})")); }).status, 400);
}

TEST(a_task_starts_once_its_host_requirements_are_met) {
  TmpDir td; UtilVar u;
  Json o = Json::object();
  o["host_packages"] = J(R"({"check":["/bin/true"],"plan":[],"install":[]})");
  Farm f(make_cfg(td.path + "/s", o), u.fn());
  std::string id = submit_id(f, R"({"kind":"sh","args":["echo ran"],"requires":{"packages":["rust"]}})");
  CHECK(wait_for([&] { return terminal(f, id); }));
  CHECK_EQ(f.get(admin(), id).get("state").str(), std::string("succeeded"));
}

TEST_MAIN()

// A slow or stalled disk must not stop the API: every directory walk (store size, task disk quota, GC) runs without the lock the handlers take.
namespace {
struct WalkGate {
  std::mutex mu; std::condition_variable cv; bool open = false; std::atomic<int> entered{0};
  WalkGate() {
    set_walk_hook([this](const std::string&) { ++entered; std::unique_lock<std::mutex> l(mu); cv.wait(l, [this] { return open; }); });
  }
  void release() { { std::lock_guard<std::mutex> l(mu); open = true; } cv.notify_all(); }
  ~WalkGate() { release(); set_walk_hook(nullptr); }
};
// True when fn finishes within `secs`; otherwise it is left running (the caller's gate is opened on scope exit).
template <class F> bool answers_within(F fn, double secs) {
  auto p = std::make_shared<std::promise<void>>();
  auto fut = p->get_future();
  std::thread([p, fn] { try { fn(); } catch (...) {} p->set_value(); }).detach();
  return fut.wait_for(std::chrono::milliseconds(static_cast<int>(secs * 1000))) == std::future_status::ready;
}
}  // namespace

TEST(api_answers_while_directory_walks_are_stalled) {
  TmpDir td; UtilVar u;
  Json o = Json::object(); o["gc"] = J(R"({"interval":1000000,"max_total_bytes":1,"state_scan_interval":0.05})");
  Farm f(make_cfg(td.path + "/s", o), u.fn());
  f.start_loop();
  std::string done = submit_id(f, R"({"kind":"echo"})");
  CHECK(wait_for([&] { return terminal(f, done); }));
  std::string running = submit_id(f, R"({"kind":"sh","args":["sleep 30"]})");
  CHECK(wait_for([&] { auto t = f.find(running); return t && t->state == "running"; }));
  WalkGate gate;   // from here every directory read blocks, as on a disk that has stopped answering
  CHECK(wait_for([&] { return gate.entered.load() >= 2; }, 15.0));   // the store scan and the waiter's quota check are stuck in a walk now
  CHECK(answers_within([&] { f.status(); }, 3.0));
  CHECK(answers_within([&] { f.metrics(); }, 3.0));
  CHECK(answers_within([&] { f.get(admin(), done); }, 3.0));
  CHECK(answers_within([&] { f.list(admin(), "", "", 100); }, 3.0));
  CHECK(answers_within([&] { f.submit(admin(), J(R"({"kind":"echo"})")); }, 3.0));
  CHECK(answers_within([&] { Json b; f.ready(&b); }, 3.0));
  std::thread gc([&] { f.collect(); });   // the GC sizes the kept task's tree: stuck in a walk as well
  CHECK(wait_for([&] { return gate.entered.load() >= 3; }, 15.0));
  CHECK(answers_within([&] { f.status(); }, 3.0));
  CHECK(answers_within([&] { f.remove(admin(), done); }, 3.0));
  CHECK(answers_within([&] { f.cancel(admin(), running); }, 3.0));
  gate.release();
  gc.join();
}
