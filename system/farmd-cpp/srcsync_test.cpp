// SPDX-License-Identifier: BSD-2-Clause
// Source shards (srcsync.cpp, srcsync_service.cpp): a commit is cut into content-addressed shards, uploaded only where the store lacks them, and a
// worker assembles the identical tree. Ported from scripts/fleet/srcsync_test.py. Real git, real files, a directory store or the in-process S3
// server as the store, and small in-process HTTP servers standing in for mesh members and the local farmd's task list.
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <fstream>
#include <set>

#include "api.hpp"
#include "auth.hpp"
#include "fake_s3.hpp"
#include "farm_exec.hpp"
#include "mesh.hpp"
#include "sha256.hpp"
#include "srcsync.hpp"
#include "srcsync_service.hpp"
#include "testutil.hpp"

using namespace tu;
using namespace farmd;

namespace {

std::string sh(const std::string& script) {
  ExecResult r = exec_capture({"sh", "-c", script});
  if (r.rc != 0) throw std::runtime_error("sh failed: " + script + ": " + r.err);
  return r.out;
}
std::string trimmed(std::string s) { while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back(); return s; }

void put_file(const std::string& root, const std::string& path, const std::string& text) {
  size_t slash = path.rfind('/');
  if (slash != std::string::npos) sh("mkdir -p " + sh_quote(root + "/" + path.substr(0, slash)));
  std::ofstream f(root + "/" + path, std::ios::binary);
  f << text;
}

struct Repo {
  TmpDir td;
  std::string dir = td.path + "/repo";
  Repo() {
    sh("mkdir -p " + dir + " && git -C " + dir + " init -q");
    put_file(dir, "README", "root\n");
    put_file(dir, "pkgs/INDEX", "loose in pkgs\n");
    put_file(dir, "pkgs/audio/INDEX", "loose in a category\n");
    put_file(dir, "pkgs/audio/lame/BUILD.bazel", "lame\n");
    put_file(dir, "pkgs/audio/lame/src/lame.c", "int main(){}\n");
    put_file(dir, "pkgs/devel/gmake/BUILD.bazel", "gmake\n");
    put_file(dir, "system/farmd/farmd.cpp", "farmd\n");
    put_file(dir, "tools/x.sh", "#!/bin/sh\n");
    put_file(dir, "docs/" + std::string(60, 'd') + "/" + std::string(60, 'e') + "/long-name.md", "a path longer than a ustar name field\n");
    sh("chmod 755 " + dir + "/tools/x.sh && ln -s ../README " + dir + "/tools/link-to-readme");
    commit("one");
  }
  std::string git(const std::string& args) { return trimmed(sh("git -C " + dir + " " + args)); }
  std::string commit(const std::string& msg) { git("add -A"); git("-c user.email=t@example.com -c user.name=t commit -q -m " + msg); return git("rev-parse HEAD"); }
  void write(const std::string& path, const std::string& text) { put_file(dir, path, text); }
};

// Every file of a tree with its content and executable bit, as one text; the markers a sync writes are left out.
std::string listing(const std::string& root) {
  return sh("cd " + sh_quote(root) + " && find . \\( -name .synced -o -name .shards.json -o -name '.loose-*' -o -name .nested \\) -prune -o \\( -type f -o -type l \\) -print | LC_ALL=C sort | "
            "while read f; do if [ -L \"$f\" ]; then echo \"$f -> $(readlink \"$f\")\"; else echo \"$f $(test -x \"$f\" && echo x || echo -) $(sha256sum < \"$f\" | cut -c1-16)\"; fi; done");
}
std::string expected(Repo& r, const std::string& commit) {
  std::string d = r.td.path + "/want-" + commit.substr(0, 8);
  sh("mkdir -p " + d + " && git -C " + r.dir + " archive " + commit + " | tar -x -C " + d);
  return listing(d);
}

struct Worker {
  std::string cache, root;
  Worker(TmpDir& td, const std::string& name) : cache(td.path + "/" + name + "/shards"), root(td.path + "/" + name) {}
  std::string tree(const std::string& n) const { return root + "/" + n; }
};

Json urls_for(const Json& manifest, srcsync::Store& store) { return srcsync::with_urls(manifest, store, {}); }
std::set<std::string> shard_files(const std::string& store) {
  std::set<std::string> s;
  std::string out = sh("ls " + sh_quote(store + "/shards") + " 2>/dev/null; true");
  size_t i = 0;
  while (i < out.size()) { size_t j = out.find('\n', i); if (j == std::string::npos) j = out.size(); if (j > i) s.insert(out.substr(i, j - i)); i = j + 1; }
  return s;
}
std::map<std::string, std::string> by_path(const Json& m) {
  std::map<std::string, std::string> r;
  for (const auto& e : m.get("shards").arr()) r[e.get("path").str()] = e.get("sha256").str();
  return r;
}
srcsync::FetchOptions opts(const std::string& dest, const std::string& cache, const std::string& base = "") {
  srcsync::FetchOptions o;
  o.dest = dest; o.cache = cache; o.base = base;
  return o;
}
bool exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
std::string error_of(const std::function<void()>& f) { try { f(); } catch (const std::exception& e) { return e.what(); } return ""; }

}  // namespace

TEST(shards_follow_the_layout) {
  using srcsync::shard_of;
  CHECK_EQ(shard_of("pkgs/audio/lame/src/lame.c"), std::string("pkgs/audio/lame"));
  CHECK_EQ(shard_of("pkgs/audio/INDEX"), std::string("pkgs/."));
  CHECK_EQ(shard_of("pkgs/INDEX"), std::string("pkgs/."));
  CHECK_EQ(shard_of("system/farmd/farmd.cpp"), std::string("system"));
  CHECK_EQ(shard_of("README"), std::string("."));
}

TEST(the_gzip_is_the_one_the_python_tool_wrote) {
  // Pinned against Python's gzip.compress(b"hello shard\n" * 1000, 6, mtime=0): a shard cut here has the bytes, hence the name, of one cut there.
  std::string data;
  for (int i = 0; i < 1000; i++) data += "hello shard\n";
  srcsync::set_gzip_os(255);
  std::string gz = srcsync::gzip_bytes(data);
  CHECK_EQ(gz.size(), 75u);
  CHECK_EQ(hex_of(gz.substr(0, 10)), std::string("1f8b08000000000000ff"));
  CHECK_EQ(sha256_hex(gz), std::string("bbe6129c2d867d5b46abc0ebc4ad3be95fdea0b0bcfcf3ef69917647237c444f"));
  srcsync::set_gzip_os(3);   // what `gzip -n` and Python 3.12 write
  CHECK_EQ(hex_of(srcsync::gzip_bytes(data).substr(0, 10)), std::string("1f8b0800000000000003"));
  srcsync::set_gzip_os(255);
  TmpDir td;
  put_file(td.path, "a.gz", gz);
  CHECK_EQ(sh("gzip -dc " + td.path + "/a.gz | wc -c"), std::string("12000\n"));
}

TEST(publishing_twice_gives_the_same_shards_and_uploads_nothing_new) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto s1 = srcsync::make_dir_store(r.td.path + "/store1");
  auto s2 = srcsync::make_dir_store(r.td.path + "/store2");
  Json m1 = srcsync::publish(r.dir, c1, *s1, r.td.path + "/c1");
  Json m2 = srcsync::publish(r.dir, c1, *s2, r.td.path + "/c2");   // another cache, another store: cut again from scratch
  CHECK_EQ(by_path(m1), by_path(m2));
  CHECK_EQ(m1.get("commit").str(), c1);
  CHECK_EQ(shard_files(r.td.path + "/store1"), shard_files(r.td.path + "/store2"));
  auto p = by_path(m1);
  CHECK(p.count(".") && p.count("pkgs/.") && p.count("pkgs/audio/lame") && p.count("pkgs/devel/gmake") && p.count("system") && p.count("tools") && p.count("docs"));
  CHECK_EQ(p.size(), 7u);   // ., pkgs/. (both INDEX files), lame, gmake, system, tools, docs
  CHECK(s1->exists("manifests/" + c1 + ".json"));
  // the manifest in the store parses back to what publish returned
  Json stored;
  std::string err;
  CHECK(Json::parse(s1->get("manifests/" + c1 + ".json"), &stored, &err));
  CHECK_EQ(by_path(stored), p);
  // the same commit again with the same cache: the shards are in the store, nothing is cut or sent
  std::vector<std::string> log;
  srcsync::publish(r.dir, c1, *s1, r.td.path + "/c1", 8, [&](const std::string& m) { log.push_back(m); });
  CHECK(log.empty());
}

TEST(a_worker_gets_the_identical_tree_and_modes) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  Worker w(r.td, "w1");
  Json st = srcsync::fetch(urls_for(m, *store), opts(w.tree("t1"), w.cache));
  CHECK_EQ(st.get("fetched").as_int(), static_cast<long long>(m.get("shards").arr().size()));
  CHECK_EQ(listing(w.tree("t1")), expected(r, c1));
  CHECK(access((w.tree("t1") + "/tools/x.sh").c_str(), X_OK) == 0);
  CHECK(exists(w.tree("t1") + "/.synced"));
  CHECK(exists(w.tree("t1") + "/.shards.json"));
  CHECK(!exists(w.tree("t1") + ".partial"));
  Json sj;
  std::string err;
  CHECK(Json::parse(sh("cat " + w.tree("t1") + "/.shards.json"), &sj, &err));
  CHECK_EQ(sj.obj().size(), m.get("shards").arr().size());
  // a second assembly from the same cache fetches nothing
  Json st2 = srcsync::fetch(urls_for(m, *store), opts(w.tree("t1b"), w.cache));
  CHECK_EQ(st2.get("fetched").as_int(), 0);
  CHECK_EQ(st2.get("cached").as_int(), static_cast<long long>(m.get("shards").arr().size()));
}

