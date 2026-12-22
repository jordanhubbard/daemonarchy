// The progress statistics driven by a trimmed copy of the real complete install log (MSI Raider 18, 1.4.1 candidate,
// 2026-10-30: 49.6 minutes, 1,217 packages, 824 archives): ported from tests/installer-progress-stats.py (the model,
// statistics and plain header; the rendered stage table moves with the full-screen view).
// The fixture is xz-compressed, so the test decodes it with the host's xz.
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>

#include "dashboard.h"
#include "json_lite.h"
#include "progress_model.h"

using namespace dainstall;
static int failures = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__); failures++; } } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs((double)(a) - (double)(b)) <= (tol))

static const int64_t PACKAGES = 1217;
static std::string g_fixture_dir;

static std::string xz_decode(const std::string &path) {
  std::string out;
  FILE *p = popen(("xz -dc '" + path + "'").c_str(), "r");
  if (!p) return out;
  char b[65536];
  size_t n;
  while ((n = fread(b, 1, sizeof b, p)) > 0) out.append(b, n);
  pclose(p);
  return out;
}

struct Item { double time; std::string line; };

static std::vector<Item> fixture_items() {
  std::string log = xz_decode(g_fixture_dir + "/msi-install-1.4.1.log.xz");
  std::string times_text = xz_decode(g_fixture_dir + "/msi-install-1.4.1.times.json.xz");
  std::vector<std::string> lines;
  size_t start = 0, nl;
  while ((nl = log.find('\n', start)) != std::string::npos) { lines.push_back(log.substr(start, nl - start)); start = nl + 1; }
  auto times = json_lite::parse(times_text);
  std::vector<Item> items;
  if (times.a.size() != lines.size()) { fprintf(stderr, "fixture mismatch: %zu lines, %zu times\n", lines.size(), times.a.size()); exit(2); }
  for (size_t i = 0; i < lines.size(); i++) items.push_back({times.a[i].type == json_lite::Json::Int ? (double)times.a[i].i : times.a[i].d, lines[i]});
  return items;
}

static std::string plan_line(int64_t packages = PACKAGES, int64_t archives = 824, int64_t download = 3900000000LL,
                             int64_t installed = 18LL << 30) {
  return "@@plan {\"schema\": \"daemonarchy/install-plan@1\", \"packages\": " + std::to_string(packages) + ", \"archives\": " +
         std::to_string(archives) + ", \"download_bytes\": " + std::to_string(download) + ", \"installed_bytes\": " +
         std::to_string(installed) + "}";
}

static std::vector<Item> with_plan(std::vector<Item> items, int64_t packages = PACKAGES, int64_t download = 3900000000LL) {
  for (size_t i = 0; i < items.size(); i++)
    if (items[i].line.rfind("Number of packages to be fetched", 0) == 0) {
      items.insert(items.begin() + (long)i + 1, {items[i].time, plan_line(packages, 824, download)});
      break;
    }
  return items;
}

struct Replay {
  std::vector<Item> items;
  double now = 0.0;
  size_t position = 0;
  double epoch = 0;
  std::string dir, log, status;
  std::unique_ptr<Monitor> monitor;

  explicit Replay(std::vector<Item> it = {}, std::set<std::string> expect = {"cuda"}) : items(std::move(it)) {
    if (items.empty()) items = fixture_items();
    std::regex step("^@@step \\w+ (\\d{9,11})");
    for (auto &i : items) { std::smatch m; if (std::regex_search(i.line, m, step)) { epoch = std::stod(m[1]); break; } }
    char t[] = "/tmp/stats-replay-XXXXXX";
    if (!mkdtemp(t)) abort();
    dir = t; log = dir + "/log"; status = dir + "/status";
    std::ofstream(log, std::ios::binary) << "";
    monitor = std::make_unique<Monitor>(log, status, "", std::nullopt, [this] { return now; }, [this] { return epoch + now; }, expect);
  }
  Snapshot advance(double until, double frame = 0.5) {
    while (now < until) {
      now += frame;
      size_t end = position;
      std::string chunk;
      while (end < items.size() && items[end].time <= now) { chunk += items[end].line + "\n"; end++; }
      if (end > position) { std::ofstream(log, std::ios::app | std::ios::binary) << chunk; position = end; }
      monitor->poll();
    }
    return monitor->snapshot();
  }
  Snapshot until_phase(const std::string &phase, double extra = 0.0) {
    while (position < items.size()) {
      Snapshot s = advance(now + 0.5);
      if (s.phase == phase) return extra ? advance(now + extra) : s;
    }
    fprintf(stderr, "never reached %s\n", phase.c_str());
    failures++;
    return monitor->snapshot();
  }
  Snapshot finish() {
    advance(items.back().time + 2);
    std::ofstream(status) << "0\n";
    return advance(now + 1.0);
  }
  void append(const std::string &text) { std::ofstream(log, std::ios::app | std::ios::binary) << text; }
};

