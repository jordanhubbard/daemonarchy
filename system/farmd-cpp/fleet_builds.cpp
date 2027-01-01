// SPDX-License-Identifier: BSD-2-Clause
#include "fleet_builds.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <ctime>
#include <deque>
#include <map>
#include <set>
#include <fstream>
#include <sstream>
#include <thread>

#include "components.hpp"
#include "farm_exec.hpp"
#include "fleet_fetch.hpp"
#include "system/common/posix.hpp"

namespace farmd {

namespace {
Json refuse(const std::string& why) { return Json(Json::Obj{{"ok", Json(false)}, {"error", Json(why)}}); }
std::string read_text(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
void write_text(const std::string& p, const std::string& s) { std::ofstream f(p, std::ios::binary); f << s; }
bool id_ok(const std::string& id) { return !id.empty() && id.size() < 64 && id.rfind("ui-", 0) == 0 && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos; }
void make_dirs(const std::string& p) { for (size_t i = 1; i <= p.size(); i++) if (i == p.size() || p[i] == '/') mkdir(p.substr(0, i).c_str(), 0700); }
}  // namespace

void FleetBuilds::refresh_listing(bool force) {
  std::shared_ptr<Listing> s = listing_;
  const double now = static_cast<double>(time(nullptr));
  std::lock_guard<std::mutex> l(s->mu);
  if (!s->index) {   // what the last run of the service read
    Json j;
    if (Json::parse(read_text(o_.dir + "/index.json"), &j, nullptr) && j.get("repo").str() == o_.repo && j.get("index").get("components").is_array()) {
      s->index = std::make_shared<const query::Index>(query::index_of(j.get("index")));
      s->at = static_cast<double>(j.get("at").as_int());
    }
  }
  if (s->running || (!force && s->index && now - s->at < o_.list_ttl)) return;
  if (!force && !s->error.empty() && now - s->asked < 60) return;   // a failing query is not repeated at every request
  s->running = true;
  s->asked = now;
  const FleetBuildsOptions o = o_;
  std::thread([s, o] {
    ExecResult r = exec_capture({"sh", "-c", "cd \"$1\" && exec \"$2\" list --all --index --json", "sh", o.repo, o.farmctl}, nullptr, 1800);
    Json j;
    std::string perr;
    const bool ok = r.rc == 0 && Json::parse(r.out, &j, &perr) && j.get("components").is_array();
    const long long at = static_cast<long long>(time(nullptr));
    std::shared_ptr<const query::Index> index;
    if (ok) {
      index = std::make_shared<const query::Index>(query::index_of(j));
      make_dirs(o.dir);
      const std::string path = o.dir + "/index.json";
      (void)dposix::write_file_atomic(
          path, Json(Json::Obj{{"repo", Json(o.repo)}, {"at", Json(at)}, {"index", j}}).dump());
    }
    std::lock_guard<std::mutex> l(s->mu);
    s->running = false;
    if (ok) { s->index = index; s->at = static_cast<double>(at); s->error.clear(); }
    else s->error = "farmctl list failed: " + (r.err.empty() ? perr : r.err.substr(0, 400));
  }).detach();
}

std::shared_ptr<const query::Index> FleetBuilds::index(std::string* err) {
  if (!enabled()) { *err = "start farmd-fleet with --repo to browse components"; return nullptr; }
  refresh_listing(false);
  std::lock_guard<std::mutex> l(listing_->mu);
  if (!listing_->index) *err = listing_->error.empty() ? "the list of components is still being read from the build graph: try again shortly" : listing_->error;
  return listing_->index;
}

bool FleetBuilds::select(const query::Index& index, const std::string& expression, std::set<std::string>* out, std::vector<std::string>* notes, std::string* err) const {
  std::string e = expression;
  if (e.find_first_not_of(" \t\n") == std::string::npos) e = "*";
  return query::select(index, e, o_.evidence ? o_.evidence : components::evidence(index.commit), out, notes, err);
}

void FleetBuilds::prewarm() { if (enabled()) refresh_listing(false); }

Json FleetBuilds::values(const std::string& property, const std::string& needle, size_t limit) {
  std::string err;
  const auto x = index(&err);
  if (!x) return refuse(err);
  return Json(Json::Obj{{"ok", Json(true)}, {"values", query::values_of(*x, property, needle, limit)}});
}

Json FleetBuilds::components(const std::string& expression, size_t offset, size_t limit, bool refresh, const std::vector<std::string>& parts) {
  if (!enabled()) return refuse("start farmd-fleet with --repo to browse components");
  refresh_listing(refresh);
  std::shared_ptr<const query::Index> x;
  long long age = 0;
  bool running = false;
  {
    std::lock_guard<std::mutex> l(listing_->mu);
    if (!listing_->index) {
      Json r = refuse(listing_->error.empty() ? "the list of components is being read from the build graph" : listing_->error);
      r["pending"] = listing_->error.empty();
      r["waited_s"] = static_cast<long long>(static_cast<double>(time(nullptr)) - listing_->asked);
      return r;
    }
    x = listing_->index;
    age = static_cast<long long>(static_cast<double>(time(nullptr)) - listing_->at);
    running = listing_->running;
  }
  std::set<std::string> found;
  std::vector<std::string> notes;
  std::string err;
  std::string parse_err;
  const Json tree = expression.find_first_not_of(" \t\n") == std::string::npos || expression == "*" ? Json() : query::tree_of(expression, &parse_err);
  if (!select(*x, expression, &found, &notes, &err)) {
    Json r = refuse(err);
    r["tree"] = tree;
    return r;
  }
  Json counts = Json::array();
  for (size_t k = 0; k < parts.size() && k < 60; k++) {
    std::set<std::string> s;
    std::vector<std::string> ignored;
    std::string e;
    counts.push(Json(select(*x, parts[k], &s, &ignored, &e) ? static_cast<long long>(s.size()) : -1LL));
  }
  Json out = Json::array();
  std::map<std::string, long long> cats, kinds;
  size_t count = 0;
  for (const auto& i : x->items) {
    if (!found.count(i.label)) continue;
    cats[components::category_of(i.package)]++;
    kinds[i.kind]++;
    const size_t at = count++;
    if (at >= offset && at - offset < limit)
      out.push(Json(Json::Obj{{"label", Json(i.label)}, {"package", Json(i.package)}, {"name", Json(i.name)}, {"kind", Json(i.kind)}, {"version", Json(i.version)},
                              {"license", Json(i.license)}}));
  }
  auto counted = [](const std::map<std::string, long long>& m) {
    Json a = Json::array();
    for (const auto& kv : m) a.push(Json(Json::Obj{{"id", Json(kv.first)}, {"count", Json(kv.second)}}));
    return a;
  };
  Json n = Json::array();
  for (const auto& s : notes) n.push(s);
  return Json(Json::Obj{{"ok", Json(true)}, {"tree", tree}, {"parts", counts}, {"total", Json(static_cast<long long>(x->items.size()))}, {"count", Json(static_cast<long long>(count))},
                        {"offset", Json(static_cast<long long>(offset))}, {"shown", Json(static_cast<long long>(out.arr().size()))}, {"categories", counted(cats)},
                        {"kinds", counted(kinds)}, {"components", out}, {"notes", n}, {"age_s", Json(age)}, {"refreshing", Json(running)}});
}

std::string FleetBuilds::state_of(const std::string& id) const {
  const std::string d = o_.dir + "/" + id;
  const std::string rc = read_text(d + "/exit");
  if (!rc.empty()) return atoi(rc.c_str()) == 0 ? "succeeded" : "failed";
  const long pid = atol(read_text(d + "/pid").c_str());
  return pid > 0 && kill(static_cast<pid_t>(pid), 0) == 0 ? "running" : "lost";
}

Json FleetBuilds::start(const Json& q) {
  if (!enabled()) return refuse("start farmd-fleet with --repo to build from the page");
  const std::string kind = q.get("kind").str().empty() ? "components" : q.get("kind").str();
  const bool release = kind == "world" || kind == "ports" || kind == "release", package = kind == "package";
  if (!release && !package && kind != "components") return refuse("no such kind of build");
  const std::string abi = q.get("abis").str();
  if (!abi.empty() && abi != "amd64" && abi != "aarch64" && abi != "amd64,aarch64") return refuse("abis must be amd64, aarch64 or both");
  if (package && abi != "amd64" && abi != "aarch64") return refuse("a package is of one architecture");
  std::vector<std::string> labels;
  for (const auto& x : q.get("labels").arr()) labels.push_back(x.str());
  if (release) labels.clear();
  const std::string expression = q.get("query").str();
  if (!release) {
    std::string err;
    const auto x = index(&err);
    if (!x) return refuse(err);
    if (labels.empty() && !expression.empty()) {
      std::set<std::string> found;
      std::vector<std::string> notes;
      if (!select(*x, expression, &found, &notes, &err)) return refuse(err);
      labels.assign(found.begin(), found.end());
    }
    const size_t most = package ? kMaxPackage : kMaxBuild;
    if (labels.empty()) return refuse("choose at least one component");
    if (labels.size() > most) return refuse(std::to_string(labels.size()) + " components are more than the " + std::to_string(most) + " one " + (package ? "download" : "build") + " takes: narrow the selection");
    std::set<std::string> known;
    for (const auto& i : x->items) known.insert(i.label);
    for (const auto& l : labels) if (!known.count(l) || !fetch::label_ok(l)) return refuse("not a component: " + l.substr(0, 200));   // nothing else reaches the command line
    if (labels.size() > kConfirm && q.get("confirm").as_int() != static_cast<long long>(labels.size())) {
      Json r = refuse("confirm the selection of " + std::to_string(labels.size()) + " components");
      r["needs_confirm"] = static_cast<long long>(labels.size());
      return r;
    }
  }
  std::lock_guard<std::mutex> l(mu_);
  size_t running = 0;
  make_dirs(o_.dir);
  if (DIR* d = opendir(o_.dir.c_str())) {
    while (dirent* e = readdir(d)) if (id_ok(e->d_name) && state_of(e->d_name) == "running") running++;
    closedir(d);
  }
  if (running >= o_.max_running) return refuse("already running " + std::to_string(running) + " builds started here");
  const std::string id = "ui-" + std::to_string(time(nullptr)) + "-" + std::to_string(++seq_), dir = o_.dir + "/" + id;
  make_dirs(dir);
  std::vector<std::string> config;
  if (!o_.farm_config.empty()) config = {"--config", o_.farm_config};
  std::vector<std::string> argv;
  if (release) {
    argv = {o_.farmctl, "build", kind, "--report", dir};   // the run's report, ledger and logs are kept beside the record of the request
  } else {
    argv = {o_.farmctl, "build", "--farm", "--json"};   // no --report: that would send the records into its files
  }
  argv.insert(argv.end(), config.begin(), config.end());
  if (!abi.empty()) { argv.push_back("--abis"); argv.push_back(abi); }
  if (q.get("verbose").as_bool(false) || !release) argv.push_back("-v");   // a component build keeps everything; the page shows the steps unless asked for all
  argv.insert(argv.end(), labels.begin(), labels.end());
  if (package) {   // build on the farm, then bring the files here; the arguments are positional, never part of the script's text
    std::vector<std::string> all = {"sh", "-c",
                                    "set -f; f=$1 abi=$2 out=$3 cfg=$4 n=$5; shift 5; labels=; while [ $n -gt 0 ]; do labels=\"$labels $1\"; shift; n=$((n-1)); done; "
                                    "\"$f\" \"$@\" && exec \"$f\" fetch ${cfg:+--config \"$cfg\"} --abi \"$abi\" -o \"$out\" $labels",
                                    "sh", o_.farmctl, abi, dir + "/package.tar.gz", o_.farm_config, std::to_string(labels.size())};
    all.insert(all.end(), labels.begin(), labels.end());   // label_ok: none has a space or a quote
    all.insert(all.end(), argv.begin() + 1, argv.end());
    argv = all;
  }
  Json meta = Json::object();
  meta["id"] = id; meta["kind"] = kind; meta["labels"] = Json::array(); for (const auto& x : labels) meta["labels"].push(x);
  meta["abis"] = abi; meta["started"] = static_cast<long long>(time(nullptr));
  write_text(dir + "/meta.json", meta.dump() + "\n");
  // everything the child needs is prepared before fork: a threaded process may only call async-signal-safe functions after it
  std::vector<char*> a;
  for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
  a.push_back(nullptr);
  const std::string out_path = dir + "/events.ndjson", log_path = dir + "/log";
  int out = open(out_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600), log = open(log_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (out < 0 || log < 0) { if (out >= 0) close(out); return refuse("cannot write " + dir); }
  pid_t pid = fork();
  if (pid == 0) {
    setsid();
    signal(SIGINT, SIG_DFL);
    if (chdir(o_.repo.c_str()) != 0) _exit(126);
    dup2(out, 1);
    dup2(log, 2);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(out);
  close(log);
  if (pid < 0) return refuse("cannot start farmctl");
  write_text(dir + "/pid", std::to_string(pid) + "\n");
  std::thread([pid, dir] {
    int st = 0;
    if (waitpid(pid, &st, 0) == pid) write_text(dir + "/exit", std::to_string(WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st)) + "\n");
  }).detach();
  return Json(Json::Obj{{"ok", Json(true)}, {"id", Json(id)}});
}

Json FleetBuilds::cancel(const std::string& id) {
  if (!id_ok(id) || state_of(id) != "running") return refuse("no such running build");
  const long pid = atol(read_text(o_.dir + "/" + id + "/pid").c_str());
  // the child made its own session: its group is the build and whatever it started, and nothing else
  if (pid <= 1 || getpgid(static_cast<pid_t>(pid)) != static_cast<pid_t>(pid) || kill(static_cast<pid_t>(-pid), SIGINT) != 0) return refuse("it cannot be interrupted");
  return Json(Json::Obj{{"ok", Json(true)}});
}

std::string FleetBuilds::log_text(const std::string& id) const {
  if (!id_ok(id)) return "";
  const std::string dir = o_.dir + "/" + id;
  if (read_text(dir + "/meta.json").empty()) return "";
  return "==== records ====\n" + read_text(dir + "/events.ndjson") + "\n==== messages ====\n" + read_text(dir + "/log");
}

std::string FleetBuilds::package_path(const std::string& id, std::string* name) const {
  if (!id_ok(id) || state_of(id) != "succeeded") return "";
  const std::string dir = o_.dir + "/" + id, p = dir + "/package.tar.gz";
  Json m;
  struct stat st;
  if (!Json::parse(read_text(dir + "/meta.json"), &m, nullptr) || m.get("kind").str() != "package" || stat(p.c_str(), &st) != 0) return "";
  const std::string label = m.get("labels").arr().empty() ? "package" : m.get("labels").arr()[0].str();
  std::string base = label.substr(label.rfind(':') == std::string::npos ? 0 : label.rfind(':') + 1);
  if (m.get("labels").arr().size() > 1) base = "components-" + std::to_string(m.get("labels").arr().size());
  for (auto& ch : base) if (!isalnum(static_cast<unsigned char>(ch)) && ch != '.' && ch != '-' && ch != '_' && ch != '+') ch = '_';
  *name = base + "-" + m.get("abis").str() + ".tar.gz";
  return p;
}

Json FleetBuilds::list() {
  std::vector<std::string> ids;
  if (DIR* d = opendir(o_.dir.c_str())) {
    while (dirent* e = readdir(d)) if (id_ok(e->d_name)) ids.push_back(e->d_name);
    closedir(d);
  }
  std::sort(ids.rbegin(), ids.rend());
  if (ids.size() > 30) ids.resize(30);
  Json a = Json::array();
  for (const auto& id : ids) {
    Json m;
    if (!Json::parse(read_text(o_.dir + "/" + id + "/meta.json"), &m, nullptr)) continue;
    m["state"] = state_of(id);
    a.push(m);
  }
  return Json(Json::Obj{{"ok", Json(true)}, {"builds", a}});
}

Json FleetBuilds::get(const std::string& id, size_t last, bool output) {
  if (!id_ok(id)) return refuse("no such build");
  const std::string dir = o_.dir + "/" + id;
  Json m;
  if (!Json::parse(read_text(dir + "/meta.json"), &m, nullptr)) return refuse("no such build");
  std::deque<std::string> lines;
  {
    std::ifstream f(dir + "/events.ndjson");
    for (std::string line; std::getline(f, line);) {
      if (!output && line.find("\"event\":\"output\"") != std::string::npos) continue;
      lines.push_back(line);
      if (lines.size() > last) lines.pop_front();
    }
  }
  Json ev = Json::array();
  for (const auto& line : lines) {
    Json j;
    if (Json::parse(line, &j, nullptr) && j.get("event").str() != "result") ev.push(j);
  }
  m["ok"] = true;
  m["state"] = state_of(id);
  m["events"] = ev;
  std::string name;
  if (!package_path(id, &name).empty()) m["package"] = name;
  const std::string log = read_text(dir + "/log");
  m["log_tail"] = log.size() > 4000 ? log.substr(log.size() - 4000) : log;
  return m;
}

}  // namespace farmd