TEST(a_new_commit_uploads_and_moves_only_what_changed) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m1 = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  Worker w(r.td, "w1");
  srcsync::fetch(urls_for(m1, *store), opts(w.tree("t1"), w.cache));
  r.write("pkgs/audio/lame/src/lame.c", "int main(){return 1;}\n");   // one package
  r.write("README", "root changed\n");                                  // the loose shard
  std::string c2 = r.commit("two");
  auto before = shard_files(r.td.path + "/store");
  Json m2 = srcsync::publish(r.dir, c2, *store, r.td.path + "/pub");
  auto after = shard_files(r.td.path + "/store");
  CHECK_EQ(after.size() - before.size(), 2u);   // the lame shard and the root files shard: everything else is the same bytes
  auto p1 = by_path(m1), p2 = by_path(m2);
  std::vector<std::string> changed;
  for (const auto& kv : p2) if (p1[kv.first] != kv.second) changed.push_back(kv.first);
  CHECK_EQ(changed, (std::vector<std::string>{".", "pkgs/audio/lame"}));
  Json st = srcsync::fetch(urls_for(m2, *store), opts(w.tree("t2"), w.cache, w.tree("t1")));
  CHECK_EQ(st.get("fetched").as_int(), 2);
  CHECK_EQ(st.get("reused").as_int(), static_cast<long long>(m2.get("shards").arr().size()) - 2);
  CHECK_EQ(listing(w.tree("t2")), expected(r, c2));
  // the base tree is untouched: its files were hard-linked, and a changed shard is replaced, never written into
  CHECK_EQ(trimmed(sh("cat " + w.tree("t1") + "/README")), std::string("root"));
  CHECK_EQ(trimmed(sh("cat " + w.tree("t1") + "/pkgs/audio/lame/src/lame.c")), std::string("int main(){}"));
  CHECK_EQ(listing(w.tree("t1")), expected(r, c1));
  struct stat a, b;
  CHECK(stat((w.tree("t1") + "/system/farmd/farmd.cpp").c_str(), &a) == 0 && stat((w.tree("t2") + "/system/farmd/farmd.cpp").c_str(), &b) == 0);
  CHECK(a.st_ino == b.st_ino);   // carried over by hard link
  CHECK(exists(w.tree("t2") + "/.synced"));
}

TEST(a_label_names_its_shard_and_a_working_set_always_has_the_loose_shards) {
  std::string pkg;
  CHECK(srcsync::package_of_label("//pkgs/ftp/curl:curl", &pkg));
  CHECK_EQ(pkg, std::string("pkgs/ftp/curl"));
  CHECK(srcsync::package_of_label("//:world", &pkg));
  CHECK_EQ(pkg, std::string(""));
  CHECK(!srcsync::package_of_label("@bazel_tools//tools/cpp:toolchain", &pkg));
  CHECK_EQ(srcsync::shard_of_package("pkgs/kernel/core/contrib/zlib"), std::string("pkgs/kernel/core"));
  CHECK_EQ(srcsync::shard_of_package("build/rules"), std::string("build"));
  CHECK_EQ(srcsync::shard_of_package("pkgs/audio"), std::string("pkgs/."));
  CHECK_EQ(srcsync::shard_of_package(""), std::string("."));
  {
    srcsync::ShardMap v1(std::set<std::string>{"pkgs/ftp/curl", "build", "system"});
    CHECK_EQ(v1.working_set({"pkgs/ftp/curl", "pkgs/ftp/curl", "build/rules"}), (std::set<std::string>{".", "pkgs/.", "pkgs/ftp/curl", "build"}));
  }
}

TEST(a_tree_can_be_assembled_on_demand_and_grown_shard_by_shard) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  Worker w(r.td, "w1");
  // only the working set of one package: its shard and the loose ones travel, nothing else is taken from the store
  auto o = opts(w.tree("t1"), w.cache);
  o.only = srcsync::ShardMap(m).working_set({"pkgs/audio/lame"});
  Json st = srcsync::fetch(urls_for(m, *store), o);
  CHECK_EQ(st.get("fetched").as_int(), 3);
  CHECK(st.get("partial").as_bool());
  CHECK_EQ(st.get("present").as_int(), 3);
  CHECK(st.get("fetched_bytes").as_int() > 0);
  CHECK(exists(w.tree("t1") + "/pkgs/audio/lame/src/lame.c") && exists(w.tree("t1") + "/README") && exists(w.tree("t1") + "/pkgs/INDEX"));
  CHECK(!exists(w.tree("t1") + "/system") && !exists(w.tree("t1") + "/pkgs/devel"));
  CHECK(exists(w.tree("t1") + "/.synced-partial") && !exists(w.tree("t1") + "/.synced"));   // nothing that wants a whole tree takes it for one
  CHECK_EQ(shard_files(w.cache).size(), 0u);   // (the cache is not the store: count its own files)
  CHECK_EQ(trimmed(sh("ls " + sh_quote(w.cache) + " | wc -l")), std::string("3"));
  // grow it: one more package; what is there stays the same files (no rewrite), nothing already held is fetched again
  struct stat before, after;
  CHECK(stat((w.tree("t1") + "/pkgs/audio/lame/src/lame.c").c_str(), &before) == 0);
  auto e = opts(w.tree("t1"), w.cache);
  e.extend = true;
  e.only = srcsync::ShardMap(m).working_set({"pkgs/audio/lame", "pkgs/devel/gmake"});
  Json g = srcsync::fetch(urls_for(m, *store), e);
  CHECK_EQ(g.get("added").as_int(), 1);
  CHECK_EQ(g.get("fetched").as_int(), 1);
  CHECK_EQ(g.get("present").as_int(), 4);
  CHECK(exists(w.tree("t1") + "/pkgs/devel/gmake/BUILD.bazel"));
  CHECK(stat((w.tree("t1") + "/pkgs/audio/lame/src/lame.c").c_str(), &after) == 0 && before.st_ino == after.st_ino);
  Json again = srcsync::fetch(urls_for(m, *store), e);   // idempotent
  CHECK_EQ(again.get("added").as_int(), 0);
  CHECK_EQ(again.get("fetched").as_int(), 0);
  CHECK_EQ(again.get("fetched_bytes").as_int(), 0);
  CHECK(exists(w.tree("t1") + "/.synced-partial"));
  // everything: the tree is whole, identical to the commit, and says so
  auto all = opts(w.tree("t1"), w.cache);
  all.extend = true;
  Json whole = srcsync::fetch(urls_for(m, *store), all);
  CHECK(!whole.get("partial").as_bool());
  CHECK(exists(w.tree("t1") + "/.synced") && !exists(w.tree("t1") + "/.synced-partial"));
  CHECK_EQ(listing(w.tree("t1")), expected(r, c1));
  // a request that names only the entries it needs, and the commit's shard count, extends the same way and keeps what the tree holds
  {
    auto o2 = opts(w.tree("t2"), w.cache);
    o2.only = srcsync::ShardMap(m).working_set({"pkgs/audio/lame"});
    srcsync::fetch(urls_for(m, *store), o2);
    Json small = Json::object(), list = Json::array();
    Json with = urls_for(m, *store);   // a named value: a range-for over a temporary's member reads freed memory
    for (const auto& e : with.get("shards").arr()) if (e.get("path").str() == "pkgs/devel/gmake") list.push(e);
    small["shards"] = list;
    small["total"] = static_cast<long long>(m.get("shards").arr().size());
    auto e2 = opts(w.tree("t2"), w.cache);
    e2.extend = true;
    e2.only.insert("pkgs/devel/gmake");
    Json r2 = srcsync::fetch(small, e2);
    CHECK_EQ(r2.get("added").as_int(), 1);
    CHECK_EQ(r2.get("present").as_int(), 4);   // the three it had and the new one
    CHECK_EQ(r2.get("total").as_int(), static_cast<long long>(m.get("shards").arr().size()));
    CHECK(r2.get("partial").as_bool());
    std::string held = trimmed(sh("cat " + w.tree("t2") + "/.shards.json"));
    CHECK(held.find("pkgs/audio/lame") != std::string::npos && held.find("pkgs/devel/gmake") != std::string::npos);
  }
  // a bad extension target is refused, and a stale stage directory is not left behind
  CHECK(!error_of([&] { auto b = opts(w.tree("none"), w.cache); b.extend = true; srcsync::fetch(urls_for(m, *store), b); }).empty());
  CHECK(!exists(w.tree("t1") + ".stage" + std::to_string(getpid())));
}

