// progress-dashboard: the installer's progress view. The plain (serial) view and the full-screen view (fullscreen.cc, on //system/visual),
// the final summary and the exit-file protocol.
#include <unistd.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>

#include "dashboard.h"
#include "activity.h"
#include "fullscreen.h"
#include "sound.h"
#include "system/common/posix.hpp"

using namespace dainstall;

static volatile sig_atomic_t g_signal = 0;
static void on_signal(int s) { g_signal = s; }

static void record_summary(const std::string &path, const std::vector<std::string> &rows) {
  if (path.empty()) return;
  std::string body;
  for (auto &r : rows) { body += r; body += '\n'; }
  dposix::WriteOptions opt;
  opt.fsync_file = false;
  (void)dposix::write_file_atomic(path, body, opt);
}

int main(int argc, char **argv) {
  std::string style = getenv("DAEMONARCHY_PROGRESS_STYLE") ? getenv("DAEMONARCHY_PROGRESS_STYLE") : "spectrum";
  std::string events, input_pin, repo_pin, exit_file, summary_file;
  std::vector<std::string> pos;
  for (int i = 1; i < argc; i++) {
    auto val = [&](std::string &dst) { if (i + 1 < argc) dst = argv[++i]; };
    if (!strcmp(argv[i], "--style")) val(style);
    else if (!strcmp(argv[i], "--events")) val(events);
    else if (!strcmp(argv[i], "--input-pin")) val(input_pin);
    else if (!strcmp(argv[i], "--repository-pin")) val(repo_pin);
    else if (!strcmp(argv[i], "--exit-file")) val(exit_file);
    else if (!strcmp(argv[i], "--summary-file")) val(summary_file);
    else pos.push_back(argv[i]);
  }
  if (pos.size() != 2) { fprintf(stderr, "usage: progress-dashboard LOG STATUS [--style S] [--events F --input-pin P --repository-pin P] [--exit-file F] [--summary-file F]\n"); return 2; }
  if (style != "bars" && style != "spectrum" && style != "scope" && style != "plain") style = "spectrum";
  std::optional<std::pair<std::string, std::string>> pins;
  if (!events.empty()) {
    auto hex = [](const std::string &s) {
      if (s.size() != 64) return false;
      for (char c : s) if (!isxdigit((unsigned char)c) || isupper((unsigned char)c)) return false;
      return true;
    };
    if (!hex(input_pin) || !hex(repo_pin)) { fprintf(stderr, "--events requires the exact input and repository SHA-256 pins\n"); return 2; }
    pins = std::make_pair(input_pin, repo_pin);
  }
  std::set<std::string> expect;
  if (const char *e = getenv("DAEMONARCHY_EXPECT_STAGES")) {
    std::string cur;
    for (const char *p = e;; p++) {
      if (*p == ',' || *p == 0) { if (stage_index(cur) >= 0) expect.insert(cur); cur.clear(); if (!*p) break; }
      else if (*p != ' ') cur += *p;
    }
  }
  signal(SIGINT, on_signal); signal(SIGTERM, on_signal); signal(SIGHUP, on_signal);
  Monitor monitor(pos[0], pos[1], events, pins, monotonic_now, wall_now, expect);
  std::shared_ptr<Activity> activity_ptr;
  if (!getenv("DAEMONARCHY_ACTIVITY") || strcmp(getenv("DAEMONARCHY_ACTIVITY"), "off")) {
    activity_ptr = std::make_shared<Activity>(std::shared_ptr<CounterSource>(counters()));
    attach_activity(monitor, activity_ptr);
  }
  const char *term = getenv("TERM");
  bool interactive = style != "plain" && isatty(1) && term && *term && strcmp(term, "dumb");
  if (interactive) {
    RunOptions ro;
    ro.style = style; ro.summary_file = summary_file; ro.exit_file = exit_file; ro.log = pos[0];
    bool done = false;
    int rc = run_interactive(monitor, activity_ptr, ro, done);
    if (!exit_file.empty() && done) {
      { std::ofstream f(exit_file); f << rc << '\n'; }
      if (getenv("TMUX")) (void)!system("tmux kill-session >/dev/null 2>&1");
    }
    return rc;
  }
  std::string plain_style = style == "plain" ? "bars" : style;
  std::unique_ptr<sound::Client> sclient;
  std::unique_ptr<sound::Director> director;
  try { sclient = std::make_unique<sound::Client>(sound::current_env()); director = std::make_unique<sound::Director>(*sclient); } catch (...) { director.reset(); }
  std::string previous;
  int code = 1;
  bool finished = false;
  try {
    for (;;) {
      if (g_signal) return 128 + g_signal;
      monitor.poll();
      if (director) {
        try {
          ActivityValues *cur = activity_ptr && activity_ptr->current ? &*activity_ptr->current : nullptr;
          static const std::map<std::string, double> none;
          director->feed(monitor.events.rows, monitor.result.has_value(), cur, activity_ptr ? activity_ptr->peaks : none);
        } catch (...) { director.reset(); }
      }
      bool idle = monitor.idle_seconds() >= 5;
      auto stats = monitor.state.stats(monitor.state.timeline.rows(), monitor.result, monotonic_now());
      std::string key = monitor.state.key() + (idle ? "|i|" : "|a|") + (monitor.result ? std::to_string(*monitor.result) : "-");
      if (key != previous) {
        auto header = header_text(stats, monitor.state.timeline.total(), monitor.result, 200, false);
        auto body = lines(monitor.state, plain_style, 120, idle, monitor.result);
        std::string out;
        for (auto &h : header) out += (out.empty() ? "" : " | ") + h;
        for (auto &b : body) out += (out.empty() ? "" : " | ") + b;
        std::cout << out << std::endl;
        previous = key;
      }
      if (monitor.result) { code = *monitor.result; finished = true; break; }
      usleep(200000);
    }
  } catch (const std::exception &e) {
    fprintf(stderr, "Dashboard unavailable: %s\n", clean(e.what()).c_str());
    return 1;
  }
  record_summary(summary_file, final_summary(monitor, plain_style, 120, pos[0]));
  if (!exit_file.empty() && finished) { std::ofstream f(exit_file); f << code << '\n'; }
  return code;
}
