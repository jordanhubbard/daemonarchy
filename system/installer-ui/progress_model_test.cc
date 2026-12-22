// Behavioural spec of the progress model, ported from the model-level tests of tests/installer-progress.py.
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "progress_model.h"

using namespace dainstall;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define CHECK_NEAR(a, b) CHECK(std::fabs((a) - (b)) < 1e-6)

static std::string metric(int64_t current = 1, int64_t total = 3, const char *cur_text = nullptr) {
  std::ostringstream o;
  o << "{\"schema\":\"daemonarchy/installer-progress@1\",\"phase\":\"base\",\"label\":\"Release archives expanded\",\"current\":"
    << (cur_text ? cur_text : std::to_string(current)) << ",\"total\":" << total << ",\"unit\":\"archives\"}";
  return o.str();
}

static std::string package(int seq = 1, int current = 0, const char *state = "started", const char *input = nullptr,
                           const char *packages = nullptr) {
  std::string a(64, 'a'), b(64, 'b');
  std::ostringstream o;
  o << "{\"schema\":\"daemonarchy/package-progress-event@1\",\"phase\":\"download\",\"input_sha256\":\"" << (input ? input : a.c_str())
    << "\",\"repository_database_sha256\":\"" << b << "\",\"sequence\":" << seq << ",\"state\":\"" << state
    << "\",\"verified_bytes\":" << current << ",\"total_bytes\":100,\"verified_packages\":"
    << (packages ? packages : (current == 100 ? "1" : "0")) << ",\"total_packages\":1}";
  return o.str();
}

static std::pair<std::string, std::string> pins() { return {std::string(64, 'a'), std::string(64, 'b')}; }

static bool throws(Progress &s, const std::string &json) {
  try { s.event(json); } catch (const std::invalid_argument &) { return true; }
  return false;
}