TEST(a_new_commit_on_a_partial_base_carries_what_is_unchanged_and_wants_only_its_set) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m1 = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  Worker w(r.td, "w1");
  auto o = opts(w.tree("t1"), w.cache);
  o.only = srcsync::ShardMap(m1).working_set({"pkgs/audio/lame", "pkgs/devel/gmake"});
  srcsync::fetch(urls_for(m1, *store), o);
  r.write("pkgs/audio/lame/src/lame.c", "int main(){return 1;}\n");
  std::string c2 = r.commit("two");
  Json m2 = srcsync::publish(r.dir, c2, *store, r.td.path + "/pub");
  auto n = opts(w.tree("t2"), w.cache, w.tree("t1"));
  n.only = srcsync::ShardMap(m2).working_set({"pkgs/audio/lame"});
  Json st = srcsync::fetch(urls_for(m2, *store), n);
  CHECK_EQ(st.get("fetched").as_int(), 1);   // the changed package; the loose shards are unchanged, gmake rides along by hard link
  CHECK_EQ(trimmed(sh("cat " + w.tree("t2") + "/pkgs/audio/lame/src/lame.c")), std::string("int main(){return 1;}"));
  CHECK(exists(w.tree("t2") + "/pkgs/devel/gmake/BUILD.bazel"));
  CHECK(!exists(w.tree("t2") + "/system"));
  CHECK(exists(w.tree("t2") + "/.synced-partial") && !exists(w.tree("t2") + "/.synced"));
  // a full assembly on the partial base completes it and fetches only what the base lacks
  Json full = srcsync::fetch(urls_for(m2, *store), opts(w.tree("t3"), w.cache, w.tree("t2")));
  CHECK(exists(w.tree("t3") + "/.synced") && !exists(w.tree("t3") + "/.synced-partial"));
  CHECK_EQ(listing(w.tree("t3")), expected(r, c2));
  CHECK(full.get("reused").as_int() >= 4);
}

TEST(a_deleted_file_and_a_deleted_package_disappear) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m1 = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  Worker w(r.td, "w1");
  srcsync::fetch(urls_for(m1, *store), opts(w.tree("t1"), w.cache));
  r.git("rm -q -r pkgs/devel/gmake pkgs/audio/INDEX");
  r.write("README", "changed too\n");
  std::string c2 = r.commit("rm");
  Json m2 = srcsync::publish(r.dir, c2, *store, r.td.path + "/pub");
  srcsync::fetch(urls_for(m2, *store), opts(w.tree("t2"), w.cache, w.tree("t1")));
  CHECK_EQ(listing(w.tree("t2")), expected(r, c2));
  CHECK(!exists(w.tree("t2") + "/pkgs/devel/gmake"));
  CHECK(!exists(w.tree("t2") + "/pkgs/audio/INDEX"));
  CHECK(exists(w.tree("t1") + "/pkgs/devel/gmake/BUILD.bazel"));   // still in the base
  // a shard that vanished from the manifest altogether (the whole loose-pkgs shard) is gone as well
  r.git("rm -q pkgs/INDEX");
  std::string c3 = r.commit("rm2");
  Json m3 = srcsync::publish(r.dir, c3, *store, r.td.path + "/pub");
  srcsync::fetch(urls_for(m3, *store), opts(w.tree("t3"), w.cache, w.tree("t2")));
  CHECK_EQ(listing(w.tree("t3")), expected(r, c3));
}

TEST(a_wrong_shard_is_refused_and_a_dead_peer_is_skipped) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  Worker w(r.td, "w2");
  // the dead peer costs a failed attempt, the store answers
  Json mm = m;
  Json list = Json::array();
  for (const auto& e : m.get("shards").arr()) {
    Json c = e;
    c["urls"] = Json(Json::Arr{Json("http://127.0.0.1:1/" + e.get("sha256").str()), Json(store->url("shards/" + e.get("sha256").str(), 0))});
    list.push(c);
  }
  mm["shards"] = list;
  srcsync::fetch(mm, opts(w.tree("t"), w.cache));
  CHECK(exists(w.tree("t") + "/.synced"));
  // the store now serves the wrong bytes for one shard: refused, and nothing wrong ends up in the cache
  std::string sha = m.get("shards").arr()[0].get("sha256").str();
  put_file(r.td.path + "/store/shards", sha, "not the shard");
  Worker w3(r.td, "w3");
  std::string what = error_of([&] { srcsync::fetch(urls_for(m, *store), opts(w3.tree("t"), w3.cache)); });
  CHECK(what.find("cannot fetch shard " + sha.substr(0, 12)) != std::string::npos);
  CHECK(what.find("digest mismatch") != std::string::npos);
  CHECK(!exists(w3.cache + "/" + sha));
  CHECK(!exists(w3.tree("t")));
}

namespace {
// What farmd serves for the mesh: POST /v1/mesh/src names itself as the holder of every shard asked for, GET /v1/src/<sha256> the shard from its cache.
struct FakeMember {
  std::string cache;
  std::atomic<int> asked{0}, served{0};
  std::unique_ptr<HttpServer> srv;
  std::string url;
  explicit FakeMember(std::string c) : cache(std::move(c)) {
    srv.reset(new HttpServer([this](const Request& rq) {
      Response r;
      if (rq.method == "POST" && rq.path == "/v1/mesh/src") {
        ++asked;
        Json b, holders = Json::object();
        std::string err;
        Json::parse(rq.body, &b, &err);
        for (const auto& s : b.get("sha").arr()) holders[s.str()] = Json(Json::Arr{Json(url)});
        r.body = Json(Json::Obj{{"holders", holders}}).dump();
        return r;
      }
      if (rq.method == "GET" && rq.path.rfind("/v1/src/", 0) == 0) {
        std::ifstream f(cache + "/" + rq.path.substr(8), std::ios::binary);
        if (!f) { r.status = 404; return r; }
        std::stringstream ss;
        ss << f.rdbuf();
        r.body = ss.str();
        ++served;
        return r;
      }
      r.status = 404;
      return r;
    }));
    std::string err;
    srv->listen_tcp("127.0.0.1:0", &err);
    srv->start();
    url = "http://127.0.0.1:" + std::to_string(srv->port());
  }
};
}  // namespace

TEST(shards_come_from_the_mesh_members_that_announce_them_before_the_store) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  size_t n = m.get("shards").arr().size();
  Worker holder(r.td, "holder");
  srcsync::fetch(urls_for(m, *store), opts(holder.tree("t"), holder.cache));   // this worker now holds every shard
  FakeMember member(holder.cache);
  sh("rm -rf " + r.td.path + "/store/shards");   // the store has nothing left: only the mesh can answer
  // the farmd named first does not answer: the next one is asked
  {
    Worker joiner(r.td, "joiner");
    srcsync::FetchOptions o = opts(joiner.tree("t"), joiner.cache);
    o.mesh = {"http://127.0.0.1:1", member.url};
    Json st = srcsync::fetch(urls_for(m, *store), o);
    CHECK_EQ(st.get("mesh").as_int(), static_cast<long long>(n));
    CHECK_EQ(st.get("peer").as_int(), static_cast<long long>(n));
    CHECK_EQ(st.get("store").as_int(), 0);
    CHECK_EQ(member.served.load(), static_cast<int>(n));
    CHECK(exists(joiner.tree("t") + "/.synced"));
    CHECK_EQ(listing(joiner.tree("t")), expected(r, c1));
  }
  // the node's own holder table (farmd) is asked before any other farmd, and no HTTP call is made for it
  {
    Worker joiner(r.td, "joiner2");
    int asked = member.asked.load();
    srcsync::FetchOptions o = opts(joiner.tree("t"), joiner.cache);
    o.holders = [&](const std::set<std::string>& shas) {
      std::map<std::string, std::vector<std::string>> h;
      for (const auto& s : shas) h[s] = {member.url};
      return h;
    };
    Json st = srcsync::fetch(urls_for(m, *store), o);
    CHECK_EQ(st.get("mesh").as_int(), static_cast<long long>(n));
    CHECK_EQ(st.get("store").as_int(), 0);
    CHECK_EQ(member.asked.load(), asked);
  }
  // with the store back, a shard no member announces still comes from the store
  {
    Json m2 = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub-fresh");   // uploads every shard again
    Worker joiner(r.td, "joiner3");
    srcsync::FetchOptions o = opts(joiner.tree("t"), joiner.cache);
    o.holders = [](const std::set<std::string>&) { return std::map<std::string, std::vector<std::string>>(); };
    Json st = srcsync::fetch(urls_for(m2, *store), o);
    CHECK_EQ(st.get("store").as_int(), static_cast<long long>(n));
    CHECK_EQ(st.get("mesh").as_int(), 0);
  }
}

TEST(an_archive_cannot_write_outside_the_tree_and_long_names_and_links_survive) {
  // a hand-made ustar with a member named ../evil
  auto header = [](const std::string& name, char type, const std::string& link, size_t size) {
    std::string h(512, '\0');
    auto put = [&](size_t off, const std::string& s) { h.replace(off, s.size(), s); };
    put(0, name); put(100, "0000644"); put(108, "0000000"); put(116, "0000000");
    char buf[16];
    snprintf(buf, sizeof buf, "%011zo", size); put(124, buf);
    put(136, "00000000000"); put(148, "        "); h[156] = type; put(157, link); put(257, "ustar"); put(263, "00");
    unsigned sum = 0;
    for (unsigned char c : h) sum += c;
    snprintf(buf, sizeof buf, "%06o", sum); put(148, buf); h[154] = '\0'; h[155] = ' ';
    return h;
  };
  TmpDir td;
  std::string tar = header("../evil", '0', "", 4) + "evil" + std::string(508, '\0') + std::string(1024, '\0');
  std::string what = error_of([&] { srcsync::extract_tgz(srcsync::gzip_bytes(tar), td.path + "/root"); });
  CHECK(what.find("unsafe path") != std::string::npos);
  CHECK(!exists(td.path + "/evil"));
  // a symlink in the way is not followed
  std::string tar2 = header("a", '2', "/etc", 0) + header("a/passwd", '0', "", 1) + "x" + std::string(511, '\0') + std::string(1024, '\0');
  what = error_of([&] { srcsync::extract_tgz(srcsync::gzip_bytes(tar2), td.path + "/root2"); });
  CHECK(what.find("unsafe path") != std::string::npos);
  // a damaged stream is an error, not a half tree taken for a whole one
  std::string gz = srcsync::gzip_bytes(header("f", '0', "", 4) + "data" + std::string(508, '\0') + std::string(1024, '\0'));
  what = error_of([&] { srcsync::extract_tgz(gz.substr(0, gz.size() / 2), td.path + "/root3"); });
  CHECK(!what.empty());
  what = error_of([&] { srcsync::extract_tgz("not gzip at all", td.path + "/root4"); });
  CHECK(!what.empty());
  // names of the members come back in order, directories not among them
  auto names = srcsync::extract_tgz(gz, td.path + "/root5");
  CHECK_EQ(names, (std::vector<std::string>{"f"}));
  CHECK_EQ(trimmed(sh("cat " + td.path + "/root5/f")), std::string("data"));
}

