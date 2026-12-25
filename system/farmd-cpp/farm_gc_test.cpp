// SPDX-License-Identifier: BSD-2-Clause
// farmctl farm gc: what is removed from a worker (and what never is), the budget, the dry run, the refusal to guess, and the dispatcher's own host.
#include <chrono>
#include <filesystem>
#include <fstream>

#include "farm_fake_env.hpp"
#include "farm_gc.hpp"
#include "testutil.hpp"

using namespace tu;
namespace gc = farmd::drv::gc;
namespace fs = std::filesystem;

namespace {
const long long kNow = 1800000000;

struct Rig {
  FakeEnv env;
  FarmConfig cfg;
  std::string listing;                         // what the worker's ls script prints
  std::string tasks_args;                      // the arguments of one running task
  std::string removed_cmd;                     // the rm the driver sent
  bool tasks_ok = true;
  int df_calls = 0;
  std::string used_before = "1000000", used_after = "400000";
  Rig() {
    cfg = make_config({{"w1", "amd64"}});
    cfg.workers[0].out_root = "~/bz/farm-out";
    env.rsh_fn = [this](const Worker&, const std::string& s, const std::string*) {
      ExecResult r; r.rc = 0;
      if (s.find("NOW $(date") != std::string::npos) {
        r.out = "NOW " + std::to_string(kNow) + "\nDF /dev/x 2000000 " + used_before + " 1000000 91% /\n" + listing;
      } else if (s.find("rm -rf --") != std::string::npos) {
        removed_cmd = s;
      } else if (s.find("df -Pk") != std::string::npos) {
        r.out = "DF /dev/x 2000000 " + used_after + " 1600000 20% /\n";
      }
      return r;
    };
    env.farmd_fn = [this](const Worker&, const std::string& m, const std::string& path, const std::string&) {
      FarmdReply r; r.answered = true;
      if (!tasks_ok) { r.answered = false; return r; }
      r.status = 200;
      if (m == "GET" && path.find("state=running") != std::string::npos) r.body = "{\"tasks\":[{\"args\":[\"cd $HOME/bz/farm/cccccccccccc && bazel --output_user_root=$HOME/bz/farm-out/" + tasks_args + " build //a:a\"]}]}";
      else r.body = "{\"tasks\":[]}";
      return r;
    };
  }
  static std::string ent(const std::string& name, long long age_s, long long kb) { return "ENT\t" + name + "\t" + std::to_string(kNow - age_s) + "\t" + std::to_string(kb) + "\n"; }
  bool removes(const std::string& name) const { return removed_cmd.find("'" + name + "'") != std::string::npos || removed_cmd.find(" " + name + " ") != std::string::npos || removed_cmd.find(" " + name) != std::string::npos; }
};
}  // namespace

TEST(names_are_validated_and_the_protect_list_and_families_are_as_documented) {
  CHECK(gc::valid_name("rb2ddb57e3") && gc::valid_name("rel-amd64-0") && gc::valid_name("a.b_c-d"));
  for (const char* bad : {"", ".", "..", "a b", "a;b", "$(x)", "a/b", "a\nb", "`x`", "-rf x"}) CHECK_MSG(!gc::valid_name(bad), bad);
  CHECK(gc::protected_name("chromium-build", {}) && gc::protected_name("farmd-build3", {}) && gc::protected_name("cache", {}) && gc::protected_name("install", {}));
  CHECK(!gc::protected_name("rb1", {}) && gc::protected_name("mine-1", {"mine-*"}));
  CHECK_EQ(gc::family_of("rb2ddb57e3"), std::string("rb"));
  CHECK_EQ(gc::family_of("rel-amd64-0"), std::string("rel-amd"));
}

TEST(old_output_bases_go_except_the_protected_the_busy_the_young_and_the_recent_ones) {
  Rig g;
  g.tasks_args = "rbbusy1";
  g.listing = Rig::ent("rbold1", 9000, 200000) + Rig::ent("rbold2", 8000, 200000) + Rig::ent("rbold3", 7000, 200000) +   // old family members: the two newest stay
              Rig::ent("rbbusy1", 90000, 200000) + Rig::ent("rbyoung", 100, 200000) + Rig::ent("chromium-x", 99999, 5) + Rig::ent("farmd-build", 99999, 5) +
              Rig::ent("cache", 99999, 5) + Rig::ent("install", 99999, 5) + Rig::ent("evil;rm", 99999, 5) + Rig::ent("$(x)", 99999, 5);
  gc::Options o; o.trees = false;
  gc::Result r = gc::gc_worker(g.env, g.cfg, g.cfg.workers[0], o);
  CHECK(r.error.empty());
  CHECK_EQ(r.removed.size(), size_t(1));                                   // rbold1: the oldest of its family beyond the two recent, and older than an hour
  CHECK_EQ(r.removed[0].name, std::string("rbold1"));
  CHECK(g.removed_cmd.find("rm -rf -- rbold1") != std::string::npos);
  CHECK(g.removed_cmd.find("evil") == std::string::npos && g.removed_cmd.find("$(x)") == std::string::npos);   // invalid names never reach a command line
  CHECK_EQ(r.freed_kb, 600000);                                            // the disk's own before and after
  CHECK_EQ(r.used_before_pct, 91);
  CHECK(gc::summary_line(r).find("freed") != std::string::npos);
}

