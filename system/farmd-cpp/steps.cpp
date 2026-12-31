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

#include "farm_exec.hpp"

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

std::string View::head(const std::string& label) const {
  return "===> [" + std::to_string(done_.size()) + "/" + (total_ ? std::to_string(total_) : std::string("?")) + "] " + label + ": ";
}

std::vector<std::string> View::feed(const std::vector<Event>& events, const std::string& worker, long long now) {
  std::vector<std::string> out;
  for (const Event& e : events) {
    if (!seen_.insert(e.label + "|" + e.step + "|" + std::to_string(e.t)).second) continue;
    if (e.step == "done") {
      for (auto& l : finished(e.label, true, e.t)) out.push_back(l);
      continue;
    }
    if (done_.count(e.label)) continue;
    auto it = running_.find(e.label);
    if (it == running_.end()) { ran_++; it = running_.emplace(e.label, Running{e.step, worker, e.t ? e.t : now}).first; }
    it->second.step = e.step;
    it->second.worker = worker;
    out.push_back(head(e.label) + e.step + " (" + (worker.empty() ? "" : worker + ", ") + age((e.t ? e.t : now) - it->second.since) + ")");
  }
  return out;
}

std::vector<std::string> View::finished(const std::string& label, bool ok, long long now) {
  if (done_.count(label)) return {};
  auto it = running_.find(label);
  std::string how = ok ? "done" : "FAILED";
  const bool ran = it != running_.end();
  if (ran) {
    how += " (" + (it->second.worker.empty() ? "" : it->second.worker + ", ") + age(now - it->second.since) + (ok ? "" : ", in " + it->second.step) + ")";
    running_.erase(it);
  }
  done_.insert(label);
  if (!ran && ok) return {};   // no recipe ran (cached, or not a package with one): counted, not announced
  return {head(label) + how};
}

std::string View::summary(long long now, size_t most) const {
  if (running_.empty()) return "";
  std::vector<std::pair<long long, std::string>> by_age;
  for (const auto& kv : running_)
    by_age.push_back({kv.second.since, kv.first + " " + kv.second.step + " " + age(now - kv.second.since) + (kv.second.worker.empty() ? "" : " (" + kv.second.worker + ")")});
  std::sort(by_age.begin(), by_age.end());   // the longest running first: that is the one to ask about
  std::string s = "---- " + std::to_string(done_.size()) + "/" + (total_ ? std::to_string(total_) : std::string("?")) + " done; " + std::to_string(by_age.size()) + " running: ";
  for (size_t i = 0; i < by_age.size() && i < most; i++) s += (i ? ", " : "") + by_age[i].second;
  if (by_age.size() > most) s += ", and " + std::to_string(by_age.size() - most) + " more";
  return s;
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

int local_build(const std::vector<std::string>& labels, const std::vector<std::string>& flags_in, bool verbose) {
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
  View view;
  {
    std::string set;
    for (const auto& l : labels) set += l + " ";
    fprintf(stderr, "farmctl: reading what %s is made of\n", set.c_str());
    std::vector<std::string> q = {"cquery", "kind('upstream_[a-z]+ rule', deps(set(" + set + ")))", "--output=label"};
    q.insert(q.end(), flags.begin(), flags.end());
    ExecResult r = run(q);
    if (r.rc == 0) view.total(static_cast<size_t>(std::count(r.out.begin(), r.out.end(), '\n')));
  }
  unlink(events.c_str());
  unlink(output.c_str());
  char tmp[] = "/tmp/farmctl-build.XXXXXX";
  int fd = mkstemp(tmp);
  if (fd < 0) { perror("farmctl: mkstemp"); return 1; }
  std::vector<std::string> argv = {bazel, "build", "--curses=no", "--color=no", "--show_progress_rate_limit=10"};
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
  long long ev_off = 0, out_off = 0, log_off = 0;
  time_t last_summary = time(nullptr);
  auto pump = [&]() {
    long long used = 0;
    std::string e = new_lines(events, &ev_off);
    for (const auto& l : view.feed(parse(e, &used), "", static_cast<long long>(time(nullptr)))) printf("%s\n", l.c_str());
    for (;;) {   // Bazel's own words: all of them with -v, else the ones that matter
      std::string chunk = new_lines(tmp, &log_off);
      if (chunk.empty()) break;
      std::istringstream is(chunk);
      std::string l;
      while (std::getline(is, l)) if (verbose || worth_showing(l)) printf("%s\n", l.c_str());
    }
    if (verbose) for (std::string s = new_lines(output, &out_off); !s.empty(); s = new_lines(output, &out_off)) fwrite(s.data(), 1, s.size(), stdout);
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
  const int rc = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
  const std::string left = view.summary(static_cast<long long>(time(nullptr)));
  if (rc != 0 && !left.empty()) printf("unfinished when the build stopped: %s\n", left.c_str());
  printf("farmctl: %s; %zu packages ran their recipes", rc == 0 ? "built" : "build failed", view.ran());
  if (rc == 0 && view.done() == view.ran()) printf(" (the rest were cached)");
  printf("\n");
  return rc;
}

}  // namespace farmd::steps