TEST(gc_keeps_the_newest_trees_and_the_shards_they_use) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  Worker w(r.td, "g");
  std::string farm = w.root + "/farm";
  sh("mkdir -p " + farm);
  for (int i = 0; i < 4; i++) {
    std::string dest = farm + "/t" + std::to_string(i);
    srcsync::fetch(urls_for(m, *store), opts(dest, w.cache));
    sh("touch -d @" + std::to_string(1000 + i) + " " + dest + "/.shards.json");
  }
  put_file(w.cache, std::string(64, '0'), "unused");
  sh("touch -d @1 " + w.cache + "/" + std::string(64, '0'));   // old and referenced by nothing
  put_file(w.cache, std::string(64, '1'), "fresh unused");     // young: a fetch may be in flight
  put_file(w.cache, "something-else", "not a shard");
  srcsync::GcOptions o;
  o.farm_dir = farm; o.cache = w.cache; o.keep = 2;
  Json res = srcsync::gc(o);
  CHECK_EQ(sh("ls " + farm), std::string("t2\nt3\n"));
  CHECK_EQ(res.get("trees_removed").as_int(), 2);
  CHECK(!exists(w.cache + "/" + std::string(64, '0')));
  CHECK(exists(w.cache + "/" + std::string(64, '1')));
  CHECK(exists(w.cache + "/something-else"));
  for (const auto& e : m.get("shards").arr()) CHECK(exists(w.cache + "/" + e.get("sha256").str()));
}

TEST(gc_keeps_a_tree_a_running_task_builds_in) {
  TmpDir td;
  std::string farm = td.path + "/busy/farm";
  const char* names[] = {"old_busy", "old_idle", "new1", "new2"};
  for (int i = 0; i < 4; i++) {
    sh("mkdir -p " + farm + "/" + names[i] + " && touch -d @" + std::to_string(1000 + i) + " " + farm + "/" + names[i] + "/.synced");
  }
  // the workspace is an argument of the task, or a path inside its script
  Json tasks = J("{\"tasks\":[{\"state\":\"running\",\"args\":[\"" + farm + "/old_busy\",\"--output_user_root=/x\",\"build\"]},"
                 "{\"state\":\"queued\",\"args\":[\"cd " + farm + "/old_idle && bazel test //...\"]},"
                 "{\"state\":\"succeeded\",\"args\":[\"" + farm + "/new1\"]},"
                 "{\"state\":\"running\",\"args\":[\"/elsewhere/old_idle\"]}]}");
  auto busy = srcsync::busy_trees(farm, tasks);
  CHECK_EQ(busy, (std::set<std::string>{"old_busy", "old_idle"}));
  srcsync::GcOptions o;
  o.farm_dir = farm; o.cache = td.path + "/shards"; o.keep = 2;
  o.busy = {"old_busy"};
  std::vector<std::string> log;
  o.log = [&](const std::string& m) { log.push_back(m); };
  srcsync::gc(o);
  CHECK_EQ(sh("ls " + farm), std::string("new1\nnew2\nold_busy\n"));
  bool kept = false;
  for (const auto& l : log) if (l.find("kept tree old_busy") != std::string::npos) kept = true;
  CHECK(kept);
}

TEST(gc_keeps_a_tree_a_script_argument_names_in_any_spelling_and_a_young_tree) {
  CHECK(srcsync::mentions_tree("cd $HOME/bz/farm/cb94a8e771fb && export PATH=/x && bazel build //...", "cb94a8e771fb"));
  CHECK(srcsync::mentions_tree("cd ~/bz/farm/cb94a8e771fb && bazel", "cb94a8e771fb"));
  CHECK(srcsync::mentions_tree("cd ${HOME}/bz/farm/cb94a8e771fb; bazel", "cb94a8e771fb"));
  CHECK(srcsync::mentions_tree("/home/u/bz/farm/cb94a8e771fb", "cb94a8e771fb"));
  CHECK(srcsync::mentions_tree("--workspace=/home/u/bz/farm/cb94a8e771fb/pkgs", "cb94a8e771fb"));
  CHECK(!srcsync::mentions_tree("cd $HOME/bz/farm/cb94a8e771fbX", "cb94a8e771fb"));   // another name that starts the same
  CHECK(!srcsync::mentions_tree("echo cb94a8e771fb", "cb94a8e771fb"));                 // not a path component
  CHECK(!srcsync::mentions_tree("cd $HOME/bz/farm/aaaaaaaaaaaa", "cb94a8e771fb"));
  TmpDir td;
  std::string farm = td.path + "/bz/farm";
  const char* names[] = {"cb94a8e771fb", "111111111111", "222222222222", "333333333333", "444444444444"};
  for (int i = 0; i < 5; i++) sh("mkdir -p " + farm + "/" + names[i] + " && touch -d @" + std::to_string(1000 + i) + " " + farm + "/" + names[i] + "/.synced");
  sh("mkdir -p " + farm + "/555555555555 && touch " + farm + "/555555555555/.synced");   // assembled just now: the newest two are 5 and 4
  srcsync::GcOptions o;
  o.farm_dir = farm; o.cache = td.path + "/shards"; o.keep = 1;
  // a farm driver's task: ONE script argument, with $HOME and the tree name inside; a queued one counts the same
  o.task_args = {"cd $HOME/bz/farm/cb94a8e771fb && export PATH=/usr/local/bin:$PATH && bazel --output_user_root=$HOME/bz/farm-out/x test //...",
                 "cd ~/bz/farm/222222222222 && bazel build //..."};
  srcsync::gc(o);
  CHECK_EQ(sh("ls " + farm), std::string("222222222222\n555555555555\ncb94a8e771fb\n"));   // the two named, and the newest; 1111.. 3333.. 4444.. are gone
  // a tree younger than min_age is kept even when nothing names it and it is not among the newest
  o.task_args.clear();
  sh("mkdir -p " + farm + "/666666666666 && touch " + farm + "/666666666666/.synced");
  sh("mkdir -p " + farm + "/777777777777 && touch " + farm + "/777777777777/.synced");
  o.keep = 1;
  o.min_age = 1800;
  srcsync::gc(o);
  CHECK(exists(farm + "/666666666666") && exists(farm + "/777777777777") && exists(farm + "/555555555555"));
  CHECK(!exists(farm + "/222222222222") && !exists(farm + "/cb94a8e771fb"));   // old and unnamed now
}

TEST(publishing_to_an_s3_store_uploads_missing_shards_once_and_writes_the_manifest) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  FakeS3 s3;
  auto store = srcsync::make_s3_store(s3.options());
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  size_t n = m.get("shards").arr().size();
  int puts = s3.puts.load();
  CHECK_EQ(static_cast<size_t>(puts), n + 1);   // every shard, and the manifest
  CHECK(s3.objects.count("manifests/" + c1 + ".json") == 1);
  for (const auto& e : m.get("shards").arr()) CHECK_EQ(sha256_hex(s3.objects["shards/" + e.get("sha256").str()]), e.get("sha256").str());
  // a second publish (another cache) cuts everything again but sends only the manifest
  srcsync::publish(r.dir, c1, *store, r.td.path + "/pub2");
  CHECK_EQ(s3.puts.load(), puts + 1);
  // the URLs handed to a worker carry the endpoint that worker uses and no secret
  Json w = srcsync::with_urls(m, *store, {"http://peer-a:7391/v1/src", "http://peer-b:7391/v1/src/"}, 60, "http://10.0.2.2:9100");
  const Json& first = w.get("shards").arr()[0];
  CHECK_EQ(first.get("urls").arr().size(), 3u);
  CHECK_EQ(first.get("urls").arr()[0].str(), "http://peer-a:7391/v1/src/" + first.get("sha256").str());
  CHECK_EQ(first.get("urls").arr()[1].str(), "http://peer-b:7391/v1/src/" + first.get("sha256").str());
  const std::string& u = first.get("urls").arr()[2].str();
  CHECK(u.rfind("http://10.0.2.2:9100/bkt/shards/" + first.get("sha256").str() + "?", 0) == 0);
  CHECK(u.find("X-Amz-Expires=60") != std::string::npos);
  CHECK(u.find(s3.secret) == std::string::npos);
}