TEST(a_config_keep_list_and_keep_recent_zero_and_stale_trees_are_honoured) {
  Rig g;
  g.cfg.farm = Json::object();
  g.cfg.farm["gc_keep"] = Json(Json::Arr{Json("mine*")});
  g.listing = Rig::ent("mine1", 99999, 10) + Rig::ent("rb1", 99999, 10) + Rig::ent("rb2", 99998, 10) + "WS\trel-amd64-0/ab12cd\tgone\t5000\nWS\trel-amd64-0/ef34\tlive\t5000\n";
  gc::Options o; o.trees = false; o.keep_recent = 0;
  gc::Result r = gc::gc_worker(g.env, g.cfg, g.cfg.workers[0], o);
  std::set<std::string> names;
  for (const auto& x : r.removed) names.insert(x.name);
  CHECK((names == std::set<std::string>{"rb1", "rb2", "rel-amd64-0/ab12cd"}));   // not mine1 (farm.gc_keep), not the live base
}

TEST(a_disk_over_budget_is_cleaned_oldest_first_down_to_the_budget_and_a_dry_run_removes_nothing) {
  Rig g;
  g.listing = Rig::ent("rb1", 3000, 400000) + Rig::ent("rb2", 2000, 400000) + Rig::ent("rb3", 1000, 400000) + Rig::ent("rb4", 400, 400000);   // all young: only the budget can take them
  gc::Options o; o.trees = false; o.max_used_pct = 50;                         // df says 91% (1,000,000 of 2,000,000 KB used in the fixture): over the budget
  gc::Result r = gc::gc_worker(g.env, g.cfg, g.cfg.workers[0], o);
  CHECK(!r.removed.empty());
  CHECK_EQ(r.removed[0].name, std::string("rb1"));                              // the oldest first
  CHECK(r.removed[0].reason.find("budget") != std::string::npos);
  Rig d;
  d.listing = g.listing;
  gc::Options dry; dry.trees = false; dry.dry_run = true; dry.max_used_pct = 50;
  gc::Result rd = gc::gc_worker(d.env, d.cfg, d.cfg.workers[0], dry);
  CHECK(!rd.removed.empty() && d.removed_cmd.empty());                          // listed, not removed
  CHECK(gc::summary_line(rd).find("would free") != std::string::npos);
}

TEST(nothing_is_removed_when_the_running_tasks_cannot_be_read) {
  Rig g;
  g.tasks_ok = false;
  g.listing = Rig::ent("rbold", 99999, 1000);
  gc::Result r = gc::gc_worker(g.env, g.cfg, g.cfg.workers[0], gc::Options());
  CHECK(!r.error.empty() && r.removed.empty() && g.removed_cmd.empty());
}

TEST(trees_and_shards_go_through_farmds_srcsync_gc) {
  Rig g;
  g.listing = "";
  std::string posted;
  auto inner = g.env.farmd_fn;
  g.env.farmd_fn = [&](const Worker& w, const std::string& m, const std::string& path, const std::string& body) {
    if (m == "POST" && path == "/v1/srcsync/gc") { posted = body; FarmdReply r; r.answered = true; r.status = 200; r.body = "{\"state\":\"done\",\"result\":{\"trees_removed\":2,\"shards_removed\":7}}"; return r; }
    return inner(w, m, path, body);
  };
  auto base = g.env.rsh_fn;
  g.env.rsh_fn = [&](const Worker& w, const std::string& s, const std::string* in) {
    if (s.find("printf '%s\\n' \"$HOME\"") != std::string::npos) { ExecResult r; r.rc = 0; r.out = "/home/u\n/home/u/bz/farm\n"; return r; }
    return base(w, s, in);
  };
  gc::Options o; o.keep_trees = 3;
  gc::Result r = gc::gc_worker(g.env, g.cfg, g.cfg.workers[0], o);
  CHECK(posted.find("\"keep\":3") != std::string::npos && posted.find("/home/u/bz/shards") != std::string::npos && posted.find("/home/u/bz/farm") != std::string::npos);
  CHECK(r.trees_note.find("2 trees, 7 shards") != std::string::npos);
  o.dry_run = true; posted.clear();
  CHECK(gc::gc_worker(g.env, g.cfg, g.cfg.workers[0], o).trees_note.find("would") != std::string::npos && posted.empty());
}

