// Behavioural spec of the plain dashboard text, ported from tests/installer-progress.py and installer-progress-stats.py.
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "dashboard.h"

using namespace dainstall;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static std::string join(const std::vector<std::string> &v) {
  std::string o;
  for (auto &s : v) o += s + "\n";
  return o;
}
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
static std::string tmpdir() { char t[] = "/tmp/dashboard-test-XXXXXX"; if (!mkdtemp(t)) abort(); return t; }
static void write(const std::string &p, const std::string &t) { std::ofstream(p, std::ios::binary) << t; }
static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }

static std::string metric(int c, int t = 3) {
  return "{\"schema\":\"daemonarchy/installer-progress@1\",\"phase\":\"base\",\"label\":\"Release archives expanded\",\"current\":" +
         std::to_string(c) + ",\"total\":" + std::to_string(t) + ",\"unit\":\"archives\"}";
}

static void test_full_meter_is_not_completion_and_rows_fit() {
  Progress s;
  s.phase_changed("base");
  s.event(metric(3));
  auto before = s.key();
  for (const char *style : {"bars", "spectrum", "scope", "plain"})
    for (int width : {1, 8, 20, 80, 256}) {
      auto text = lines(s, style, width, true);
      for (auto &r : text) CHECK((int)r.size() <= std::min(width, 240));
      CHECK(!has(join(text), "Daemonarchy is installed."));
      CHECK(s.key() == before);
    }
  CHECK(has(join(lines(s, "bars", 80, true)), "next progress report"));
}

static void test_counts_say_nothing_of_installed() {
  Progress s;
  for (const char *l : {"@@phase fetch", "Number of packages to be fetched: 2"}) s.line(l);
  s.line("@@phase install");
  s.line("[ 1/2] Installing first-1.0...");
  CHECK(!has(join(lines(s, "bars", 120)), "installed"));
}

static void test_failed_journal_is_not_success() {
  Progress s(std::make_pair(std::string(64, 'a'), std::string(64, 'b')));
  s.phase_changed("install");
  s.failed = true;
  CHECK(!has(join(lines(s, "bars", 120, false, 0)), "Daemonarchy is installed."));
}

static void test_header_numbers() {
  double clock = 0;
  Progress s(std::nullopt, [&] { return clock; }, [&] { return 1.7e9 + clock; });
  s.expect = {"cuda"};
  s.line("@@phase fetch");
  s.line("@@plan {\"schema\":\"daemonarchy/install-plan@1\",\"packages\":1217,\"archives\":824,\"download_bytes\":3902332928,\"installed_bytes\":9}");
  clock += 12;
  auto rows = s.timeline.rows();
  auto stats = s.stats(rows, std::nullopt, clock);
  std::string text;
  for (auto &l : header_text(stats, s.timeline.total(), std::nullopt, 200, false)) text += (text.empty() ? "" : " | ") + l;
  for (const char *part : {"elapsed", "stage 7 of 11", "estimate", "packages 0 of 1,217 installed", "downloaded"})
    CHECK(has(text, part));
  auto narrow = header_text(stats, 12, std::nullopt, 30, true);
  for (auto &l : narrow) CHECK(l.size() <= 60);
  CHECK(!narrow.empty());
}

static std::string run_dashboard(const std::string &bin, const std::string &log, const std::string &status,
                                 const std::string &extra, int *code) {
  std::string out = tmpdir() + "/out";
  std::string cmd = bin + " " + log + " " + status + " --style plain " + extra + " > " + out + " 2>/dev/null";
  int rc = system(cmd.c_str());
  *code = WIFEXITED(rc) ? WEXITSTATUS(rc) : 255;
  return slurp(out);
}

static void test_process(const std::string &bin) {
  std::string d = tmpdir(), log = d + "/log", status = d + "/status", summary = d + "/summary";
  int code;
  write(log, "@@phase base\nError: failed\x1b[2J payload\n");
  write(status, "7\n");
  auto out = run_dashboard(bin, log, status, "", &code);
  CHECK(code == 7);
  CHECK(out.find('\x1b') == std::string::npos);
  CHECK(has(out, "failed payload"));
  CHECK(!has(out, "Daemonarchy is installed."));
  write(status, "corrupt");
  run_dashboard(bin, log, status, "", &code);
  CHECK(code == 1);

  std::string text = "@@phase finish\n";
  for (int i = 0; i < 40000; i++) text += "ordinary installer detail\n";
  write(log, text);
  write(status, "0\n");
  out = run_dashboard(bin, log, status, "", &code);
  CHECK(code == 0);
  CHECK(has(out.substr(out.rfind('\n', out.size() - 2) + 1), "Daemonarchy is installed."));
  CHECK(out.size() < 4096);

  write(log, "@@phase base\n@@progress " + metric(2) + "\n@@progress " + metric(1) + "\n");
  write(status, "0\n");
  out = run_dashboard(bin, log, status, "--summary-file " + summary, &code);
  CHECK(code == 0);
  CHECK(has(out, "Progress unavailable:"));
  CHECK(has(slurp(summary), "Progress unavailable:"));
  write(status, "3\n");
  run_dashboard(bin, log, status, "--summary-file " + summary, &code);
  CHECK(code == 3);
  CHECK(has(slurp(summary), "Installer stopped (exit 3)"));
  CHECK(has(slurp(summary), "Full install log: " + log));
  std::string exit_file = d + "/exit";
  run_dashboard(bin, log, status, "--exit-file " + exit_file, &code);
  CHECK(slurp(exit_file) == "3\n");
}

int main(int argc, char **argv) {
  test_full_meter_is_not_completion_and_rows_fit();
  test_counts_say_nothing_of_installed();
  test_failed_journal_is_not_success();
  test_header_numbers();
  if (argc > 1) test_process(argv[1]);
  if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
  puts("dashboard_test: ok");
  return 0;
}
