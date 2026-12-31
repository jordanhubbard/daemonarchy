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
#include <set>
#include <fstream>
#include <sstream>
#include <thread>

#include "components.hpp"
#include "farm_exec.hpp"

namespace farmd {

namespace {
Json refuse(const std::string& why) { return Json(Json::Obj{{"ok", Json(false)}, {"error", Json(why)}}); }
std::string read_text(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
void write_text(const std::string& p, const std::string& s) { std::ofstream f(p, std::ios::binary); f << s; }
bool id_ok(const std::string& id) { return !id.empty() && id.size() < 64 && id.rfind("ui-", 0) == 0 && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos; }
void make_dirs(const std::string& p) { for (size_t i = 1; i <= p.size(); i++) if (i == p.size() || p[i] == '/') mkdir(p.substr(0, i).c_str(), 0700); }
}  // namespace

bool FleetBuilds::load(bool refresh, std::string* err) {
  const double now = static_cast<double>(time(nullptr));
  if (!refresh && cache_.is_array() && now - cached_at_ < o_.list_ttl) return true;
  ExecResult r = exec_capture({"sh", "-c", "cd \"$1\" && exec \"$2\" list --all --json", "sh", o_.repo, o_.farmctl}, nullptr, 600);
  Json j;
  std::string perr;
  if (r.rc != 0 || !Json::parse(r.out, &j, &perr)) { *err = "farmctl list failed: " + (r.err.empty() ? perr : r.err.substr(0, 400)); return false; }
  cache_ = j.get("components");
  cached_at_ = now;
  return true;
}

Json FleetBuilds::components(const std::string& patterns, size_t limit, bool refresh) {
  if (!enabled()) return refuse("start farmd-fleet with --repo to browse components");
  std::vector<std::string> pats;
  { std::istringstream is(patterns); for (std::string p; is >> p;) pats.push_back(p); }
  std::lock_guard<std::mutex> l(mu_);
  std::string err;
  if (!load(refresh, &err)) return refuse(err);
  Json out = Json::array();
  long long count = 0;
  for (const auto& c : cache_.arr()) {
    components::Component x{c.get("label").str(), c.get("package").str(), c.get("name").str(), c.get("kind").str()};
    if (!components::matches(x, pats)) continue;
    if (static_cast<size_t>(count++) < limit) out.push(c);
  }
  return Json(Json::Obj{{"ok", Json(true)}, {"count", Json(count)}, {"shown", Json(static_cast<long long>(out.arr().size()))}, {"components", out}});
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
  const std::string abi = q.get("abis").str();
  if (!abi.empty() && abi != "amd64" && abi != "aarch64" && abi != "amd64,aarch64") return refuse("abis must be amd64, aarch64 or both");
  std::vector<std::string> labels;
  for (const auto& x : q.get("labels").arr()) labels.push_back(x.str());
  if (labels.empty() || labels.size() > 200) return refuse("choose between 1 and 200 components");
  std::lock_guard<std::mutex> l(mu_);
  std::string err;
  if (!load(false, &err)) return refuse(err);
  std::set<std::string> known;
  for (const auto& c : cache_.arr()) known.insert(c.get("label").str());
  for (const auto& x : labels) if (!known.count(x)) return refuse("not a component: " + x.substr(0, 200));   // nothing else reaches the command line
  size_t running = 0;
  make_dirs(o_.dir);
  if (DIR* d = opendir(o_.dir.c_str())) {
    while (dirent* e = readdir(d)) if (id_ok(e->d_name) && state_of(e->d_name) == "running") running++;
    closedir(d);
  }
  if (running >= o_.max_running) return refuse("already running " + std::to_string(running) + " builds started here");
  const std::string id = "ui-" + std::to_string(time(nullptr)) + "-" + std::to_string(++seq_), dir = o_.dir + "/" + id;
  make_dirs(dir);
  std::vector<std::string> argv = {o_.farmctl, "build", "--farm", "--json"};   // no --report: that would send the records into its files
  if (!o_.farm_config.empty()) { argv.push_back("--config"); argv.push_back(o_.farm_config); }
  if (!abi.empty()) { argv.push_back("--abis"); argv.push_back(abi); }
  if (q.get("verbose").as_bool(false)) argv.push_back("-v");
  argv.insert(argv.end(), labels.begin(), labels.end());
  Json meta = Json::object();
  meta["id"] = id; meta["labels"] = q.get("labels"); meta["abis"] = abi; meta["started"] = static_cast<long long>(time(nullptr));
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

Json FleetBuilds::get(const std::string& id, size_t last) {
  if (!id_ok(id)) return refuse("no such build");
  const std::string dir = o_.dir + "/" + id;
  Json m;
  if (!Json::parse(read_text(dir + "/meta.json"), &m, nullptr)) return refuse("no such build");
  std::deque<std::string> lines;
  {
    std::ifstream f(dir + "/events.ndjson");
    for (std::string line; std::getline(f, line);) {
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
  const std::string log = read_text(dir + "/log");
  m["log_tail"] = log.size() > 4000 ? log.substr(log.size() - 4000) : log;
  return m;
}

}  // namespace farmd