namespace {
struct Svc {
  TmpDir td;
  std::unique_ptr<Farm> farm;
  std::unique_ptr<Auth> auth;
  UtilVar util;
  Svc() {
    farm.reset(new Farm(make_cfg(td.path + "/state"), util.fn()));
    auth.reset(new Auth("", ""));
    farm->set_auth_open(auth->open());
  }
  ~Svc() { farm->shutdown(); }
  Response call(const std::string& m, const std::string& path, const std::string& body = "") {
    Request rq;
    rq.method = m; rq.path = path; rq.body = body;
    return handle_request(*farm, *auth, rq);
  }
  Json wait_job(const std::string& id) {
    Json j;
    for (int i = 0; i < 1000; i++) {
      Response r = call("GET", "/v1/srcsync/jobs/" + id);
      std::string err;
      Json::parse(r.body, &j, &err);
      if (j.get("state").str() != "running") return j;
      usleep(20000);
    }
    return j;
  }
};
}  // namespace

TEST(farmd_assembles_a_tree_from_a_manifest_as_a_job) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  Svc svc;
  std::string tree = svc.td.path + "/farm/tree1", cache = svc.td.path + "/shards";
  Json req = Json::object();
  req["manifest"] = urls_for(m, *store);
  req["tree"] = tree; req["cache"] = cache;
  Response a = svc.call("POST", "/v1/srcsync/assemble", req.dump());
  CHECK_EQ(a.status, 202);
  Json started = J(a.body);
  CHECK(!started.get("id").str().empty());
  Json done = svc.wait_job(started.get("id").str());
  CHECK_EQ(done.get("state").str(), std::string("done"));
  CHECK_EQ(done.get("result").get("fetched").as_int(), static_cast<long long>(m.get("shards").arr().size()));
  CHECK_EQ(listing(tree), expected(r, c1));
  // a second commit with the first as the base: only what changed moves
  r.write("README", "second\n");
  std::string c2 = r.commit("two");
  Json m2 = srcsync::publish(r.dir, c2, *store, r.td.path + "/pub");
  Json req2 = Json::object();
  req2["manifest"] = urls_for(m2, *store);
  req2["tree"] = svc.td.path + "/farm/tree2"; req2["base"] = tree; req2["cache"] = cache;
  Json done2 = svc.wait_job(J(svc.call("POST", "/v1/srcsync/assemble", req2.dump()).body).get("id").str());
  CHECK_EQ(done2.get("state").str(), std::string("done"));
  CHECK_EQ(done2.get("result").get("fetched").as_int(), 1);
  CHECK_EQ(listing(svc.td.path + "/farm/tree2"), expected(r, c2));
  // gc as a job: keep=1 removes the older tree; a task of this farmd building in the newer one would keep that one (covered above)
  Json g = Json::object();
  g["farm_dir"] = svc.td.path + "/farm"; g["cache"] = cache; g["keep"] = 1; g["min_age"] = 0;
  Json gd = svc.wait_job(J(svc.call("POST", "/v1/srcsync/gc", g.dump()).body).get("id").str());
  CHECK_EQ(gd.get("state").str(), std::string("done"));
  CHECK_EQ(gd.get("result").get("trees_removed").as_int(), 1);
  CHECK(!exists(tree));
  // a failure is reported by the job, not by the request
  Json bad = req2;
  bad["tree"] = svc.td.path + "/farm/tree3";
  Json shards = Json::array();
  for (const auto& e : bad.get("manifest").get("shards").arr()) { Json c = e; c["urls"] = Json(Json::Arr{Json("file:///nonexistent/" + e.get("sha256").str())}); shards.push(c); }
  bad["manifest"]["shards"] = shards;
  bad["cache"] = svc.td.path + "/empty-cache"; bad.obj().erase("base");
  Json failed = svc.wait_job(J(svc.call("POST", "/v1/srcsync/assemble", bad.dump()).body).get("id").str());
  CHECK_EQ(failed.get("state").str(), std::string("failed"));
  CHECK(failed.get("error").str().find("cannot fetch shard") != std::string::npos);
  CHECK(!exists(svc.td.path + "/farm/tree3"));
}

namespace {
// A store that serves shards over HTTP like a presigned bucket would: GET /shards/<sha>?X-Amz-...
struct HttpStore {
  std::map<std::string, std::string> objects;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  HttpStore() {
    srv.reset(new HttpServer([this](const Request& rq) {
      Response r;
      auto it = objects.find(rq.path.substr(rq.path.rfind('/') + 1));
      if (it == objects.end()) { r.status = 404; return r; }
      r.body = it->second;
      return r;
    }, 70u << 20));
    std::string err;
    srv->listen_tcp("127.0.0.1:0", &err);
    srv->start();
    url = "http://127.0.0.1:" + std::to_string(srv->port());
  }
};
}  // namespace

TEST(a_cold_sync_of_a_large_manifest_through_the_real_server_and_a_failed_job_keeps_its_error) {
  // 2147 shards with presigned-style URLs: the request is well over a megabyte and the cache and tree do not exist yet.
  TmpDir td;
  HttpStore store;
  Json shards = Json::array();
  std::string pad(300, 'x');   // a presigned URL is a few hundred bytes of query
  for (int i = 0; i < 2147; i++) {
    std::string name = "pkgs/cat/p" + std::to_string(i);
    std::string body = "package " + std::to_string(i) + "\n";
    // one-file tar of "<name>/BUILD.bazel"
    std::string h(512, '\0');
    auto put = [&](size_t off, const std::string& v) { h.replace(off, v.size(), v); };
    std::string file = name + "/BUILD.bazel";
    put(0, file); put(100, "0000644"); put(108, "0000000"); put(116, "0000000");
    char buf[16];
    snprintf(buf, sizeof buf, "%011zo", body.size()); put(124, buf);
    put(136, "00000000000"); put(148, "        "); h[156] = '0'; put(257, "ustar"); put(263, "00");
    unsigned sum = 0;
    for (unsigned char c : h) sum += c;
    snprintf(buf, sizeof buf, "%06o", sum); put(148, buf); h[154] = '\0'; h[155] = ' ';
    std::string tar = h + body + std::string(512 - body.size(), '\0') + std::string(1024, '\0');
    std::string gz = srcsync::gzip_bytes(tar), sha = sha256_hex(gz);
    store.objects[sha] = gz;
    Json e = Json::object();
    e["path"] = name; e["sha256"] = sha; e["size"] = static_cast<long long>(gz.size());
    e["urls"] = Json(Json::Arr{Json("http://127.0.0.1:1/v1/src/" + sha), Json(store.url + "/farm-src/shards/" + sha + "?X-Amz-Algorithm=AWS4-HMAC-SHA256&X-Amz-Credential=" + pad + "&X-Amz-Signature=" + pad)});
    shards.push(e);
  }
  Json manifest = Json::object();
  manifest["version"] = 1; manifest["commit"] = std::string(40, 'a'); manifest["shards"] = shards;
  Svc svc;
  HttpServer srv([&](const Request& rq) { return handle_request(*svc.farm, *svc.auth, rq); }, 70u << 20);   // as farmd main sets it up
  std::string err;
  srv.listen_tcp("127.0.0.1:0", &err);
  srv.start();
  std::string ep = "http://127.0.0.1:" + std::to_string(srv.port());
  auto post = [&](const std::string& path, const Json& body) { Response r; std::string e; CHECK(http_request(ep, "POST", path, {{"Content-Type", "application/json"}}, body.dump(), &r, &e, 30)); return r; };
  auto get = [&](const std::string& path) { Response r; std::string e; CHECK(http_request(ep, "GET", path, {}, "", &r, &e, 30)); return r; };
  auto wait = [&](const std::string& id) {
    Json j;
    for (int i = 0; i < 3000; i++) { j = J(get("/v1/srcsync/jobs/" + id).body); if (j.get("state").str() != "running") break; usleep(20000); }
    return j;
  };
  Json req = Json::object();
  req["manifest"] = manifest;
  req["tree"] = td.path + "/new/farm/tree"; req["cache"] = td.path + "/new/shards";   // neither exists
  Response a = post("/v1/srcsync/assemble", req);
  CHECK_EQ(a.status, 202);
  CHECK(a.body.size() < 100000);
  Json done = wait(J(a.body).get("id").str());
  CHECK_EQ(done.get("state").str(), std::string("done"));
  CHECK_EQ(done.get("result").get("fetched").as_int(), 2147);
  CHECK_EQ(done.get("result").get("store").as_int(), 2147);   // the dead first URL was skipped
  CHECK(exists(td.path + "/new/farm/tree/pkgs/cat/p2146/BUILD.bazel"));
  // the same cold sync on a node that is in a mesh: its own holder table and the farm's mesh endpoints (itself, a dead one) are asked first
  {
    MeshOptions mo;
    mo.self = "w"; mo.endpoint = ep; mo.state_dir = svc.td.path + "/state"; mo.src_dir = td.path + "/mesh/shards"; mo.interval = 0.1;
    Mesh mesh(mo);
    svc.farm->set_mesh(&mesh);
    mesh.start();
    Json m = req;
    m["tree"] = td.path + "/mesh/farm/tree"; m["cache"] = mo.src_dir; m["mesh"] = Json(Json::Arr{Json(ep), Json("http://127.0.0.1:1")});
    Json d = wait(J(post("/v1/srcsync/assemble", m).body).get("id").str());
    CHECK_EQ(d.get("state").str(), std::string("done"));
    CHECK_EQ(d.get("result").get("fetched").as_int(), 2147);
    mesh.stop();
    svc.farm->set_mesh(nullptr);
  }
  // a failing job stays queryable, with the reason, for as long as the node runs
  Json bad = req;
  bad["tree"] = td.path + "/new/farm/tree2"; bad["cache"] = td.path + "/new/shards2";
  store.objects.clear();
  Response b = post("/v1/srcsync/assemble", bad);
  std::string id = J(b.body).get("id").str();
  Json failed = wait(id);
  CHECK_EQ(failed.get("state").str(), std::string("failed"));
  CHECK(failed.get("error").str().find("cannot fetch shard") != std::string::npos);
  for (int i = 0; i < 5; i++) CHECK_EQ(J(get("/v1/srcsync/jobs/" + id).body).get("state").str(), std::string("failed"));
  srv.stop();
}