static const StageView *stage(const Snapshot &s, const std::string &key) {
  for (auto &v : s.stages) if (v.row.key == key) return &v;
  return nullptr;
}

static void counts() {
  {
    Replay r;
    std::vector<int64_t> seen;
    int64_t previous = 0;
    std::regex last_line("^\\[1217/1217\\] Extracting .* done$");
    size_t last = 0;
    for (size_t i = r.items.size(); i-- > 0;) if (std::regex_match(r.items[i].line, last_line)) { last = i; break; }
    while (r.position < r.items.size()) {
      Snapshot s = r.advance(r.now + 0.25);
      auto &p = s.stats.packages;
      CHECK(p.done >= previous);
      previous = p.done;
      if (p.total) CHECK(p.done <= p.total);
      if (s.phase == "install" && p.total && p.done == p.total) CHECK(r.position > last);
      seen.push_back(p.done);
    }
    CHECK(seen.back() == PACKAGES);
    std::set<int64_t> distinct(seen.begin(), seen.end());
    CHECK(distinct.size() > 50);
    CHECK(r.monitor->state.warning.empty());
  }
  {  // a package is counted once however often its lines repeat
    auto items = fixture_items(), doubled = items;
    doubled.clear();
    std::regex ex("^\\[ *\\d+/1217\\] Extracting ");
    for (auto &i : items) { doubled.push_back(i); if (std::regex_search(i.line, ex)) doubled.push_back(i); }
    Replay r(doubled);
    r.advance(r.items.back().time + 2);
    CHECK(r.monitor->snapshot().stats.packages.done == PACKAGES);
  }
  {  // clamped to the plan
    Replay r(with_plan(fixture_items(), 1000));
    r.advance(r.items.back().time + 2);
    auto p = r.monitor->snapshot().stats.packages;
    CHECK(p.done == 1000 && p.total == 1000);
  }
  {  // without a plan the total comes from pkg's own lines
    Replay r;
    auto s = r.until_phase("install", 40);
    CHECK(!r.monitor->state.plan);
    CHECK(s.stats.packages.total == PACKAGES && s.stats.packages.source == "pkg");
  }
  {  // a whole log arriving at once is read without loss
    Replay r;
    std::string all;
    for (auto &i : r.items) all += i.line + "\n";
    r.append(all);
    r.now = 3000.0;
    r.monitor->poll();
    auto s = r.monitor->snapshot();
    CHECK(s.stats.packages.done == PACKAGES && s.phase == "finish" && r.monitor->state.warning.empty());
  }
}

static void symptom() {
  {
    Replay r;
    auto s = r.until_phase("install", 60);
    CHECK(!s.ticker.names.empty());
    CHECK(s.ticker.kind == "install");
    for (const char *phase : {"user", "cuda", "finish"}) {
      s = r.until_phase(phase, 2.0);
      CHECK(s.ticker.names.empty());
      CHECK(!s.ticker.rate);
    }
    CHECK(s.stats.packages.done == PACKAGES);  // the finished count stays in the header
  }
  {
    Replay r;
    CHECK(r.until_phase("install").ticker.names.empty());  // no stale download ticker while the install resolves
  }
}

