// progress-dashboard: the installer's progress view. This build implements the plain (serial, non-interactive)
// view, the final summary and the exit-file protocol; the full-screen view is added on //system/visual.
#include <unistd.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>

#include "dashboard.h"
#include "activity.h"

using namespace dainstall;

static volatile sig_atomic_t g_signal = 0;
static void on_signal(int s) { g_signal = s; }

static void record_summary(const std::string &path, const std::vector<std::string> &rows) {
  if (path.empty()) return;
  std::string tmp = path + ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary);
    for (auto &r : rows) f << r << '\n';
    if (!f) return;
  }
  rename(tmp.c_str(), path.c_str());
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
  if (!getenv("DAEMONARCHY_ACTIVITY") || strcmp(getenv("DAEMONARCHY_ACTIVITY"), "off"))
    attach_activity(monitor, std::make_shared<Activity>(std::shared_ptr<CounterSource>(counters())));
  std::string plain_style = style == "plain" ? "bars" : style;
  std::string previous;
  int code = 1;
  bool finished = false;
  try {
    for (;;) {
      if (g_signal) return 128 + g_signal;
      monitor.poll();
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