TEST(jobs_survive_a_farmd_restart_a_running_one_is_run_again_and_a_failed_one_keeps_its_error) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  TmpDir td;
  std::string state = td.path + "/state", tree = td.path + "/farm/tree", cache = td.path + "/shards";
  auto poll = [](Farm& farm, Auth& auth, const std::string& id) {
    Json j;
    for (int i = 0; i < 1000; i++) {
      Request rq; rq.method = "GET"; rq.path = "/v1/srcsync/jobs/" + id;
      Response rsp = handle_request(farm, auth, rq);
      j = J(rsp.body);
      if (rsp.status != 200 || j.get("state").str() != "running") break;
      usleep(20000);
    }
    return j;
  };
  std::string failed_id;
  {   // a first farmd: one job fails (no such shard anywhere)
    Farm farm(make_cfg(state));
    Auth auth("", "");
    farm.set_auth_open(true);
    Json bad = Json::object();
    bad["manifest"] = Json(Json::Obj{{"shards", Json(Json::Arr{Json(Json::Obj{{"path", Json("x")}, {"sha256", Json(std::string(64, '9'))}, {"urls", Json(Json::Arr{Json("file:///nonexistent")})}})})}});
    bad["tree"] = td.path + "/farm/bad"; bad["cache"] = cache;
    failed_id = farm.srcsync().assemble(bad).get("id").str();
    CHECK_EQ(poll(farm, auth, failed_id).get("state").str(), std::string("failed"));
    farm.shutdown();
  }
  // a record of a job that was running when that farmd went away
  Json req = Json::object();
  req["manifest"] = urls_for(m, *store); req["tree"] = tree; req["cache"] = cache;
  Json rec = Json::object();
  rec["id"] = "s41"; rec["kind"] = "assemble"; rec["state"] = "running"; rec["request"] = req;
  put_file(state + "/srcsync", "s41.json", rec.dump());
  Farm farm(make_cfg(state));
  Auth auth("", "");
  farm.set_auth_open(true);
  Json f = poll(farm, auth, failed_id);
  CHECK_EQ(f.get("state").str(), std::string("failed"));
  CHECK(f.get("error").str().find("cannot fetch shard") != std::string::npos);
  Json again = poll(farm, auth, "s41");
  CHECK_EQ(again.get("state").str(), std::string("done"));
  CHECK_EQ(again.get("result").get("fetched").as_int(), static_cast<long long>(m.get("shards").arr().size()));
  CHECK(exists(tree + "/.synced"));
  // new jobs do not reuse an id
  Json g = Json::object();
  g["farm_dir"] = td.path + "/farm"; g["cache"] = cache;
  CHECK_EQ(farm.srcsync().gc(g).get("id").str(), std::string("s42"));
  farm.shutdown();
}

TEST(a_job_that_keeps_killing_farmd_is_resumed_once_and_then_failed) {
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  TmpDir td;
  std::string state = td.path + "/state", cache = td.path + "/shards";
  auto record = [&](const std::string& id, int resumed, bool clean) {
    Json req = Json::object();
    req["manifest"] = urls_for(m, *store); req["tree"] = td.path + "/farm/" + id; req["cache"] = cache;
    Json rec = Json::object();
    rec["id"] = id; rec["kind"] = "assemble"; rec["state"] = "running"; rec["request"] = req; rec["resumed"] = resumed; rec["clean"] = clean;
    sh("mkdir -p " + state + "/srcsync");
    put_file(state + "/srcsync", id + ".json", rec.dump());
  };
  auto poll = [](Farm& farm, Auth& auth, const std::string& id) {
    Json j;
    for (int i = 0; i < 1000; i++) {
      Request rq; rq.method = "GET"; rq.path = "/v1/srcsync/jobs/" + id;
      j = J(handle_request(farm, auth, rq).body);
      if (j.get("state").str() != "running") break;
      usleep(20000);
    }
    return j;
  };
  record("s1", 0, false);   // found running after a crash, never resumed: run again, once
  record("s2", 1, false);   // resumed after the last crash and the process died again: failed, not run
  record("s3", 5, true);    // stopped by an orderly shutdown, however many times before: run again
  {
    Farm farm(make_cfg(state));
    Auth auth("", "");
    farm.set_auth_open(true);
    Json s1j = poll(farm, auth, "s1");
    CHECK_MSG(s1j.get("state").str() == "done", s1j.dump());
    Json s2 = poll(farm, auth, "s2");
    CHECK_EQ(s2.get("state").str(), std::string("failed"));
    CHECK_EQ(s2.get("error").str(), std::string("crashed during assemble (2 restarts)"));
    CHECK(!exists(td.path + "/farm/s2"));
    CHECK_EQ(poll(farm, auth, "s3").get("state").str(), std::string("done"));
    CHECK(exists(td.path + "/farm/s1/.synced") && exists(td.path + "/farm/s3/.synced"));
    farm.shutdown();
  }
  // the next boot: finished and failed jobs stay as they are, nothing is run again
  Json s1 = J(slurp(state + "/srcsync/s1.json"));
  CHECK_EQ(s1.get("state").str(), std::string("done"));
  CHECK_EQ(s1.get("resumed").as_int(), 1);
  sh("rm -rf " + td.path + "/farm");
  Farm farm(make_cfg(state));
  Auth auth("", "");
  farm.set_auth_open(true);
  CHECK_EQ(poll(farm, auth, "s2").get("error").str(), std::string("crashed during assemble (2 restarts)"));
  CHECK_EQ(poll(farm, auth, "s1").get("state").str(), std::string("done"));
  CHECK(!exists(td.path + "/farm/s1"));
  // a job that crashes farmd again after its one resume: the record of the resume says running with resumed=1 (as written by the first boot)
  record("s9", 0, false);
  { Farm f2(make_cfg(state + "2")); (void)f2; }
  sh("mkdir -p " + state + "2/srcsync");
  put_file(state + "2/srcsync", "s9.json", slurp(state + "/srcsync/s9.json"));
  Json rec = J(slurp(state + "2/srcsync/s9.json"));
  rec["resumed"] = 1;   // what the first boot wrote when it resumed it, before the process died again
  put_file(state + "2/srcsync", "s9.json", rec.dump());
  Farm farm2(make_cfg(state + "2"));
  Auth auth2("", "");
  farm2.set_auth_open(true);
  Json s9 = poll(farm2, auth2, "s9");
  CHECK_EQ(s9.get("state").str(), std::string("failed"));
  CHECK(s9.get("error").str().find("crashed during assemble") != std::string::npos);
  farm2.shutdown();
  farm.shutdown();
}

TEST(farmd_assembles_from_shards_a_mesh_member_announces_through_its_own_holder_table) {
  // This is the path the live cold sync took: the node's own holder table names a peer, and the job reads that answer on its own thread.
  Repo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub");
  size_t n = m.get("shards").arr().size();
  Worker holder(r.td, "holder");
  srcsync::fetch(urls_for(m, *store), opts(holder.tree("t"), holder.cache));   // the holder has every shard in its cache
  struct Member {
    TmpDir td;
    Auth auth{"", ""};
    std::unique_ptr<Farm> farm;
    std::unique_ptr<HttpServer> srv;
    std::unique_ptr<Mesh> mesh;
    std::string url;
    Member(const std::string& name, const std::string& src_dir, const std::vector<std::string>& seeds, int port) {
      farm.reset(new Farm(make_cfg(td.path + "/s")));
      farm->set_auth_open(true);
      srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, auth, rq); }, 70u << 20));
      std::string err;
      srv->listen_tcp("127.0.0.1:" + std::to_string(port), &err);
      srv->start();
      url = "http://127.0.0.1:" + std::to_string(srv->port());
      MeshOptions mo;
      mo.self = name; mo.endpoint = url; mo.state_dir = td.path + "/s"; mo.src_dir = src_dir; mo.seeds = seeds; mo.interval = 0.1;
      mesh.reset(new Mesh(mo));
      farm->set_mesh(mesh.get());
      mesh->start();
    }
    ~Member() { mesh->stop(); srv->stop(); farm->shutdown(); }
  };
  Member a("holder", holder.cache, {}, 0);
  Member b("joiner", r.td.path + "/joiner/shards", {a.url}, 0);
  bool seen = wait_for([&] {
    Json q = Json::object(), l = Json::array();
    l.push(Json(m.get("shards").arr()[0].get("sha256").str()));
    q["sha"] = l;
    Json ans = b.mesh->src_holders(q);
    return !ans.get("holders").obj().empty();
  }, 15);
  CHECK(seen);
  sh("rm -rf " + r.td.path + "/store/shards");   // only the mesh member can supply them
  Json req = Json::object();
  req["manifest"] = urls_for(m, *store); req["tree"] = r.td.path + "/joiner/farm/tree"; req["cache"] = r.td.path + "/joiner/shards";
  Response resp;
  std::string err;
  CHECK(http_request(b.url, "POST", "/v1/srcsync/assemble", {{"Content-Type", "application/json"}}, req.dump(), &resp, &err, 30));
  CHECK_EQ(resp.status, 202);
  Json j;
  for (int i = 0; i < 1500; i++) {
    Response g;
    http_request(b.url, "GET", "/v1/srcsync/jobs/" + J(resp.body).get("id").str(), {}, "", &g, &err, 30);
    j = J(g.body);
    if (j.get("state").str() != "running") break;
    usleep(20000);
  }
  CHECK_MSG(j.get("state").str() == "done", j.dump());
  CHECK_EQ(j.get("result").get("mesh").as_int(), static_cast<long long>(n));
  CHECK_EQ(j.get("result").get("store").as_int(), 0);
  CHECK_EQ(listing(r.td.path + "/joiner/farm/tree"), expected(r, c1));
  // and the gc job on that node (it lists the node's own tasks)
  Json g = Json::object();
  g["farm_dir"] = r.td.path + "/joiner/farm"; g["cache"] = r.td.path + "/joiner/shards"; g["keep"] = 0; g["min_age"] = 0;
  CHECK(http_request(b.url, "POST", "/v1/srcsync/gc", {{"Content-Type", "application/json"}}, g.dump(), &resp, &err, 30));
  CHECK_EQ(resp.status, 202);
}

