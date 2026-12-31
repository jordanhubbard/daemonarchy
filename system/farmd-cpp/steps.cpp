// SPDX-License-Identifier: BSD-2-Clause
#include "steps.hpp"

#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

#include "farm_driver.hpp"
#include "farm_exec.hpp"
#include "json.hpp"

namespace farmd::steps {

std::vector<Event> parse(const std::string& text, long long* consumed) {
  std::vector<Event> out;
  size_t end = text.rfind('\n');
  *consumed = end == std::string::npos ? 0 : static_cast<long long>(end + 1);
  std::istringstream is(text.substr(0, static_cast<size_t>(*consumed)));
  std::string line;
  while (std::getline(is, line)) {
    size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
    if (b == std::string::npos) continue;
    Event e;
    e.t = atoll(line.c_str());
    e.label = line.substr(a + 1, b - a - 1);
    if (e.label.rfind("@@//", 0) == 0) e.label = e.label.substr(2);
    e.step = line.substr(b + 1);
    if (!e.label.empty() && e.label != "@" && !e.step.empty()) out.push_back(e);   // "@" is a farm chunk's own first line
  }
  return out;
}

std::string age(long long s) {
  char b[32];
  if (s < 0) s = 0;
  if (s < 60) snprintf(b, sizeof b, "%llds", s);
  else if (s < 3600) snprintf(b, sizeof b, "%lldm%02llds", s / 60, s % 60);
  else snprintf(b, sizeof b, "%lldh%02lldm", s / 3600, s % 3600 / 60);
  return b;
}

std::string View::record(const std::string& event, const std::string& label, const std::string& step, const std::string& worker, long long elapsed) const {
  if (json_) {
    Json j = Json::object();
    j["event"] = event; j["label"] = label;
    if (!step.empty()) j["step"] = step;
    if (!worker.empty()) j["worker"] = worker;
    if (elapsed >= 0) j["elapsed_s"] = elapsed;
    j["done"] = static_cast<long long>(done_.size());
    j["total"] = total_ ? Json(static_cast<long long>(total())) : Json();
    return j.dump();
  }
  std::string what = event == "step" ? step : event == "failed" ? "FAILED" : event == "fetched" ? "fetched" : "done";
  std::string in = worker;
  if (elapsed >= 0) in += (in.empty() ? "" : ", ") + age(elapsed);
  if (event == "failed" && !step.empty()) in += (in.empty() ? "" : ", ") + std::string("in ") + step;
  return "===> [" + std::to_string(done_.size()) + "/" + (total_ ? std::to_string(total()) : std::string("?")) + "] " + label + ": " + what + (in.empty() ? "" : " (" + in + ")");
}

std::vector<std::string> View::feed(const std::vector<Event>& events, const std::string& worker, long long now) {
  std::vector<std::string> out;
  for (const Event& e : events) {
    const long long at = e.t ? e.t : now;
    if (e.step[0] == '+') {   // a completed action of a native rule: said once per label and kind
      if (done_.count(e.label) || !seen_.insert(e.label + "|" + e.step).second) continue;
      auto first = native_.emplace(e.label, at).first;
      out.push_back(record("step", e.label, e.step.substr(1), worker, at - first->second));
      continue;
    }
    if (!seen_.insert(e.label + "|" + e.step + "|" + std::to_string(e.t)).second) continue;
    if (e.step == "done") {
      for (auto& l : finished(e.label, true, e.t)) out.push_back(l);
      continue;
    }
    if (done_.count(e.label)) continue;
    auto it = running_.find(e.label);
    if (e.step == "fetched") {   // its sources are here; its recipe has not begun
      if (it == running_.end()) continue;
      out.push_back(record("fetched", e.label, "", worker, at - it->second.since));
      running_.erase(it);
      continue;
    }
    if (it == running_.end()) { ran_++; it = running_.emplace(e.label, Running{e.step, worker, at}).first; }
    it->second.step = e.step;
    it->second.worker = worker;
    out.push_back(record("step", e.label, e.step, worker, at - it->second.since));
  }
  return out;
}

std::vector<std::string> View::finished(const std::string& label, bool ok, long long now) {
  if (done_.count(label)) return {};
  auto it = running_.find(label);
  auto nat = native_.find(label);
  std::string worker, step;
  long long elapsed = -1;
  bool ran = false;
  if (it != running_.end()) {
    ran = true; worker = it->second.worker; step = it->second.step; elapsed = now - it->second.since;
    running_.erase(it);
  } else if (nat != native_.end()) {
    ran = true; elapsed = now - nat->second;
  }
  done_.insert(label);
  if (!ran && ok) return {};   // nothing ran (cached): counted, not announced
  return {record(ok ? "done" : "failed", label, ok ? "" : step, worker, elapsed)};
}

std::string View::summary(long long now, size_t most) const {
  if (running_.empty()) return "";
  std::vector<std::pair<long long, std::string>> by_age;
  for (const auto& kv : running_)
    by_age.push_back({kv.second.since, kv.first + " " + kv.second.step + " " + age(now - kv.second.since) + (kv.second.worker.empty() ? "" : " (" + kv.second.worker + ")")});
  std::sort(by_age.begin(), by_age.end());   // the longest running first: that is the one to ask about
  if (json_) {
    Json run = Json::array();
    for (const auto& x : by_age) {
      const std::string& label = x.second.substr(0, x.second.find(' '));
      const Running& r = running_.at(label);
      run.push(Json(Json::Obj{{"label", Json(label)}, {"step", Json(r.step)}, {"worker", Json(r.worker)}, {"elapsed_s", Json(now - r.since)}}));
    }
    return Json(Json::Obj{{"event", Json("running")}, {"done", Json(static_cast<long long>(done_.size()))}, {"total", total_ ? Json(static_cast<long long>(total())) : Json()}, {"running", run}}).dump();
  }
  std::string s = "---- " + std::to_string(done_.size()) + "/" + (total_ ? std::to_string(total()) : std::string("?")) + " done; " + std::to_string(by_age.size()) + " running: ";
  for (size_t i = 0; i < by_age.size() && i < most; i++) s += (i ? ", " : "") + by_age[i].second;
  if (by_age.size() > most) s += ", and " + std::to_string(by_age.size() - most) + " more";
  return s;
}

std::string output_record(const std::string& worker, const std::string& line) {
  Json j = Json::object();
  j["event"] = "output";
  if (!worker.empty()) j["worker"] = worker;
  const size_t bar = line.find("| ");
  if (line.rfind("//", 0) == 0 && bar != std::string::npos) { j["label"] = line.substr(0, bar); j["line"] = line.substr(bar + 2); }
  else j["line"] = line;
  return j.dump();
}

std::string action_events(const std::string& text, long long now) {
  std::string out;
  const size_t end = text.rfind('\n');
  std::istringstream is(text.substr(0, end == std::string::npos ? 0 : end + 1));
  std::string line;
  while (std::getline(is, line)) {
    if (line.rfind("{\"id\":{\"actionCompleted\"", 0) != 0) continue;
    Json j;
    if (!Json::parse(line, &j, nullptr)) continue;
    std::string label = j.get("id").get("actionCompleted").get("label").str();
    if (label.rfind("@@//", 0) == 0) label = label.substr(2);
    const std::string type = j.get("action").get("type").str();
    if (label.rfind("//", 0) != 0 || type.empty() || !j.get("action").get("success").as_bool(false)) continue;
    // bookkeeping Bazel does for itself, and the recipes, which report their own steps
    static const char* const skip[] = {"File", "Symlink", "Source", "Repo", "Bazel", "Template", "Middleman", "Runfiles", "CreateRunfiles", "UpstreamBuild", "CppModuleMap"};
    bool drop = false;
    for (const char* p : skip) drop = drop || type.rfind(p, 0) == 0;
    if (drop) continue;
    std::string step = type == "CppCompile" || type == "ObjcCompile" ? "compile" : type == "CppLink" ? "link" : type == "CppArchive" ? "archive" : type == "Genrule" ? "generate" : type == "TestRunner" ? "test" : type;
    std::transform(step.begin(), step.end(), step.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    out += std::to_string(now) + "\t" + label + "\t+" + step + "\n";
  }
  return out;
}

namespace {
volatile sig_atomic_t g_stop = 0;
void on_stop(int s) { g_stop = s; }

// What a file has gained since *off, whole lines only.
std::string new_lines(const std::string& path, long long* off) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return "";
  f.seekg(0, std::ios::end);
  const long long size = static_cast<long long>(f.tellg());
  if (size < *off) *off = 0;   // started again
  f.seekg(*off);
  std::string s(static_cast<size_t>(std::min(size - *off, 4LL << 20)), '\0');
  f.read(&s[0], static_cast<std::streamsize>(s.size()));
  s.resize(static_cast<size_t>(f.gcount()));
  size_t end = s.rfind('\n');
  s.resize(end == std::string::npos ? 0 : end + 1);
  *off += static_cast<long long>(s.size());
  return s;
}
long long size_of(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 ? static_cast<long long>(st.st_size) : 0; }
std::string first_line(const std::string& s) { return s.substr(0, s.find('\n')); }
// Of Bazel's own output, what is worth a line when the steps are already shown: errors, results, and its progress (the only word on targets with no recipe).
bool worth_showing(const std::string& l) {
  for (const char* p : {"ERROR:", "FAILED:", "Target ", "INFO: Elapsed", "INFO: Build", "INFO: Found", "[", "Loading:", "Analyzing:"})
    if (l.rfind(p, 0) == 0) return true;
  return false;
}
}  // namespace

int local_build(const std::vector<std::string>& labels, const std::vector<std::string>& flags_in, bool verbose, bool json) {
  const char* env_bazel = getenv("BAZEL");
  const std::string bazel = env_bazel && *env_bazel ? env_bazel : "bazel";
  std::vector<std::string> flags = flags_in;
  bool has_config = false;
  for (const auto& f : flags) has_config = has_config || f.rfind("--config=", 0) == 0;
  struct utsname u;
  if (!has_config && uname(&u) == 0 && std::string(u.sysname) == "FreeBSD")
    flags.push_back(std::string("--config=freebsd-") + (std::string(u.machine) == "amd64" ? "amd64" : "aarch64"));
  auto run = [&](std::vector<std::string> argv) { argv.insert(argv.begin(), bazel); return exec_capture(argv); };
  ExecResult info = run({"info", "output_base"});
  if (info.rc != 0) { fprintf(stderr, "%s", info.err.c_str()); return info.rc; }
  const std::string base = first_line(info.out), events = base + "/steps.events", output = base + "/steps.out";
  View view(0, json);
  {
    std::string set;
    for (const auto& l : labels) set += l + " ";
    fprintf(stderr, "farmctl: reading what %s is made of\n", set.c_str());
    std::vector<std::string> q = {"cquery", "kind('upstream_[a-z]+ rule', deps(set(" + set + ")))", "--output=label"};
    q.insert(q.end(), flags.begin(), flags.end());
    ExecResult r = run(q);
    if (r.rc == 0) view.total(std::max(labels.size(), static_cast<size_t>(std::count(r.out.begin(), r.out.end(), '\n'))));
  }
  unlink(events.c_str());
  unlink(output.c_str());
  char tmp[] = "/tmp/farmctl-build.XXXXXX", bep[] = "/tmp/farmctl-events.XXXXXX";
  int fd = mkstemp(tmp), bfd = mkstemp(bep);
  if (fd < 0 || bfd < 0) { perror("farmctl: mkstemp"); return 1; }
  close(bfd);
  std::vector<std::string> argv = {bazel, "build", "--curses=no", "--color=no", "--show_progress_rate_limit=10", "--build_event_publish_all_actions",
                                   std::string("--build_event_json_file=") + bep};
  argv.insert(argv.end(), flags.begin(), flags.end());
  argv.insert(argv.end(), labels.begin(), labels.end());
  g_stop = 0;
  signal(SIGINT, on_stop);
  signal(SIGTERM, on_stop);
  pid_t pid = fork();
  if (pid == 0) {
    std::vector<char*> a;
    for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    dup2(fd, 1);
    dup2(fd, 2);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(fd);
  long long ev_off = 0, out_off = 0, log_off = 0, bep_off = 0;
  time_t last_summary = time(nullptr);
  auto pump = [&]() {
    long long used = 0;
    std::string e = new_lines(events, &ev_off);
    const long long now = static_cast<long long>(time(nullptr));
    for (const auto& l : view.feed(parse(e, &used), "", now)) printf("%s\n", l.c_str());
    for (std::string a = new_lines(bep, &bep_off); !a.empty(); a = new_lines(bep, &bep_off)) {
      for (const auto& l : view.feed(parse(action_events(a, now), &used), "", now)) printf("%s\n", l.c_str());
      for (const auto& t : drv::fanout::built_targets(a, &used))
        for (const auto& l : view.finished(t, true, now)) printf("%s\n", l.c_str());
    }
    for (;;) {   // Bazel's own words: all of them with -v, else the ones that matter
      std::string chunk = new_lines(tmp, &log_off);
      if (chunk.empty()) break;
      std::istringstream is(chunk);
      std::string l;
      while (std::getline(is, l)) if (verbose || worth_showing(l)) fprintf(json ? stderr : stdout, "%s\n", l.c_str());   // json: stdout carries records only
    }
    if (verbose)
      for (std::string s = new_lines(output, &out_off); !s.empty(); s = new_lines(output, &out_off)) {
        if (!json) { fwrite(s.data(), 1, s.size(), stdout); continue; }
        std::istringstream is(s);
        for (std::string l; std::getline(is, l);) printf("%s\n", output_record("", l).c_str());
      }
    fflush(stdout);
  };
  int status = 0;
  bool interrupted = false;
  for (;;) {
    pid_t got = waitpid(pid, &status, WNOHANG);
    if (got == pid) break;
    if (got < 0) { status = 1 << 8; break; }
    if (g_stop && !interrupted) { kill(pid, SIGINT); interrupted = true; }
    pump();
    time_t now = time(nullptr);
    if (now - last_summary >= 30) {
      std::string s = view.summary(now);
      if (!s.empty()) printf("%s\n", s.c_str());
      last_summary = now;
    }
    usleep(500000);
  }
  usleep(1200000);   // the last lines of a recipe's logs are still being copied
  pump();
  unlink(tmp);
  unlink(bep);
  const int rc = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
  const std::string left = view.summary(static_cast<long long>(time(nullptr)));
  if (json) {
    printf("%s\n", Json(Json::Obj{{"event", Json("result")}, {"ok", Json(rc == 0)}, {"exit_status", Json(static_cast<long long>(rc))}, {"ran", Json(static_cast<long long>(view.ran()))}, {"done", Json(static_cast<long long>(view.done()))}}).dump().c_str());
    return rc;
  }
  if (rc != 0 && !left.empty()) printf("unfinished when the build stopped: %s\n", left.c_str());
  printf("farmctl: %s; %zu packages ran their recipes", rc == 0 ? "built" : "build failed", view.ran());
  if (rc == 0 && view.done() == view.ran()) printf(" (the rest were cached)");
  printf("\n");
  return rc;
}

}  // namespace farmd::steps
