// SPDX-License-Identifier: BSD-2-Clause
// The farm driver's use of source shards (docs/source-shards.md): publish the commit to the object store, and have each worker's own farmd
// assemble the tree from the manifest. Replaces the srcsync adapter that ran scripts/fleet/srcsync.py through python3.
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <sstream>

#include <iostream>

#include "client.hpp"
#include "farm_args.hpp"
#include "farm_driver.hpp"

namespace farmd {
namespace drv {
namespace {

std::string expand_home(const std::string& p) {
  if (p.rfind("~/", 0) != 0) return p;
  const char* h = getenv("HOME");
  return std::string(h ? h : "") + p.substr(1);
}

std::string trim_ws(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

std::string tail_of(const std::string& s, size_t n) { return s.size() > n ? s.substr(s.size() - n) : s; }

}  // namespace

bool prepare_shards(Env& env, FarmConfig& c, const std::string& commit) {
  if (c.srcsync.is_bool() && !c.srcsync.as_bool()) return false;
  const Json& conf = c.srcsync;
  std::string ak = expand_home(conf.get("access_key_file").str("~/.config/farmd/farm-src-access-key"));
  std::string sk = expand_home(conf.get("secret_key_file").str("~/.config/farmd/farm-src-secret-key"));
  if (access(ak.c_str(), F_OK) != 0 || access(sk.c_str(), F_OK) != 0) return false;
  if (conf.has("gzip_os")) srcsync::set_gzip_os(static_cast<int>(conf.get("gzip_os").as_int(255)));
  S3Options o;
  o.endpoint = conf.get("endpoint").str("http://10.11.100.4:9100");
  o.bucket = conf.get("bucket").str("farm-src");
  o.timeout = 120;   // a shard of a large directory takes a while to upload
  std::string err;
  if (!s3_load_credentials(ak, sk, &o, &err)) { env.log("shard publish failed (" + err + "); using diffs and archives"); return false; }
  double t0 = env.now();
  Json manifest;
  std::shared_ptr<srcsync::Store> store(srcsync::make_s3_store(o).release());
  try {
    manifest = srcsync::publish(env.repo, commit, *store, "", 8, [&](const std::string& m) { env.log(m); });
  } catch (const std::exception& e) {
    env.log("shard publish failed (" + tail_of(e.what(), 200) + "); using diffs and archives");
    return false;
  }
  char msg[160];
  snprintf(msg, sizeof msg, "published %zu shards of %s in %.0f s", manifest.get("shards").arr().size(), commit.substr(0, 12).c_str(), env.now() - t0);
  env.log(msg);
  c.shards = true;
  c.manifest = manifest;
  c.store = store;
  c.srcsync_peers.clear();
  if (conf.has("peers")) for (const auto& p : conf.get("peers").arr()) c.srcsync_peers.push_back(p.str());
  else for (const auto& w : c.workers) if (!w.peer_url.empty()) c.srcsync_peers.push_back(w.peer_url);
  c.srcsync_mesh.clear();
  for (const auto& m : conf.get("mesh").arr()) c.srcsync_mesh.push_back(m.str());
  return true;
}

namespace {

// The last lines of a job's log, for an error message: where it had got to.
std::string log_tail(const Json& job) {
  const auto& l = job.get("log").arr();
  std::string o;
  for (size_t i = l.size() > 3 ? l.size() - 3 : 0; i < l.size(); i++) o += (o.empty() ? "" : "; ") + l[i].str();
  return o.empty() ? "" : " [job log: " + o + "]";
}

// POSTs a srcsync request to the worker's farmd and waits for its job; returns the job's result.
Json run_job(Env& env, const Worker& w, const std::string& path, const Json& req, double wait_s) {
  FarmdReply r = env.farmd(w, "POST", path, req.dump());
  if (!r.answered) throw std::runtime_error("the worker's farmd is unreachable: " + tail_of(r.error, 200));
  if (r.status == 404 || r.status == 405) throw std::runtime_error("the worker's farmd lacks the srcsync endpoint (farmd before 1.7.4)");
  Json j;
  std::string perr;
  if ((r.status != 200 && r.status != 202) || !Json::parse(r.body, &j, &perr)) {
    Json e;
    std::string msg = Json::parse(r.body, &e, &perr) ? e.get("message").str() : "";
    throw std::runtime_error("farmd refused " + path + " (HTTP " + std::to_string(r.status) + (msg.empty() ? "" : ": " + msg) + ")");
  }
  std::string id = j.get("id").str();
  double deadline = env.now() + wait_s;
  int away = 0;
  for (;;) {
    std::string state = j.get("state").str();
    if (state == "done") return j.get("result");
    if (state == "failed") throw std::runtime_error(j.get("error").str("failed") + log_tail(j));
    if (env.now() > deadline) throw std::runtime_error("timed out waiting for " + path + " job " + id);
    env.sleep(2);
    FarmdReply p = env.farmd(w, "GET", "/v1/srcsync/jobs/" + id);
    if (!p.answered) { if (++away > 5) throw std::runtime_error("the worker's farmd stopped answering: " + tail_of(p.error, 200)); continue; }
    away = 0;
    if (p.status == 404) throw std::runtime_error("farmd has no record of job " + id + " (an older farmd that restarted does not keep jobs); last seen: " + log_tail(j));
    if (!Json::parse(p.body, &j, &perr)) throw std::runtime_error("farmd answered with something that is not JSON");
  }
}

}  // namespace

Json srcsync_gc(Env& env, const Worker& w, const std::string& farm_dir, const std::string& cache, int keep) {
  Json g = Json::object();
  g["farm_dir"] = farm_dir; g["cache"] = cache; g["keep"] = static_cast<long long>(keep);
  return run_job(env, w, "/v1/srcsync/gc", g, 1800);
}

std::string shard_sync(Env& env, const FarmConfig& c, const Worker& w, const std::string& base_dir, const std::string& commit12, const std::string& base_commit12) {
  if (w.farmd.empty()) throw std::runtime_error("the worker has no farmd endpoint; shards are assembled by its farmd");
  if (!c.store) throw std::runtime_error("no object store");
  // farmd takes absolute paths: ask the worker what its $HOME and workdir are
  ExecResult paths = env.rsh(w, "mkdir -p " + base_dir + " && printf '%s\\n' \"$HOME\" && cd " + base_dir + " && pwd");
  std::vector<std::string> lines;
  { std::istringstream is(paths.out); std::string l; while (std::getline(is, l)) if (!trim_ws(l).empty()) lines.push_back(trim_ws(l)); }
  if (paths.rc != 0 || lines.size() != 2) throw std::runtime_error("cannot resolve " + base_dir + " on the worker: " + tail_of(trim_ws(paths.err), 200));
  const std::string& home = lines[0];
  const std::string& dir = lines[1];
  std::string cache = home + "/bz/shards";
  // make room first: a tree is several gigabytes and a worker's disk is finite (keep the two newest, one of which is the base)
  try {
    Json g = Json::object();
    g["farm_dir"] = dir; g["cache"] = cache; g["keep"] = 2;
    run_job(env, w, "/v1/srcsync/gc", g, 1800);
  } catch (const std::exception& e) {
    if (std::string(e.what()).find("lacks the srcsync") != std::string::npos) throw;
    env.log(w.name + ": gc before the sync failed (" + tail_of(e.what(), 200) + "); going on");
  }
  std::vector<std::string> peers;
  for (const auto& u : c.srcsync_peers) if (u != w.peer_url) peers.push_back(u);
  Json req = Json::object();
  req["manifest"] = srcsync::with_urls(c.manifest, *c.store, peers, 21600, w.store_endpoint);
  req["tree"] = dir + "/" + commit12;
  if (!base_commit12.empty()) req["base"] = dir + "/" + base_commit12;
  req["cache"] = cache;
  // farmds that know which mesh members hold which shards: the worker's own (worker "mesh"), then any listed for the farm ("srcsync.mesh")
  Json mesh = Json::array();
  if (!w.mesh.empty()) mesh.push(Json(w.mesh));
  for (const auto& u : c.srcsync_mesh) if (!u.empty()) mesh.push(Json(u));
  req["mesh"] = mesh;
  Json st = run_job(env, w, "/v1/srcsync/assemble", req, 7200);
  std::string desc;
  for (const char* k : {"cached", "fetched", "peer", "store", "reused", "mesh"}) {
    if (!st.has(k)) continue;
    desc += (desc.empty() ? "" : ", ") + std::string(k) + " " + std::to_string(st.get(k).as_int());
  }
  return "shards (" + desc + ")";
}

}  // namespace drv

// ---- farmctl srcsync ------------------------------------------------------------------------------------------------------------------------
namespace {
const char* kSrcsyncUsage =
    "usage: farmctl srcsync publish --commit REF [--repo DIR] [--store s3|DIR] [--endpoint URL] [--bucket B] [--access-key-file F] [--secret-key-file F] [--cache DIR] [--gzip-os N]\n"
    "                       fetch   --dest TREE --cache DIR [--base TREE] [--jobs N] [--mesh URL ...]     (the manifest, with URLs, on stdin)\n"
    "                       gc      --farm-dir DIR --cache DIR [--keep N] [--min-age SECONDS]\n"
    "  publish  cut a commit into content-addressed shards, upload the ones the store lacks, write the manifest (docs/source-shards.md)\n"
    "  fetch    assemble a tree from a manifest here (farmd does the same for a worker: POST /v1/srcsync/assemble)\n"
    "  gc       drop old trees (keeping the newest, and those a task of the local farmd builds in) and the shards only they used\n";
}  // namespace

int srcsync_main(const std::vector<std::string>& args) {
  if (args.empty() || args[0] == "--help" || args[0] == "-h") { fputs(kSrcsyncUsage, args.empty() ? stderr : stdout); return args.empty() ? 2 : 0; }
  const std::string cmd = args[0];
  std::vector<std::string> rest(args.begin() + 1, args.end());
  ParsedArgs a;
  std::string err;
  auto log = [](const std::string& m) { fprintf(stderr, "%s\n", m.c_str()); };
  auto now = [] { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); };
  try {
    if (cmd == "publish") {
      if (!parse_args(rest, {"repo", "commit", "store", "endpoint", "bucket", "access-key-file", "secret-key-file", "cache", "gzip-os"}, {}, false, &a, &err) || a.get("commit").empty()) {
        fprintf(stderr, "farmctl: %s\n%s", err.empty() ? "srcsync publish needs --commit" : err.c_str(), kSrcsyncUsage);
        return 2;
      }
      if (a.has("gzip-os")) srcsync::set_gzip_os(atoi(a.get("gzip-os").c_str()));
      std::string repo = a.get("repo");
      if (repo.empty()) { ExecResult r = exec_capture({"git", "rev-parse", "--show-toplevel"}); repo = r.rc == 0 ? drv::trim_ws(r.out) : "."; }
      std::unique_ptr<srcsync::Store> store;
      std::string which = a.get("store", "s3");
      if (which == "s3") {
        S3Options o;
        o.endpoint = a.get("endpoint", "http://10.11.100.4:9100");
        o.bucket = a.get("bucket", "farm-src");
        o.timeout = 120;
        if (!s3_load_credentials(drv::expand_home(a.get("access-key-file", "~/.config/farmd/farm-src-access-key")), drv::expand_home(a.get("secret-key-file", "~/.config/farmd/farm-src-secret-key")), &o, &err)) {
          fprintf(stderr, "farmctl: %s\n", err.c_str());
          return 1;
        }
        store = srcsync::make_s3_store(o);
      } else store = srcsync::make_dir_store(drv::expand_home(which));
      double t0 = now();
      Json m = srcsync::publish(repo, a.get("commit"), *store, drv::expand_home(a.get("cache")), 8, log);
      long long bytes = 0;
      for (const auto& e : m.get("shards").arr()) bytes += e.get("size").as_int();
      Json o = Json::object();
      o["commit"] = m.get("commit"); o["shards"] = static_cast<long long>(m.get("shards").arr().size()); o["bytes"] = bytes;
      o["seconds"] = static_cast<double>(static_cast<long long>((now() - t0) * 10)) / 10;
      printf("%s\n", o.dump().c_str());
      return 0;
    }
    if (cmd == "fetch") {
      if (!parse_args(rest, {"dest", "cache", "base", "jobs", "mesh"}, {}, false, &a, &err) || a.get("dest").empty() || a.get("cache").empty()) {
        fprintf(stderr, "farmctl: %s\n%s", err.empty() ? "srcsync fetch needs --dest and --cache" : err.c_str(), kSrcsyncUsage);
        return 2;
      }
      std::stringstream ss;
      ss << std::cin.rdbuf();
      Json manifest;
      if (!Json::parse(ss.str(), &manifest, &err)) { fprintf(stderr, "farmctl: the manifest on stdin is not JSON: %s\n", err.c_str()); return 1; }
      srcsync::FetchOptions o;
      o.dest = drv::expand_home(a.get("dest")); o.cache = drv::expand_home(a.get("cache")); o.base = drv::expand_home(a.get("base"));
      o.jobs = atoi(a.get("jobs", "8").c_str());
      o.mesh = a.all("mesh");
      o.log = log;
      double t0 = now();
      Json st = srcsync::fetch(manifest, o);
      st["seconds"] = static_cast<double>(static_cast<long long>((now() - t0) * 10)) / 10;
      printf("%s\n", st.dump().c_str());
      return 0;
    }
    if (cmd == "gc") {
      if (!parse_args(rest, {"farm-dir", "cache", "keep", "min-age"}, {}, false, &a, &err) || a.get("farm-dir").empty() || a.get("cache").empty()) {
        fprintf(stderr, "farmctl: %s\n%s", err.empty() ? "srcsync gc needs --farm-dir and --cache" : err.c_str(), kSrcsyncUsage);
        return 2;
      }
      srcsync::GcOptions o;
      o.farm_dir = drv::expand_home(a.get("farm-dir")); o.cache = drv::expand_home(a.get("cache"));
      o.keep = atoi(a.get("keep", "2").c_str());
      o.min_age = atoll(a.get("min-age", "1800").c_str());
      o.log = log;
      Json tasks = Json::object(), all = Json::array();
      FarmClient fc(default_local_endpoint(), "", 5);
      for (const char* st : {"running", "queued"}) {
        Reply r = fc.list(st, "", 500);
        if (r.ok()) for (const auto& t : r.body.get("tasks").arr()) {
          all.push(t);
          for (const auto& a : t.get("args").arr()) o.task_args.push_back(a.str());
        }
      }
      tasks["tasks"] = all;
      o.busy = srcsync::busy_trees(o.farm_dir, tasks);
      printf("%s\n", srcsync::gc(o).dump().c_str());
      return 0;
    }
  } catch (const std::exception& e) {
    fprintf(stderr, "farmctl: srcsync %s: %s\n", cmd.c_str(), e.what());
    return 1;
  }
  fprintf(stderr, "farmctl: unknown srcsync command '%s'\n%s", cmd.c_str(), kSrcsyncUsage);
  return 2;
}

}  // namespace farmd