TEST(farmd_refuses_a_bad_srcsync_request) {
  Svc svc;
  CHECK_EQ(svc.call("POST", "/v1/srcsync/assemble", "{}").status, 400);
  CHECK_EQ(svc.call("POST", "/v1/srcsync/assemble", "not json").status, 400);
  Json r = Json::object();
  r["manifest"] = Json(Json::Obj{{"shards", Json::array()}});
  r["tree"] = "relative/tree"; r["cache"] = "/tmp/x";
  CHECK_EQ(svc.call("POST", "/v1/srcsync/assemble", r.dump()).status, 400);
  r["tree"] = "/tmp/a/../../etc";
  CHECK_EQ(svc.call("POST", "/v1/srcsync/assemble", r.dump()).status, 400);
  r["tree"] = "/tmp/ok"; r.obj().erase("cache");
  CHECK_EQ(svc.call("POST", "/v1/srcsync/assemble", r.dump()).status, 400);   // no cache and no mesh.src_dir
  CHECK_EQ(svc.call("POST", "/v1/srcsync/gc", "{\"farm_dir\":\"/\"}").status, 400);
  CHECK_EQ(svc.call("GET", "/v1/srcsync/jobs/s99").status, 404);
  CHECK_EQ(svc.call("GET", "/v1/srcsync/other").status, 404);
  // the node says it can do this
  Json caps = J(svc.call("GET", "/v1/capabilities").body);
  bool has = false;
  bool v2 = false;
  for (const auto& f : caps.get("features").arr()) { if (f.str() == "srcsync") has = true; if (f.str() == "srcsync-v2") v2 = true; }
  CHECK(has && v2);
}

// ---- finer shards: manifest version 2 -------------------------------------------------------------------------------------------------------------
namespace {
// A repository with one large component (pkgs/big/comp: files of its own, a big subdirectory, a bigger one cut again, a small one) and a .gitattributes above the pieces.
struct BigRepo : Repo {
  BigRepo() {
    std::string blob(3000, 'x');
    write("pkgs/big/comp/BUILD.bazel", "comp\n");
    write("pkgs/big/comp/.gitattributes", "*.skip export-ignore\n");
    write("pkgs/big/comp/top.c", blob + "top\n");
    write("pkgs/big/comp/tiny/a.h", "tiny\n");
    for (int i = 0; i < 4; i++) write("pkgs/big/comp/sys/f" + std::to_string(i) + ".h", blob + std::to_string(i) + "\n");
    write("pkgs/big/comp/sys/ignored.skip", "an attribute of the component's own .gitattributes\n");
    for (int i = 0; i < 4; i++) write("pkgs/big/comp/dev/loose" + std::to_string(i) + ".c", blob + "d" + std::to_string(i) + "\n");
    for (int i = 0; i < 4; i++) write("pkgs/big/comp/dev/mlx/m" + std::to_string(i) + ".c", blob + "m" + std::to_string(i) + "\n");
    for (int i = 0; i < 4; i++) write("pkgs/big/comp/dev/qlx/q" + std::to_string(i) + ".c", blob + "q" + std::to_string(i) + "\n");
    commit("big");
  }
};
srcsync::SplitPlan small_plan() { srcsync::SplitPlan p; p.max_raw = 8000; p.min_raw = 4000; return p; }   // the files above are 3 KB each
}  // namespace

TEST(a_large_component_is_cut_by_subdirectory_and_the_cut_is_a_pure_function_of_the_tree) {
  std::vector<std::pair<std::string, long long>> files = {{"pkgs/c/n/BUILD", 10}, {"pkgs/c/n/a/x", 5000}, {"pkgs/c/n/a/y", 5000}, {"pkgs/c/n/b/z", 100}, {"pkgs/c/small/f", 3},
                                                          {"pkgs/c/n/a/deep/g", 9000}, {"top/dir/file", 7}, {"README", 1}, {"pkgs/INDEX", 1}};
  srcsync::SplitPlan p;
  p.max_raw = 8000; p.min_raw = 4000;
  CHECK_EQ(srcsync::plan_shards(files, p), (std::set<std::string>{"pkgs/c/n", "pkgs/c/n/a", "pkgs/c/n/a/deep", "pkgs/c/small", "top"}));   // b/ is small: it stays in pkgs/c/n; the loose files are not directories
  auto shuffled = files;
  std::reverse(shuffled.begin(), shuffled.end());
  CHECK_EQ(srcsync::plan_shards(shuffled, p), srcsync::plan_shards(files, p));
  srcsync::SplitPlan off;
  off.enabled = false;
  CHECK_EQ(srcsync::plan_shards(files, off), (std::set<std::string>{"pkgs/c/n", "pkgs/c/small", "top"}));
  // a directory whose files are all in its subshards has no shard of its own
  CHECK_EQ(srcsync::plan_shards({{"pkgs/c/n/a/x", 9000}, {"pkgs/c/n/b/y", 9000}}, p), (std::set<std::string>{"pkgs/c/n/a", "pkgs/c/n/b"}));
  srcsync::ShardMap map(std::set<std::string>{"pkgs/c/n", "pkgs/c/n/a", "pkgs/c/n/a/deep", "pkgs/c/small", "top"});
  CHECK_EQ(map.shard_of("pkgs/c/n/a/deep/g"), std::string("pkgs/c/n/a/deep"));
  CHECK_EQ(map.shard_of("pkgs/c/n/a/y"), std::string("pkgs/c/n/a"));
  CHECK_EQ(map.shard_of("pkgs/c/n/b/z"), std::string("pkgs/c/n"));
  CHECK_EQ(map.shard_of("pkgs/c/n/BUILD"), std::string("pkgs/c/n"));
  CHECK_EQ(map.shard_of_dir("pkgs/c/n/a/deep/more"), std::string("pkgs/c/n/a/deep"));
  CHECK_EQ(map.shard_of("pkgs/c/INDEX"), std::string("pkgs/."));
  CHECK_EQ(map.shard_of("README"), std::string("."));
  CHECK_EQ(map.shard_of("top/dir/file"), std::string("top"));
  CHECK_EQ(map.shard_of("system/x/y"), std::string("system"));   // not in this manifest: its component
  CHECK_EQ(map.working_set({"pkgs/c/n/a/deep", "pkgs/c/n/b"}), (std::set<std::string>{".", "pkgs/.", "pkgs/c/n/a/deep", "pkgs/c/n"}));
}