TEST(the_dispatchers_own_host_lists_old_unused_candidates_and_removes_only_with_yes) {
  TmpDir td;
  std::string root = td.path + "/obr", scratch = td.path + "/scratch";
  system(("mkdir -p " + root + "/aaa111 " + root + "/bbb222 " + root + "/ccc333 " + root + "/install " + scratch + "/oldtree " + scratch + "/newtree " + scratch + "/usedtree").c_str());
  { std::ofstream(root + "/aaa111/DO_NOT_BUILD_HERE") << td.path << "/gone-worktree\n"; }          // workspace gone, old: a candidate
  { std::ofstream(root + "/bbb222/DO_NOT_BUILD_HERE") << td.path << "/obr\n"; }                    // workspace exists: kept
  { std::ofstream(root + "/ccc333/DO_NOT_BUILD_HERE") << td.path << "/gone-two\n"; }               // gone, but a process names it
  { std::ofstream(root + "/aaa111/file") << std::string(4096, 'x'); }
  auto old = fs::file_time_type::clock::now() - std::chrono::hours(48);
  for (const char* p : {"/aaa111", "/ccc333", "/bbb222"}) fs::last_write_time(root + p, old);
  for (const char* p : {"/oldtree", "/usedtree"}) fs::last_write_time(scratch + p, old);
  gc::LocalOptions lo;
  lo.output_user_root = root; lo.scratch_dirs = {scratch};
  lo.ps_output = "/usr/bin/java ... --output_base=" + root + "/ccc333 ... " + scratch + "/usedtree/x\n";
  auto c = gc::local_candidates(lo);
  std::set<std::string> got;
  for (const auto& x : c) got.insert(fs::path(x.path).filename().string());
  CHECK((got == std::set<std::string>{"aaa111", "oldtree"}));               // not newtree (young), not bbb222 (live), not ccc333 or usedtree (in use), not install
  CHECK(fs::exists(root + "/aaa111") && fs::exists(scratch + "/oldtree"));  // listing removes nothing
  lo.yes = true;
  gc::local_candidates(lo);
  CHECK(!fs::exists(root + "/aaa111") && !fs::exists(scratch + "/oldtree") && fs::exists(root + "/ccc333") && fs::exists(scratch + "/newtree"));
}

TEST(du_and_rm_errors_on_the_worker_are_warnings_the_listing_stays_usable_and_readonly_trees_are_made_writable) {
  Rig g;
  auto base = g.env.rsh_fn;
  g.env.rsh_fn = [&](const Worker& w, const std::string& s, const std::string* in) {
    if (s.find("NOW $(date") != std::string::npos) {       // a du racing with an rm: stderr noise, a non-zero exit, an entry without a size
      ExecResult r; r.rc = 1; r.err = "du: fs15/x/geom_stripe: No such file or directory\n";
      r.out = "NOW " + std::to_string(kNow) + "\nDF /dev/x 2000000 1000000 1000000 50% /\nENT\trbgone\t" + std::to_string(kNow - 90000) + "\t\n" + Rig::ent("rb1", 99990, 10) + Rig::ent("rb2", 99991, 10) + Rig::ent("rb3", 99992, 10);
      return r;
    }
    if (s.find("rm -rf --") != std::string::npos) { g.removed_cmd = s; ExecResult r; r.rc = 1; r.out = "rm: fa37/x/libtinfow.so: Permission denied\n"; return r; }
    return base(w, s, in);
  };
  gc::Options o; o.trees = false;
  gc::Result r = gc::gc_worker(g.env, g.cfg, g.cfg.workers[0], o);
  CHECK(r.error.empty());                                  // never a reason to give up on (or exclude) the worker
  CHECK(!r.removed.empty());
  CHECK(g.removed_cmd.find("chmod -R u+w --") != std::string::npos && g.removed_cmd.find("rm -rf --") != std::string::npos);   // Bazel leaves read-only trees
  CHECK(r.trees_note.find("could not be removed") != std::string::npos);
}

TEST_MAIN()