static std::string tmpdir() {
  char t[] = "/tmp/progress-model-test-XXXXXX";
  if (!mkdtemp(t)) abort();
  return t;
}
static void write(const std::string &path, const std::string &text, bool append = false) {
  std::ofstream f(path, append ? std::ios::app | std::ios::binary : std::ios::binary);
  f << text;
}
static std::string slurp(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
static Row row(const std::vector<Row> &rows, const std::string &key) {
  for (auto &r : rows) if (r.key == key) return r;
  return Row{"", "", "absent", std::nullopt, std::nullopt};
}

static void test_counts_ignore_fetch_starts_and_duplicates() {
  Progress s;
  for (const char *l : {"@@phase fetch", "Number of packages to be fetched: 2", "Fetching one.pkg: 30% 1 MiB",
                        "Fetching one.pkg: 100% 2 MiB", "Fetching one.pkg: 100% 2 MiB"})
    s.line(l);
  CHECK(s.meter && s.meter->current == 1 && s.meter->total == 2);
  s.line("Number of packages to be fetched: 1");
  CHECK(!s.meter);
  s.line("Fetching two.pkg: 100%");
  CHECK(s.meter && s.meter->current == 1 && s.meter->total == 1);
  s.line("@@phase install");
  s.line("[ 1/2] Installing first-1.0...");
  CHECK(s.meter && s.meter->label == "Processing package position");
}

static void test_journal_pins_sequence_monotone() {
  Progress s(pins());
  s.line(package(), true);
  s.line(package(2, 100, "verified"), true);
  CHECK(s.meter && s.meter->current == 100 && s.meter->total == 100);
  auto before = s.meter->current;
  s.line(package(2, 100, "verified"), true);
  CHECK(s.warning.find("sequence") != std::string::npos);
  CHECK(s.meter->current == before);
  std::string c(64, 'c');
  for (const std::string &r : {package(1, 0, "started", c.c_str()), package(3, 99, "verified"), package(3, 0, "started", nullptr, "true")}) {
    Progress o(pins());
    o.line(r, true);
    CHECK(!o.warning.empty());
  }
  Progress invalid;
  invalid.line(package(), true);
  CHECK(invalid.warning == "Unbound package progress");
}

static void test_recorded_journal() {
  std::string fixture = "tests/fixtures/installer-progress/native-acquisition.jsonl";
  std::string text = slurp(fixture);
  std::vector<std::string> rows;
  std::stringstream in(text);
  for (std::string l; std::getline(in, l);) rows.push_back(l);
  CHECK(rows.size() == 16);
  // The provenance names the pins; they are the ones in the journal itself.
  std::string prov = slurp("tests/fixtures/installer-progress/native-acquisition-provenance.json");
  auto field = [&](const std::string &key) {
    size_t a = prov.find("\"" + key + "\""); a = prov.find('"', prov.find(':', a)) + 1;
    return prov.substr(a, prov.find('"', a) - a);
  };
  Progress s(std::make_pair(field("input_sha256"), field("repository_database_sha256")));
  for (auto &r : rows) { s.line(r, true); CHECK(s.warning.empty()); }
  CHECK(s.sequence == 16);
  CHECK(s.meter && s.meter->current == 29831 && s.meter->total == 29831);
  CHECK(s.item == "8 of 8 archives verified");
}

static void test_journal_cannot_rewind_or_turn_failure_into_success() {
  Progress s(pins());
  s.phase_changed("install");
  s.line(package(), true);
  CHECK(s.phase == "install");
  s.line(package(2, 0, "failed"), true);
  CHECK(s.failed);
  CHECK(title(s, 0) != "Daemonarchy is installed.");
}

static void test_invalid_counters_and_escapes() {
  Progress s;
  s.phase_changed("base");
  s.event(metric(2));
  CHECK(throws(s, metric(-1)));
  CHECK(throws(s, metric(0, 3, "true")));
  CHECK(throws(s, metric(0, 3, "1.5")));
  CHECK(throws(s, metric(4)));
  s.line("@@progress " + metric(1));
  CHECK(s.warning.find("backwards") != std::string::npos);
  CHECK(s.meter->current == 2);
  CHECK(clean("\x1b]2;title\x07hello\x1b[2J\r\nworld").find('\x1b') == std::string::npos);
  CHECK(clean("\x1b]2;title\x07hello\x1b[2J\r\nworld") == "hello  world");
}

static void test_tail() {
  std::string dir = tmpdir(), path = dir + "/log";
  write(path, "@@pha");
  Tail reader(path);
  Progress s;
  reader.poll(s);
  CHECK(s.phase == "start");
  write(path, "se base\n@@progress " + metric() + "\n", true);
  reader.poll(s);
  CHECK(s.meter && s.meter->current == 1);
  int64_t old = reader.offset;
  write(path, std::string(1024 * 1024, 'x'), true);
  reader.poll(s);
  CHECK(reader.offset - old <= 256 * 1024);
  CHECK(reader.pending.size() <= 65536);
  write(dir + "/new", "@@phase disk\n");
  rename((dir + "/new").c_str(), path.c_str());
  reader.poll(s);
  CHECK(s.phase == "disk");
  CHECK(!s.meter);
  CHECK(s.warning.find("restarted") != std::string::npos);
}

static void test_status_and_sanitized_failure() {
  std::string dir = tmpdir(), log = dir + "/log", status = dir + "/status";
  write(log, "@@phase base\nError: failed\x1b[2J payload\n");
  write(status, "7\n");
  Monitor m(log, status);
  auto r = m.poll();
  CHECK(r && *r == 7);
  std::string snap = m.snapshot_json();
  CHECK(snap.find('\x1b') == std::string::npos);
  CHECK(snap.find("failed payload") != std::string::npos);
  CHECK(snap.find("Daemonarchy is installed.") == std::string::npos);
  write(status, "corrupt");
  bool bad = false;
  try { Monitor(log, status).poll(); } catch (const std::invalid_argument &) { bad = true; }
  CHECK(bad);
}

static void test_completed_owner_after_backlog() {
  std::string dir = tmpdir(), log = dir + "/log", status = dir + "/status", text = "@@phase finish\n";
  for (int i = 0; i < 40000; i++) text += "ordinary installer detail\n";
  write(log, text);
  write(status, "0\n");
  Monitor m(log, status);
  auto r = m.poll();
  CHECK(r && *r == 0);
  CHECK(title(m.state, r) == "Daemonarchy is installed.");
  CHECK(m.snapshot_json().size() < 4096 * 4);
}

static void test_warning_beside_success() {
  std::string dir = tmpdir(), log = dir + "/log", status = dir + "/status";
  write(log, "@@phase base\n@@progress " + metric(2) + "\n@@progress " + metric(1) + "\n");
  write(status, "0\n");
  Monitor m(log, status);
  m.poll();
  CHECK(!m.state.warning.empty());
  CHECK(m.result && *m.result == 0);
  CHECK(title(m.state, m.result) == "Installer exited 0; progress record needs inspection");
  int done = 0;
  for (auto &e : m.events.rows) if (e.kind == "done") { done++; CHECK(e.succeeded); }
  CHECK(done == 1);
  write(status, "3\n");
  Monitor m3(log, status);
  m3.poll();
  CHECK(title(m3.state, m3.result).find("Installer stopped (exit 3)") == 0);
}

static void test_timeline() {
  double clock = 1000.0;
  Progress s(std::nullopt, [&] { return clock; }, [] { return 1700005000.0; });
  for (const char *l : {"@@phase disk", "@@step partition 1700004900", "@@step pool 1700004930", "@@phase base",
                        "@@step base 1700004960"})
    s.line(l);
  auto rows = s.timeline.rows();
  CHECK(row(rows, "partition").state == "done");
  CHECK_NEAR(*row(rows, "partition").elapsed, 30.0);
  CHECK(row(rows, "encrypt").state == "skipped");
  CHECK_NEAR(*row(rows, "pool").elapsed, 30.0);
  CHECK(row(rows, "base").state == "active");
  CHECK_NEAR(*row(rows, "base").elapsed, 40.0);
  CHECK(row(rows, "cuda").state == "absent");
  clock += 5;
  CHECK_NEAR(s.timeline.total(), 105.0);
  s.line("@@step partition 1700004999");
  CHECK(s.timeline.active == "base");
  s.line("@@step encrypt 99999999999");
  CHECK(s.timeline.active == "encrypt");
  CHECK(s.encrypted);
  s.timeline.finish(true);
  CHECK(row(s.timeline.rows(), "encrypt").state == "failed");
}

static void test_ticker_and_targets() {
  Progress s;
  for (const char *l : {"@@phase fetch", "Fetching meta.conf: . done", "Number of packages to be fetched: 3",
                        "Fetching data: .......... done", "Fetching meta.conf: . done",
                        "Fetching bash-5.3.20: .......... done", "Fetching sddm-0.21.0.36_7: .......... done"})
    s.line(l);
  CHECK(s.meter && s.meter->current == 2 && s.meter->total == 3);
  CHECK((std::vector<std::string>(s.ticker.names.begin(), s.ticker.names.end()) ==
         std::vector<std::string>{"bash-5.3.20", "sddm-0.21.0.36_7"}));
  for (const char *l : {"@@phase install", "[ 1/2] Installing indexinfo-0.3.1_1...",
                        "[ 1/2] Extracting indexinfo-0.3.1_1: .... done", "[ 2/2] Installing bash-5.3.20...",
                        "pkg: POST-INSTALL script failed"})
    s.line(l);
  CHECK(s.ticker.kind == "install");
  CHECK(s.ticker.current == 2 && s.ticker.total == 2);
  CHECK((std::vector<std::string>(s.ticker.names.begin(), s.ticker.names.end()) ==
         std::vector<std::string>{"indexinfo-0.3.1_1", "bash-5.3.20"}));
  CHECK(s.item == "bash-5.3.20");
  CHECK(!s.ticker.rate(monotonic_now()));
  s.line("@@target disk nda0");
  s.line("@@target pool zroot");
  s.line("@@target disk ../../etc/passwd");
  CHECK(s.target_disk == "nda0" && s.target_pool == "zroot");
}

static void test_plan_and_stats() {
  double clock = 0.0;
  Progress s(std::nullopt, [&] { return clock; }, [&] { return 1700000000.0 + clock; });
  s.line("@@phase fetch");
  s.line("@@plan {\"schema\":\"daemonarchy/install-plan@1\",\"packages\":4,\"archives\":4,\"download_bytes\":4194304,\"installed_bytes\":9}");
  CHECK(s.plan && s.plan->packages == 4);
  s.line("@@plan {\"schema\":\"daemonarchy/install-plan@1\",\"packages\":0,\"archives\":0,\"download_bytes\":0,\"installed_bytes\":0}");
  CHECK(!s.warning.empty());
  for (int i = 1; i <= 4; i++) {
    clock += 5;
    s.line("@@fetch {\"schema\":\"daemonarchy/pkg-fetch@1\",\"archives\":" + std::to_string(i) + ",\"bytes\":" +
           std::to_string(i * 1048576) + ",\"file\":\"x\",\"file_bytes\":0,\"file_total\":0}");
  }
  auto rows = s.timeline.rows();
  auto stats = s.stats(rows, std::nullopt, clock);
  CHECK(stats.bytes.done == 4194304 && stats.bytes.total == 4194304 && stats.bytes.exact);
  CHECK(stats.bytes.rate && std::fabs(*stats.bytes.rate - 1048576.0 / 5) < 1.0);
  CHECK(stats.percent && *stats.percent <= 99.0);
  double first = *stats.percent;
  clock += 1;
  CHECK(*s.stats(rows, std::nullopt, clock).percent >= first);  // never moves backwards
  auto done = s.stats(rows, 0, clock);
  CHECK(done.percent && *done.percent == 100.0);
  CHECK(!done.eta);
  auto failed = s.stats(rows, 3, clock);
  CHECK(!failed.percent);
}

int main() {
  test_counts_ignore_fetch_starts_and_duplicates();
  test_journal_pins_sequence_monotone();
  test_recorded_journal();
  test_journal_cannot_rewind_or_turn_failure_into_success();
  test_invalid_counters_and_escapes();
  test_tail();
  test_status_and_sanitized_failure();
  test_completed_owner_after_backlog();
  test_warning_beside_success();
  test_timeline();
  test_ticker_and_targets();
  test_plan_and_stats();
  if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
  puts("progress_model_test: ok");
  return 0;
}