TEST(version_2_shards_assemble_the_same_tree_as_version_1_and_nested_shards_leave_each_other_alone) {
  BigRepo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto s1 = srcsync::make_dir_store(r.td.path + "/store1");
  auto s2 = srcsync::make_dir_store(r.td.path + "/store2");
  Json m2 = srcsync::publish(r.dir, c1, *s2, r.td.path + "/c2", 8, nullptr, small_plan());
  srcsync::SplitPlan off;
  off.enabled = false;
  Json m1 = srcsync::publish(r.dir, c1, *s1, r.td.path + "/c1", 8, nullptr, off);
  CHECK_EQ(m1.get("version").as_int(), 1);
  CHECK(!m1.has("split"));
  CHECK_EQ(m2.get("version").as_int(), 2);
  CHECK_EQ(m2.get("split").get("max_raw").as_int(), 8000);
  auto p2 = by_path(m2);
  for (const char* p : {"pkgs/big/comp", "pkgs/big/comp/sys", "pkgs/big/comp/dev", "pkgs/big/comp/dev/mlx", "pkgs/big/comp/dev/qlx"}) CHECK_MSG(p2.count(p), p);
  CHECK(!p2.count("pkgs/big/comp/tiny"));   // too small for a shard of its own
  for (const auto& e : m2.get("shards").arr()) {
    bool nested = e.get("path").str() == "pkgs/big/comp" || e.get("path").str() == "pkgs/big/comp/dev";
    CHECK_MSG(e.get("nested").as_bool(false) == nested, e.get("path").str());
  }
  // the same digests as version 1 where nothing was cut
  CHECK_EQ(by_path(m1).at("pkgs/audio/lame"), p2.at("pkgs/audio/lame"));
  CHECK(by_path(m1).at("pkgs/big/comp") != p2.at("pkgs/big/comp"));
  // deterministic: another store and cache give byte-for-byte the same manifest
  auto s3 = srcsync::make_dir_store(r.td.path + "/store3");
  Json m3 = srcsync::publish(r.dir, c1, *s3, r.td.path + "/c3", 3, nullptr, small_plan());
  CHECK_EQ(m3.dump(), m2.dump());
  Worker w(r.td, "w1");
  srcsync::fetch(urls_for(m2, *s2), opts(w.tree("t2"), w.cache));
  srcsync::fetch(urls_for(m1, *s1), opts(w.tree("t1"), r.td.path + "/w1/shards1"));
  CHECK_EQ(listing(w.tree("t2")), listing(w.tree("t1")));   // what a worker has does not depend on how the tree was cut
  CHECK_EQ(listing(w.tree("t2")), expected(r, c1));
  CHECK(!exists(w.tree("t2") + "/pkgs/big/comp/sys/ignored.skip"));   // the .gitattributes above the piece still applies to it
  CHECK(exists(w.tree("t2") + "/.nested"));
  // a change in the remainder of the component and one in a piece: the other pieces are reused from the base, the changed ones replaced file by file
  r.write("pkgs/big/comp/top.c", std::string(3000, 'y') + "changed\n");
  r.write("pkgs/big/comp/dev/mlx/m0.c", std::string(3000, 'z') + "changed\n");
  std::string c2 = r.commit("two");
  Json m2b = srcsync::publish(r.dir, c2, *s2, r.td.path + "/c2", 8, nullptr, small_plan());
  Json st = srcsync::fetch(urls_for(m2b, *s2), opts(w.tree("t2b"), w.cache, w.tree("t2")));
  CHECK_EQ(st.get("fetched").as_int(), 2);   // pkgs/big/comp and pkgs/big/comp/dev/mlx
  CHECK_EQ(listing(w.tree("t2b")), expected(r, c2));
  CHECK_EQ(listing(w.tree("t2")), expected(r, c1));   // the base is as it was
  // and an assembly from a version 1 base of the same repository (an older plan) is the right tree too
  Json st1 = srcsync::fetch(urls_for(m2b, *s2), opts(w.tree("t3"), w.cache, w.tree("t1")));
  CHECK(st1.get("reused").as_int() > 0);
  CHECK_EQ(listing(w.tree("t3")), expected(r, c2));
  // and back: a version 2 base, a version 1 manifest
  Json m1b = srcsync::publish(r.dir, c2, *s1, r.td.path + "/c1", 8, nullptr, off);
  srcsync::fetch(urls_for(m1b, *s1), opts(w.tree("t4"), r.td.path + "/w1/shards1", w.tree("t2b")));
  CHECK_EQ(listing(w.tree("t4")), expected(r, c2));
}

TEST(nested_shards_are_added_on_demand_in_any_order_and_the_tree_is_whole_at_the_end) {
  BigRepo r;
  std::string c1 = r.git("rev-parse HEAD");
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, c1, *store, r.td.path + "/pub", 8, nullptr, small_plan());
  srcsync::ShardMap map(m);
  Worker w(r.td, "w1");
  auto o = opts(w.tree("t"), w.cache);
  o.only = map.working_set({"pkgs/big/comp/dev/mlx"});   // a piece, not its parent
  Json st = srcsync::fetch(urls_for(m, *store), o);
  CHECK(st.get("partial").as_bool());
  CHECK(exists(w.tree("t") + "/pkgs/big/comp/dev/mlx/m0.c"));
  CHECK(!exists(w.tree("t") + "/pkgs/big/comp/BUILD.bazel") && !exists(w.tree("t") + "/pkgs/big/comp/dev/loose0.c"));
  auto e = opts(w.tree("t"), w.cache);
  e.extend = true;
  e.only = map.working_set({"pkgs/big/comp"});   // the remainder of the component, whose directory holds the piece already there
  Json g = srcsync::fetch(urls_for(m, *store), e);
  CHECK_EQ(g.get("added").as_int(), 1);
  CHECK(exists(w.tree("t") + "/pkgs/big/comp/BUILD.bazel") && exists(w.tree("t") + "/pkgs/big/comp/top.c") && exists(w.tree("t") + "/pkgs/big/comp/tiny/a.h"));
  CHECK(exists(w.tree("t") + "/pkgs/big/comp/dev/mlx/m0.c"));   // the piece is still there
  CHECK(!exists(w.tree("t") + "/pkgs/big/comp/sys") && !exists(w.tree("t") + "/pkgs/big/comp/dev/qlx"));
  // the middle one, then a replaced remainder (the tree is extended with a manifest of a later commit): the pieces around it stay
  e.only = map.working_set({"pkgs/big/comp/dev"});
  srcsync::fetch(urls_for(m, *store), e);
  CHECK(exists(w.tree("t") + "/pkgs/big/comp/dev/loose0.c") && exists(w.tree("t") + "/pkgs/big/comp/dev/mlx/m3.c"));
  auto all = opts(w.tree("t"), w.cache);
  all.extend = true;
  Json done = srcsync::fetch(urls_for(m, *store), all);
  CHECK(!done.get("partial").as_bool());
  CHECK(exists(w.tree("t") + "/.synced") && !exists(w.tree("t") + "/.synced-partial"));
  CHECK_EQ(listing(w.tree("t")), expected(r, c1));
  // the same remainder replaced by one of another commit, in place: its own files are swapped, the pieces inside its directory are not touched
  r.write("pkgs/big/comp/top.c", std::string(3000, 'y') + "changed\n");
  r.write("pkgs/big/comp/dev/loose0.c", std::string(3000, 'w') + "changed\n");
  std::string c2 = r.commit("two");
  Json m2 = srcsync::publish(r.dir, c2, *store, r.td.path + "/pub", 8, nullptr, small_plan());
  struct stat before, after;
  CHECK(stat((w.tree("t") + "/pkgs/big/comp/dev/mlx/m1.c").c_str(), &before) == 0);
  auto up = opts(w.tree("t"), w.cache);
  up.extend = true;
  up.only = {"pkgs/big/comp", "pkgs/big/comp/dev"};
  Json u = srcsync::fetch(urls_for(m2, *store), up);
  CHECK_EQ(u.get("added").as_int(), 2);
  CHECK(stat((w.tree("t") + "/pkgs/big/comp/dev/mlx/m1.c").c_str(), &after) == 0 && before.st_ino == after.st_ino);
  CHECK_EQ(trimmed(sh("tail -c 8 " + w.tree("t") + "/pkgs/big/comp/top.c")), std::string("changed"));
  CHECK_EQ(trimmed(sh("tail -c 8 " + w.tree("t") + "/pkgs/big/comp/dev/loose0.c")), std::string("changed"));
}

TEST(a_manifest_of_a_version_this_farmd_does_not_know_is_refused_with_a_message_that_says_to_update) {
  Repo r;
  auto store = srcsync::make_dir_store(r.td.path + "/store");
  Json m = srcsync::publish(r.dir, r.git("rev-parse HEAD"), *store, r.td.path + "/pub");
  CHECK_EQ(m.get("version").as_int(), 2);
  m["version"] = 3;
  Worker w(r.td, "w1");
  std::string e = error_of([&] { srcsync::fetch(urls_for(m, *store), opts(w.tree("t"), w.cache)); });
  CHECK_MSG(e.find("version 3") != std::string::npos && e.find("update farmd") != std::string::npos, e);
  m["version"] = 1;   // a version 1 manifest (no "split", no "nested") is read as before
  srcsync::fetch(urls_for(m, *store), opts(w.tree("t"), w.cache));
  CHECK(exists(w.tree("t") + "/.synced"));
}

TEST(a_shard_is_streamed_from_the_file_to_the_wire_and_to_the_cache) {
  TmpDir td;
  std::string big(6 << 20, 'a');   // bigger than any buffer used on the way
  for (size_t i = 0; i < big.size(); i += 1000) big[i] = static_cast<char>('a' + (i / 1000) % 26);
  put_file(td.path, "blob", big);
  HttpServer srv([&](const Request& rq) {
    Response r;
    if (rq.path == "/blob") { r.body_file = td.path + "/blob"; r.ctype = "application/octet-stream"; }
    else if (rq.path == "/gone") r.body_file = td.path + "/no-such-file";
    else { r.body = "{}"; }
    return r;
  });
  std::string err;
  CHECK(srv.listen_tcp("127.0.0.1:0", &err));
  srv.start();
  std::string ep = "http://127.0.0.1:" + std::to_string(srv.port());
  Response resp;
  std::string got;
  size_t biggest_piece = 0;
  BodySink sink = [&](const char* p, size_t n) { got.append(p, n); biggest_piece = std::max(biggest_piece, n); return true; };
  CHECK(http_request(ep, "GET", "/blob", {}, "", &resp, &err, 30, &sink));
  CHECK_EQ(resp.status, 200);
  CHECK(resp.body.empty());   // not collected
  CHECK(got == big);
  CHECK(biggest_piece <= 65536u);
  CHECK(http_request(ep, "HEAD", "/blob", {}, "", &resp, &err, 30));
  CHECK_EQ(resp.headers["content-length"], std::to_string(big.size()));
  CHECK(resp.body.empty());
  got.clear();
  CHECK(http_request(ep, "GET", "/gone", {}, "", &resp, &err, 30, &sink));
  CHECK_EQ(resp.status, 404);   // a status other than 200 is collected, for its message
  CHECK(got.empty() && !resp.body.empty());
  BodySink refuse = [](const char*, size_t) { return false; };
  CHECK(!http_request(ep, "GET", "/blob", {}, "", &resp, &err, 30, &refuse));
  // and the incremental hash matches the whole one
  Sha256 h;
  for (size_t i = 0; i < big.size(); i += 7777) h.update(big.data() + i, std::min<size_t>(7777, big.size() - i));
  CHECK_EQ(h.finish_hex(), sha256_hex(big));
  srv.stop();
}


TEST_MAIN()