static void statistics() {
  {
    Replay r;
    CHECK(format_hms(r.advance(125.0).elapsed) == "0:02:05");
    std::string h = format_hms(r.advance(3725.0).elapsed);
    CHECK(std::regex_match(h, std::regex("^1:02:0\\d$|^0:\\d\\d:\\d\\d$|^[0-9]:\\d\\d:\\d\\d$")));
  }
  {  // percent only moves forward, never reaches 100 early, and is exact at the end
    Replay r(with_plan(fixture_items()));
    double previous = -1.0, last = 0;
    while (r.position < r.items.size()) {
      auto s = r.advance(r.now + 5.0);
      if (s.stats.percent) {
        CHECK(*s.stats.percent + 1e-9 >= previous);
        CHECK(*s.stats.percent < 100.0);
        previous = last = *s.stats.percent;
      }
    }
    CHECK(last > 90.0);
    auto fin = r.finish();
    CHECK(fin.stats.percent && *fin.stats.percent == 100.0);
    CHECK(!fin.stats.eta);
  }
  {  // stage n of m counts the expected CUDA stage from the start
    Replay r;
    CHECK(r.advance(60.0).stats.stage_count == 11);
    auto late = r.until_phase("cuda").stats;
    CHECK(late.stage_index == 10 && late.stage_count == 11 && late.stage_label == "CUDA");
    Replay without(fixture_items(), {});
    CHECK(without.advance(60.0).stats.stage_count == 10);
  }
  {  // with a plan: exact totals and a rate
    Replay r(with_plan(fixture_items()));
    auto st = r.advance(900.0).stats;
    CHECK(st.packages.total == PACKAGES && st.packages.source == "plan");
    CHECK(st.bytes.exact && st.bytes.total == 3900000000LL);
    CHECK(st.bytes.done > 0 && st.bytes.done <= st.bytes.total);
    CHECK(st.bytes.average.has_value());
    CHECK(st.eta_basis == "measured rates");
  }
  {  // without a plan the download total is pkg's rounded figure, flagged approximate
    Replay r;
    auto d = r.advance(900.0).stats.bytes;
    CHECK(!d.exact && d.total == 5LL << 30);
  }
  {  // when the download ends its total is what was received
    Replay r;
    auto d = r.until_phase("install", 5).stats.bytes;
    CHECK(d.exact && d.done == d.total && d.done > 3000000000LL);
  }
  {  // the time left comes from the measured rate
    int64_t total = 400LL << 20;
    std::vector<Item> items = {{0.0, "@@phase fetch"}, {0.0, "@@step fetch 1793345072"}, {0.0, plan_line(total, 0, 0)},
                               {900.0, "@@phase install"}, {900.0, "@@step packages 1793345972"}};
    items[2].line = "@@plan {\"schema\": \"daemonarchy/install-plan@1\", \"packages\": 10, \"archives\": 10, \"download_bytes\": " +
                    std::to_string(total) + ", \"installed_bytes\": 1}";
    Replay r(items);
    r.advance(1.0);
    for (int second = 0; second <= 100; second += 2) {
      r.now = 1.0 + second;
      r.append("@@fetch {\"schema\": \"daemonarchy/pkg-fetch@1\", \"archives\": " + std::to_string(second / 10) + ", \"bytes\": " +
               std::to_string((int64_t)second * 2 * (1 << 20)) + ", \"file\": \"x\", \"file_bytes\": 0, \"file_total\": 1}\n");
      r.monitor->poll();
    }
    auto st = r.monitor->snapshot().stats;
    CHECK(st.eta_basis == "measured rates");
    double left = (double)(total - 100LL * 2 * (1 << 20)) / (2 << 20);
    CHECK(st.bytes.average && std::fabs(*st.bytes.average / (1 << 20) - 2.0) <= 0.1);
    CHECK(st.eta && *st.eta > left);
    CHECK(st.eta && *st.eta < left + 1000);
    CHECK(st.bytes.rate.has_value());
  }
  {  // baseline until there is a rate
    Replay r;
    auto st = r.advance(30.0).stats;
    CHECK(st.eta_basis == "baseline");
    CHECK(st.eta && *st.eta > 2000);
  }
  {  // an unknown rate is never invented
    Progress s;
    s.phase_changed("fetch");
    auto v = s.bytes_view(s.clock());
    CHECK(!v.rate && !v.average && v.total == 0);
  }
  {  // a restarted log forgets the plan and the counts
    Replay r(with_plan(fixture_items()));
    r.until_phase("install", 60);
    CHECK(!r.monitor->state.installed.empty());
    std::ofstream(r.log, std::ios::binary) << "@@phase disk\n";
    std::string moved = r.dir + "/new";
    std::ofstream(moved, std::ios::binary) << "@@phase disk\n";
    rename(moved.c_str(), r.log.c_str());
    r.monitor->poll();
    auto &s = r.monitor->state;
    CHECK(!s.plan && s.installed.empty() && s.fetch_banked == 0);
    CHECK(s.warning.find("restarted") != std::string::npos);
  }
  for (const char *payload : {"{\"schema\": \"wrong\"}",
                              "{\"schema\": \"daemonarchy/install-plan@1\", \"packages\": 0, \"archives\": 1, \"download_bytes\": 1, \"installed_bytes\": 1}",
                              "{\"schema\": \"daemonarchy/install-plan@1\", \"packages\": \"x\", \"archives\": 1, \"download_bytes\": 1, \"installed_bytes\": 1}",
                              "{\"schema\": \"daemonarchy/install-plan@1\", \"packages\": 5}"}) {
    Progress s;
    s.line(std::string("@@plan ") + payload);
    CHECK(!s.plan && !s.warning.empty());
  }
  {  // each retry banks the bytes of the run before
    Progress s;
    s.phase_changed("fetch");
    auto row = [](int a, int b) {
      return "@@fetch {\"schema\": \"daemonarchy/pkg-fetch@1\", \"archives\": " + std::to_string(a) + ", \"bytes\": " + std::to_string(b) +
             ", \"file\": \"f\", \"file_bytes\": 0, \"file_total\": 1}";
    };
    s.line(row(5, 500));
    s.line(row(2, 100));
    CHECK(s.fetch_banked + s.fetch->bytes == 600);
  }
}

static void timeline() {
  {
    Replay r(with_plan(fixture_items()));
    auto s = r.advance(900.0);
    CHECK(stage(s, "partition")->row.start && *stage(s, "partition")->row.start == 0.0);
    CHECK(*stage(s, "base")->row.start > 0.0);
    CHECK(stage(s, "base")->expected_source == "measured");
    CHECK(stage(s, "base")->expected == stage(s, "base")->row.elapsed);
    CHECK(stage(s, "fetch")->row.state == "active" && stage(s, "fetch")->expected_source == "measured rate");
    CHECK(*stage(s, "fetch")->expected > *stage(s, "fetch")->row.elapsed);
    CHECK(stage(s, "packages")->row.state == "pending");
    CHECK(stage(s, "packages")->expected && *stage(s, "packages")->expected == *baseline("packages") && stage(s, "packages")->expected_source == "baseline");
    CHECK(!stage(s, "packages")->row.start);
  }
  CHECK(*baseline("fetch") == 2075.0 && *baseline("packages") == 152.0 && *baseline("cuda") == 691.0);
  double sum = 0;
  for (auto &st : kStages) if (auto b = baseline(st.key)) sum += *b;
  NEAR(sum, 2964.9, 0.5);  // the recorded 49.6 minutes adds a few seconds before the first stage
}

static void plain_header() {
  Replay r(with_plan(fixture_items()));
  auto s = r.advance(300.0);
  std::string text;
  for (auto &l : header_text(s.stats, s.elapsed, std::nullopt, 200, false)) text += (text.empty() ? "" : " | ") + l;
  for (const char *part : {"elapsed", "stage 7 of 11", "estimate", "packages 0 of 1,217 installed", "downloaded"}) CHECK(text.find(part) != std::string::npos);
}

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: stats_replay_test FIXTURE_DIR\n"); return 2; }
  g_fixture_dir = argv[1];
  counts();
  symptom();
  statistics();
  timeline();
  plain_header();
  if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
  puts("stats_replay_test: ok");
  return 0;
}
