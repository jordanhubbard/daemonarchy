#include "progress_model.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <regex>
#include <sstream>


namespace dainstall {

namespace {

constexpr const char *kPlanSchema = "daemonarchy/install-plan@1";
constexpr int64_t kMax = INT64_MAX;
constexpr int kMilestone = 50;
constexpr double kWaiting = 20.0;

const std::vector<std::pair<const char *, const char *>> kPhases = {
    {"start", "Starting"}, {"disk", "Preparing the disk"}, {"base", "Installing FreeBSD"},
    {"loader", "Installing the boot loader"}, {"config", "Configuring the system"},
    {"fetch", "Gathering packages"}, {"install", "Installing the desktop"},
    {"user", "Creating your account"}, {"checkouts", "Installing development checkouts"},
    {"cuda", "Installing GPU applications"}, {"finish", "Checking and finishing"}};
const std::map<std::string, std::string> kPhaseStage = {
    {"disk", "partition"}, {"base", "base"}, {"loader", "loader"}, {"config", "config"}, {"fetch", "fetch"},
    {"install", "packages"}, {"user", "account"}, {"checkouts", "checkouts"}, {"cuda", "cuda"},
    {"finish", "finish"}};
const std::map<std::string, double> kBaseline = {
    {"partition", 0.3}, {"pool", 0.3}, {"base", 12.6}, {"loader", 0.1}, {"config", 0.6}, {"fetch", 2075.0},
    {"packages", 152.0}, {"account", 31.0}, {"cuda", 691.0}, {"finish", 2.0}};
const char *kBaselineNote = "baseline from a real 49.6 minute install";
const std::set<std::string> kRepositoryFiles = {"meta.conf", "meta", "data", "packagesite.pkg", "packagesite.yaml",
                                                "packagesite.txz", "data.pkg", "filesite.pkg"};

const std::regex &ansi_re() {
  static const std::regex r("\x1b\\][^\x07\x1b]*(?:\x07|\x1b\\\\)|\x1b\\[[0-?]*[ -/]*[@-~]|\x1b[@-Z\\\\-_]");
  return r;
}

std::string strip(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && isspace((unsigned char)s[a])) a++;
  while (b > a && isspace((unsigned char)s[b - 1])) b--;
  return s.substr(a, b - a);
}

std::vector<std::string> split_ws(const std::string &s) {
  std::vector<std::string> out;
  std::istringstream in(s);
  std::string w;
  while (in >> w) out.push_back(w);
  return out;
}

bool all_digits(const std::string &s, size_t lo, size_t hi) {
  if (s.size() < lo || s.size() > hi) return false;
  return std::all_of(s.begin(), s.end(), [](unsigned char c) { return isdigit(c); });
}


// A small JSON reader that keeps integers and floats apart (the journal carries floats; counters must be integers).
struct Json {
  enum Type { Null, Bool, Int, Float, String, Array, Object };
  Type type = Null;
  bool b = false;
  int64_t i = 0;
  double d = 0;
  std::string s;
  std::map<std::string, Json> o;
  const Json *find(const std::string &k) const {
    if (type != Object) return nullptr;
    auto it = o.find(k);
    return it == o.end() ? nullptr : &it->second;
  }
};

struct JsonReader {
  const std::string &t;
  size_t p = 0;
  int depth = 0;
  [[noreturn]] void fail() { throw std::invalid_argument("Invalid JSON"); }
  void ws() { while (p < t.size() && (t[p] == ' ' || t[p] == '\t' || t[p] == '\n' || t[p] == '\r')) p++; }
  bool lit(const char *w) {
    size_t n = strlen(w);
    if (t.compare(p, n, w) != 0) return false;
    p += n;
    return true;
  }
  std::string string() {
    std::string out;
    p++;
    for (;;) {
      if (p >= t.size()) fail();
      unsigned char c = t[p++];
      if (c == '"') return out;
      if (c < 0x20) fail();
      if (c != '\\') { out += (char)c; continue; }
      if (p >= t.size()) fail();
      char e = t[p++];
      switch (e) {
        case '"': case '\\': case '/': out += e; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          if (p + 4 > t.size()) fail();
          unsigned cp = 0;
          for (int k = 0; k < 4; k++) {
            char h = t[p++];
            cp <<= 4;
            if (h >= '0' && h <= '9') cp |= h - '0';
            else if (h >= 'a' && h <= 'f') cp |= h - 'a' + 10;
            else if (h >= 'A' && h <= 'F') cp |= h - 'A' + 10;
            else fail();
          }
          if (cp < 0x80) out += (char)cp;
          else if (cp < 0x800) { out += (char)(0xC0 | cp >> 6); out += (char)(0x80 | (cp & 0x3F)); }
          else { out += (char)(0xE0 | cp >> 12); out += (char)(0x80 | (cp >> 6 & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
          break;
        }
        default: fail();
      }
    }
  }
  Json value() {
    if (++depth > 64) fail();
    ws();
    if (p >= t.size()) fail();
    Json v;
    char c = t[p];
    if (c == '{') {
      v.type = Json::Object;
      p++; ws();
      if (p < t.size() && t[p] == '}') p++;
      else for (;;) {
        ws();
        if (p >= t.size() || t[p] != '"') fail();
        std::string k = string();
        ws();
        if (p >= t.size() || t[p++] != ':') fail();
        v.o[k] = value();
        ws();
        if (p < t.size() && t[p] == ',') { p++; continue; }
        if (p < t.size() && t[p] == '}') { p++; break; }
        fail();
      }
    } else if (c == '[') {
      v.type = Json::Array;
      p++; ws();
      if (p < t.size() && t[p] == ']') p++;
      else for (;;) {
        value();
        ws();
        if (p < t.size() && t[p] == ',') { p++; continue; }
        if (p < t.size() && t[p] == ']') { p++; break; }
        fail();
      }
    } else if (c == '"') { v.type = Json::String; v.s = string(); }
    else if (lit("true")) { v.type = Json::Bool; v.b = true; }
    else if (lit("false")) { v.type = Json::Bool; }
    else if (lit("null")) { v.type = Json::Null; }
    else {
      size_t s = p;
      bool is_float = false;
      if (p < t.size() && t[p] == '-') p++;
      size_t digits = p;
      while (p < t.size() && isdigit((unsigned char)t[p])) p++;
      if (p == digits) fail();
      if (t[digits] == '0' && p - digits > 1) fail();
      if (p < t.size() && t[p] == '.') { is_float = true; p++; size_t f = p; while (p < t.size() && isdigit((unsigned char)t[p])) p++; if (p == f) fail(); }
      if (p < t.size() && (t[p] == 'e' || t[p] == 'E')) {
        is_float = true; p++;
        if (p < t.size() && (t[p] == '+' || t[p] == '-')) p++;
        size_t f = p; while (p < t.size() && isdigit((unsigned char)t[p])) p++;
        if (p == f) fail();
      }
      std::string num = t.substr(s, p - s);
      if (is_float) { v.type = Json::Float; v.d = strtod(num.c_str(), nullptr); }
      else {
        errno = 0;
        long long x = strtoll(num.c_str(), nullptr, 10);
        if (errno) { v.type = Json::Float; v.d = strtod(num.c_str(), nullptr); }  // beyond 64 bits: not a counter
        else { v.type = Json::Int; v.i = x; }
      }
    }
    depth--;
    return v;
  }
};

Json parse(const std::string &text) {
  JsonReader r{text};
  Json v = r.value();
  r.ws();
  if (r.p != text.size()) r.fail();
  return v;
}

// A JSON integer within 0..2**63-1; booleans, floats and strings are not.
bool integer(const Json *v) { return v && v->type == Json::Int && v->i >= 0; }
const Json &need(const Json &row, const char *key) {
  const Json *v = row.find(key);
  if (!v) throw std::invalid_argument(std::string("missing ") + key);
  return *v;
}
std::string str_of(const Json *v) { return v && v->type == Json::String ? v->s : ""; }


// Size strings such as "3.63 GiB"; returns bytes or nullopt.
std::optional<int64_t> parse_size(const std::string &s) {
  static const std::regex r("^(\\d+(?:\\.\\d+)?) (B|KiB|MiB|GiB|TiB)$");
  std::smatch m;
  if (!std::regex_match(s, m, r)) return std::nullopt;
  static const std::map<std::string, int64_t> scale = {
      {"B", 1}, {"KiB", 1LL << 10}, {"MiB", 1LL << 20}, {"GiB", 1LL << 30}, {"TiB", 1LL << 40}};
  return (int64_t)(std::stod(m[1]) * (double)scale.at(m[2]));
}

std::string jnum(double v) {
  if (!std::isfinite(v)) return "null";
  char buf[40];
  snprintf(buf, sizeof buf, "%.17g", v);
  return buf;
}
std::string jstr(const std::string &s) {
  std::string out = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
    else if (c < 0x20 || c >= 0x7f) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
    else out += (char)c;
  }
  return out + "\"";
}
std::string jopt(const std::optional<double> &v) { return v ? jnum(*v) : "null"; }

}  // namespace

double monotonic_now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
double wall_now() {
  return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string clean(const std::string &value, size_t maximum) {
  std::string v = std::regex_replace(value, ansi_re(), "");
  std::string out;
  for (size_t i = 0; i < v.size() && out.size() < maximum; i++) {
    unsigned char c = v[i];
    if (c >= 0x20 && c < 0x7f) out += (char)c;
    else if (c >= 0xC0) {
      out += ' ';
      while (i + 1 < v.size() && ((unsigned char)v[i + 1] & 0xC0) == 0x80) i++;
    } else out += ' ';
  }
  return out;
}

const std::vector<Stage> kStages = {
    {"partition", "Partition", false}, {"encrypt", "Encrypt", false}, {"pool", "ZFS pool", false},
    {"base", "Base sets", false}, {"loader", "Boot loader", false}, {"config", "Configure", false},
    {"fetch", "Download", false}, {"packages", "Packages", false}, {"account", "Account", false},
    {"checkouts", "Checkouts", true}, {"cuda", "CUDA", true}, {"finish", "Verify", false}};

int stage_index(const std::string &key) {
  for (size_t i = 0; i < kStages.size(); i++) if (key == kStages[i].key) return (int)i;
  return -1;
}
const char *phase_title(const std::string &phase) {
  for (auto &p : kPhases) if (phase == p.first) return p.second;
  return nullptr;
}
std::optional<double> baseline(const std::string &key) {
  auto it = kBaseline.find(key);
  if (it == kBaseline.end()) return std::nullopt;
  return it->second;
}

// ---------------------------------------------------------------- Timeline

void Timeline::reset() {
  started.clear(); ended.clear(); order.clear();
  active.clear(); failed.clear();
}

double Timeline::time_of(std::optional<int64_t> epoch) const {
  double now = clock_();
  if (!epoch) return now;
  double age = wall_() - (double)*epoch;
  if (age >= 0 && age < 7 * 86400) return now - age;
  return now;
}

bool Timeline::begin(const std::string &key, std::optional<int64_t> epoch) {
  if (stage_index(key) < 0) return false;
  double at = time_of(epoch);
  if (key == active) {
    if (epoch) {
      started[key] = std::min(started[key], at);
      if (order.size() > 1) {
        const std::string &previous = order[order.size() - 2];
        ended[previous] = std::max(started[previous], std::min(ended[previous], started[key]));
      }
    }
    return true;
  }
  if (started.count(key)) return true;  // never rewind
  if (!active.empty()) ended[active] = at;
  started[key] = at;
  order.push_back(key);
  active = key;
  return true;
}

void Timeline::finish(bool fail) {
  if (!active.empty() && !ended.count(active)) {
    if (fail) failed = active;
    ended[active] = clock_();
  }
}

std::vector<Row> Timeline::rows() const {
  double now = clock_();
  int last = -1;
  for (auto &kv : started) last = std::max(last, stage_index(kv.first));
  double origin = 0;
  bool have = false;
  for (auto &kv : started) if (!have || kv.second < origin) { origin = kv.second; have = true; }
  std::vector<Row> rows;
  for (size_t i = 0; i < kStages.size(); i++) {
    const Stage &s = kStages[i];
    Row r{s.key, s.label, "", std::nullopt, std::nullopt};
    auto st = started.find(s.key);
    if (st != started.end()) {
      auto en = ended.find(s.key);
      double end = en != ended.end() ? en->second : now;
      r.state = failed == s.key ? "failed" : (en != ended.end() ? "done" : "active");
      r.elapsed = std::max(0.0, end - st->second);
      r.start = std::max(0.0, st->second - origin);
    } else if ((int)i < last) r.state = "skipped";
    else r.state = "pending";
    if (s.optional && (r.state == "pending" || r.state == "skipped")) continue;
    rows.push_back(r);
  }
  return rows;
}

double Timeline::total() const {
  if (started.empty()) return 0.0;
  double first = started.begin()->second;
  for (auto &kv : started) first = std::min(first, kv.second);
  double end = ended.count(active) ? ended.at(active) : clock_();
  return std::max(0.0, end - first);
}

// ---------------------------------------------------------------- Ticker

void Ticker::reset() {
  names.clear(); times.clear(); kind.clear();
  current = total = serial = 0;
}

void Ticker::add(const std::string &k, const std::string &name, int64_t cur, int64_t tot, double at) {
  if (k != kind || tot != total) { names.clear(); times.clear(); }
  kind = k; current = cur; total = tot;
  if (names.empty() || names.back() != name) {
    names.push_back(name);
    times.push_back(at);
    if (names.size() > 48) names.pop_front();
    if (times.size() > 120) times.pop_front();
    serial++;
  }
}

std::optional<double> Ticker::rate(double now) const {
  std::vector<double> recent;
  for (double t : times) if (now - t <= 60) recent.push_back(t);
  if (recent.size() < 2 || recent.back() - recent.front() < 10) return std::nullopt;
  double span = std::max(1.0, now - recent.front());
  return (double)(recent.size() - 1) * 60.0 / span;
}

// ---------------------------------------------------------------- Progress

Progress::Progress(std::optional<std::pair<std::string, std::string>> pins, Clock clk, Clock wall)
    : timeline(clk, wall), clock(clk), pins_(std::move(pins)) {
  clear_run();
}

void Progress::clear_run() {
  plan.reset(); installed.clear(); install_total = 0; fetch_total_archives = 0; fetch_banked = 0;
  transaction.clear(); percent_floor = 0.0; fetch_samples.clear(); install_samples.clear();
}

void Progress::restart() {
  phase = "start"; meter.reset(); sequence = 0; history.clear(); downloads.clear();
  archive_bytes = 0; archive_total.reset(); archive_packages = 0; archive_count.reset();
  timeline.reset(); ticker.reset(); fetch.reset(); fetch_estimate.clear();
  clear_run();
}

void Progress::phase_changed(const std::string &p) {
  if (!phase_title(p)) warning = "Unknown progress phase";
  else if (p != phase) {
    phase = p; meter.reset(); item.clear(); history.clear(); downloads.clear(); download_total = 0;
    auto it = kPhaseStage.find(p);
    if (it != kPhaseStage.end()) timeline.begin(it->second);
  }
}

void Progress::plan_event(const std::string &text) {
  Json row = parse(text);
  if (row.type != Json::Object || str_of(row.find("schema")) != kPlanSchema)
    throw std::invalid_argument("Unknown plan event");
  const char *keys[] = {"packages", "archives", "download_bytes", "installed_bytes"};
  int64_t v[4];
  for (int i = 0; i < 4; i++) {
    const Json *x = row.find(keys[i]);
    if (!integer(x)) throw std::invalid_argument("Invalid plan counters");
    v[i] = x->i;
  }
  if (v[0] == 0) throw std::invalid_argument("Invalid plan counters");
  plan = Plan{v[0], v[1], v[2], v[3]};
  install_total = v[0];
}

void Progress::step(const std::string &text) {
  auto parts = split_ws(text);
  if (parts.empty()) return;
  std::optional<int64_t> epoch;
  if (parts.size() > 1 && all_digits(parts[1], 9, 11)) epoch = std::stoll(parts[1]);
  if (parts[0] == "encrypt") encrypted = true;
  timeline.begin(parts[0], epoch);
}

void Progress::target(const std::string &text) {
  auto parts = split_ws(text);
  static const std::regex device("^[a-z][a-z0-9]{0,14}$"), pool("^[A-Za-z][A-Za-z0-9_.:-]{0,63}$");
  if (parts.size() == 2 && parts[0] == "disk" && std::regex_match(parts[1], device)) target_disk = parts[1];
  else if (parts.size() == 2 && parts[0] == "pool" && std::regex_match(parts[1], pool)) target_pool = parts[1];
}

void Progress::fetch_event(const std::string &text) {
  Json row = parse(text);
  if (row.type != Json::Object || str_of(row.find("schema")) != "daemonarchy/pkg-fetch@1")
    throw std::invalid_argument("Unknown fetch event");
  const char *keys[] = {"archives", "bytes", "file_bytes", "file_total"};
  int64_t v[4];
  for (int i = 0; i < 4; i++) {
    const Json *x = row.find(keys[i]);
    if (!integer(x)) throw std::invalid_argument("Invalid fetch counters");
    v[i] = x->i;
  }
  if (v[2] > std::max<int64_t>(v[3], 0) || v[2] > v[1]) throw std::invalid_argument("Invalid fetch counters");
  int64_t attempt = fetch ? fetch->attempt : 1;
  if (fetch && (v[0] < fetch->archives || v[1] < fetch->bytes)) attempt++;
  Fetch next;
  next.archives = v[0]; next.bytes = v[1]; next.file_bytes = v[2]; next.file_total = v[3];
  next.attempt = attempt; next.file = clean(str_of(row.find("file")), 80);
  if (fetch && attempt != fetch->attempt) { fetch_banked += fetch->bytes; fetch_samples.clear(); }
  fetch = next;
  fetch_samples.push_back({clock(), v[1]});
  if (fetch_samples.size() > 240) fetch_samples.pop_front();
}

void Progress::measured(const std::string &label_in, int64_t current, int64_t total, const std::string &unit_in) {
  if (current < 0 || total < 0 || current > total || total == 0) throw std::invalid_argument("Invalid measured counter");
  std::string label = clean(label_in, 40), unit = clean(unit_in, 20);
  if (label.empty() || unit.empty()) throw std::invalid_argument("Missing measured counter label");
  int64_t delta;
  if (meter && meter->label == label && meter->unit == unit && meter->total != total)
    throw std::invalid_argument("Measured total changed without a new phase");
  if (meter && meter->label == label && meter->total == total && meter->unit == unit) {
    if (current < meter->current) throw std::invalid_argument("Measured counter moved backwards");
    delta = current - meter->current;
  } else { history.clear(); delta = current; }
  meter = Meter{label, current, total, unit};
  if (delta) { history.push_back(delta); if (history.size() > 24) history.pop_front(); }
}

void Progress::event(const std::string &text) {
  Json row = parse(text);
  if (row.type != Json::Object) throw std::invalid_argument("Progress event is not an object");
  std::string schema = str_of(row.find("schema"));
  if (schema == "daemonarchy/installer-progress@1") {
    if (str_of(row.find("phase")) != phase) throw std::invalid_argument("Counter does not belong to the active phase");
    const Json &cur = need(row, "current"), &tot = need(row, "total");
    if (!integer(&cur) || !integer(&tot)) throw std::invalid_argument("Invalid measured counter");
    const Json &lab = need(row, "label"), &un = need(row, "unit");
    if (lab.type != Json::String || un.type != Json::String) throw std::invalid_argument("Missing measured counter label");
    measured(lab.s, cur.i, tot.i, un.s);
    return;
  }
  if (schema != "daemonarchy/package-progress-event@1" || !pins_) throw std::invalid_argument("Unbound package progress");
  if (str_of(row.find("input_sha256")) != pins_->first || str_of(row.find("repository_database_sha256")) != pins_->second)
    throw std::invalid_argument("Package progress pin mismatch");
  const Json *seq = row.find("sequence");
  if (!integer(seq) || seq->i != sequence + 1) throw std::invalid_argument("Package progress sequence mismatch");
  std::string st = str_of(row.find("state"));
  if (str_of(row.find("phase")) != "download" ||
      (st != "started" && st != "verified" && st != "failed" && st != "cancelled"))
    throw std::invalid_argument("Unknown package acquisition state");
  const Json &cur = need(row, "verified_bytes"), &tot = need(row, "total_bytes"),
             &pk = need(row, "verified_packages"), &cnt = need(row, "total_packages");
  if (!integer(&cur) || !integer(&tot) || !integer(&pk) || !integer(&cnt) || cur.i > tot.i || pk.i > cnt.i ||
      tot.i == 0 || cnt.i == 0 || cur.i < archive_bytes || pk.i < archive_packages ||
      (archive_total && *archive_total != tot.i) || (archive_count && *archive_count != cnt.i))
    throw std::invalid_argument("Invalid package acquisition counters");
  sequence = seq->i; archive_bytes = cur.i; archive_total = tot.i;
  archive_packages = pk.i; archive_count = cnt.i;
  if (phase == "start") phase_changed("fetch");
  if (phase == "fetch") {
    measured("Verified archives", cur.i, tot.i, "bytes");
    item = std::to_string(pk.i) + " of " + std::to_string(cnt.i) + " archives verified";
  }
  failed = failed || st == "failed" || st == "cancelled";
}

void Progress::line(const std::string &ln, bool journal) {
  lines_read++;
  auto starts = [&](const char *p) { return ln.rfind(p, 0) == 0; };
  try {
    if (journal) event(ln);
    else if (starts("@@progress ")) event(ln.substr(11));
    else if (starts("@@phase ")) phase_changed(strip(ln.substr(8)));
    else if (starts("@@step ")) step(clean(ln.substr(7), 80));
    else if (starts("@@target ")) target(clean(ln.substr(9), 80));
    else if (starts("@@fetch ")) fetch_event(ln.substr(8));
    else if (starts("@@plan ")) plan_event(ln.substr(7));
    else {
      std::string text = clean(ln, 4096);
      if (!strip(text).empty()) {
        recent.push_back(text.substr(0, 160));
        if (recent.size() > 8) recent.pop_front();
      }
      std::smatch m;
      static const std::regex est("^(\\d+(?:\\.\\d+)? (?:B|KiB|MiB|GiB|TiB)) to be downloaded\\.?$");
      std::string stripped = strip(text);
      if (phase == "fetch" && std::regex_match(stripped, m, est) && transaction != "install") fetch_estimate = m[1];
      static const std::regex inst("Number of packages to be installed:\\s*(\\d+)\\s*$");
      std::smatch ti;
      bool to_install = std::regex_search(text, ti, inst);
      if (to_install) transaction = "install";
      if (phase == "install" && to_install && std::stoll(ti[1]) > 0 && !plan) install_total = std::stoll(ti[1]);
      static const std::regex tot("packages to be fetched:\\s*(\\d+)\\s*$");
      std::smatch tf;
      if (phase == "fetch" && std::regex_search(text, tf, tot)) {
        fetch_total_archives = std::stoll(tf[1]);
        transaction = "fetch";
        download_total = std::stoll(tf[1]);
        downloads.clear(); meter.reset(); history.clear();
      }
      static const std::regex fl("^Fetching (\\S+?):\\s*(?:100%|[.\\s]*done)(?:\\s|$)");
      std::smatch fm;
      if (phase == "fetch" && download_total && std::regex_search(text, fm, fl) && fm.position(0) == 0 &&
          !kRepositoryFiles.count(fm[1])) {
        downloads.insert(fm[1]);
        measured("Downloads reported complete", (int64_t)downloads.size(), download_total, "archives");
        ticker.add("fetch", clean(fm[1], 80), (int64_t)downloads.size(), download_total, clock());
      }
      static const std::regex pl("^\\[\\s*(\\d+)/(\\d+)\\] (Installing|Extracting|Upgrading|Reinstalling|Fetching) (.+?)(?:\\.\\.\\.|:.*)?$");
      std::smatch pm;
      if (std::regex_match(text, pm, pl) && (phase == "install" || phase == "fetch")) {
        int64_t current = std::stoll(pm[1]), count = std::stoll(pm[2]);
        std::string verb = pm[3], name = clean(strip(pm[4]), 80);
        if (phase == "install" && verb != "Fetching") {
          measured("Processing package position", current, count, "packages");
          item = name;
          if (!plan && !install_total) install_total = count;
          if (verb != "Extracting") ticker.add("install", name, current, count, clock());
          else {
            std::string t = text;
            while (!t.empty() && isspace((unsigned char)t.back())) t.pop_back();
            if (t.size() >= 4 && t.compare(t.size() - 4, 4, "done") == 0 && !installed.count(name)) {
              installed.insert(name);
              install_samples.push_back(clock());
              if (install_samples.size() > 240) install_samples.pop_front();
            }
          }
        }
      }
    }
  } catch (const std::exception &e) {
    warning = clean(e.what());
  }
}

PackagesView Progress::packages_view() const {
  int64_t total = plan && plan->packages ? plan->packages : install_total;
  int64_t done = (int64_t)installed.size();
  if (total) done = std::min(done, total);
  return {done, total, plan ? "plan" : (total ? "pkg" : "")};
}

BytesView Progress::bytes_view(double now) const {
  int64_t done = fetch_banked + (fetch ? fetch->bytes : 0), total = 0;
  bool exact = false;
  if (plan && plan->download_bytes) { total = plan->download_bytes; exact = true; }
  else if (!fetch_estimate.empty()) { if (auto s = parse_size(fetch_estimate)) total = *s; }
  bool fetch_done = timeline.ended.count("fetch") || (phase != "fetch" && timeline.started.count("fetch"));
  if (fetch_done && done) { total = done; exact = true; }
  if (total) done = std::min(done, total);
  return {done, total, exact, byte_rate(now), byte_average(now)};
}

std::optional<double> Progress::byte_rate(double now, double window) const {
  std::vector<std::pair<double, int64_t>> s;
  for (auto &x : fetch_samples) if (now - x.first <= window) s.push_back(x);
  if (s.size() < 2 || s.back().first - s.front().first < 3.0 || s.back().second < s.front().second) return std::nullopt;
  return (double)(s.back().second - s.front().second) / (s.back().first - s.front().first);
}

std::optional<double> Progress::byte_average(double now) const {
  auto it = timeline.started.find("fetch");
  int64_t done = fetch_banked + (fetch ? fetch->bytes : 0);
  if (it == timeline.started.end() || now - it->second < 20.0 || done < (1 << 20)) return std::nullopt;
  return (double)done / (now - it->second);
}

std::optional<double> Progress::package_average(double now) const {
  auto it = timeline.started.find("packages");
  if (it == timeline.started.end() || now - it->second < 5.0 || installed.size() < 5) return std::nullopt;
  return (double)installed.size() / (now - it->second);
}

Stats Progress::stats(const std::vector<Row> &rows, std::optional<int> result, double now) {
  Stats out;
  out.packages = packages_view();
  out.bytes = bytes_view(now);
  int active = -1;
  for (size_t i = 0; i < rows.size(); i++) if (rows[i].state == "active" || rows[i].state == "failed") { active = (int)i; break; }
  std::set<std::string> shown;
  for (auto &r : rows) shown.insert(r.key);
  int reached = -1;
  for (auto &kv : timeline.started) reached = std::max(reached, stage_index(kv.first));
  std::vector<std::string> extra;
  for (auto &s : kStages)
    if (expect.count(s.key) && !shown.count(s.key) && baseline(s.key) && stage_index(s.key) > reached) extra.push_back(s.key);
  out.stage_count = (int)(rows.size() + extra.size());
  if (result) out.stage_index = out.stage_count;
  else if (active >= 0) out.stage_index = active + 1;
  else out.stage_index = (int)std::count_if(rows.begin(), rows.end(), [](const Row &r) { return r.state == "done"; });
  out.stage_label = active >= 0 ? rows[active].label : (result ? "Done" : "");

  double worked = 0, planned = 0, remaining = 0;
  std::string basis = "baseline";
  const auto &data = out.bytes;
  const auto &packages = out.packages;
  for (auto &row : rows) {
    auto weight = baseline(row.key);
    double elapsed = row.elapsed.value_or(0.0);
    if (row.state == "skipped") continue;
    if (row.state == "done") {
      if (weight) { worked += *weight; planned += *weight; }
      continue;
    }
    std::optional<double> expected = weight, left, fraction;
    if (row.state == "active") {
      if (row.key == "fetch" && data.total) {
        fraction = std::min(1.0, (double)data.done / (double)data.total);
        if (data.average) { left = std::max(0.0, (double)(data.total - data.done) / *data.average); basis = "measured rates"; }
      } else if (row.key == "packages" && packages.total) {
        fraction = std::min(1.0, (double)packages.done / (double)packages.total);
        if (auto rate = package_average(now)) { left = std::max(0.0, (double)(packages.total - packages.done) / *rate); basis = "measured rates"; }
      } else if (meter && (row.key == "partition" || row.key == "pool" || row.key == "base") && meter->total) {
        fraction = (double)meter->current / (double)meter->total;
      }
      if (!fraction && expected) fraction = std::min(0.95, elapsed / *expected);
      if (!left && expected) left = std::max(0.0, *expected - elapsed);
    }
    if (weight) { planned += *weight; worked += *weight * fraction.value_or(0.0); }
    remaining += left ? *left : weight.value_or(0.0);
  }
  for (auto &k : extra) { planned += *baseline(k); remaining += *baseline(k); }
  if (result) { if (*result == 0) out.percent = 100.0; }
  else if (planned > 0 && std::any_of(rows.begin(), rows.end(), [](const Row &r) { return r.state != "pending"; })) {
    double p = std::max(percent_floor, std::min(99.0, 100.0 * worked / planned));
    percent_floor = p;
    out.percent = p;
  }
  if (!result && active >= 0) { out.eta = remaining; out.eta_basis = basis; }
  return out;
}

std::string Progress::key() const {
  std::ostringstream k;
  k << phase << '|';
  if (meter) k << meter->label << ',' << meter->current << ',' << meter->total << ',' << meter->unit;
  k << '|' << item << '|';
  for (auto h : history) k << h << ',';
  k << '|' << warning << '|' << failed << '|';
  if (fetch) k << fetch->archives << ',' << fetch->bytes;
  k << '|' << installed.size() << '|';
  if (plan) k << plan->packages << ',' << plan->archives << ',' << plan->download_bytes << ',' << plan->installed_bytes;
  return k.str();
}

// ---------------------------------------------------------------- Tail, status, title

bool Tail::poll(Progress &state) {
  std::string data;
  int64_t size;
  int fd = open(path_.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return true;
  struct stat st;
  if (fstat(fd, &st) != 0) { close(fd); return true; }
  uint64_t dev = st.st_dev, ino = st.st_ino;
  if (have_identity_ && ((dev != dev_ || ino != ino_) || st.st_size < offset)) {
    state.warning = "Progress log restarted; counters reset";
    state.restart();
    offset = 0; pending.clear(); discard_ = false;
  }
  have_identity_ = true; dev_ = dev; ino_ = ino;
  size = st.st_size;
  data.resize(256 * 1024);
  ssize_t n = pread(fd, data.data(), data.size(), offset);
  close(fd);
  if (n < 0) n = 0;
  data.resize((size_t)n);
  offset += n;
  std::string buf = pending + data;
  size_t start = 0, nl;
  while ((nl = buf.find('\n', start)) != std::string::npos) {
    std::string row = buf.substr(start, nl - start);
    start = nl + 1;
    if (discard_) discard_ = false;
    else if (row.size() > 65536) state.warning = "Oversized progress line ignored";
    else state.line(row, journal_);
  }
  pending = buf.substr(start);
  if (pending.size() > 65536) {
    pending.clear(); discard_ = true;
    state.warning = "Oversized progress line ignored";
  }
  return offset >= size;
}

std::optional<int> read_status(const std::string &path) {
  FILE *f = fopen(path.c_str(), "r");
  if (!f) return std::nullopt;
  std::string v;
  char b[256];
  size_t n;
  while ((n = fread(b, 1, sizeof b, f)) > 0 && v.size() < 4096) v.append(b, n);
  fclose(f);
  v = strip(v);
  if (v.empty()) return std::nullopt;
  if (!all_digits(v, 1, 3) || std::stoi(v) > 255) throw std::invalid_argument("Invalid installer result file");
  return std::stoi(v);
}

std::string title(const Progress &state, std::optional<int> result) {
  if (result) {
    if (*result == 0)
      return state.warning.empty() && !state.failed ? "Daemonarchy is installed."
                                                    : "Installer exited 0; progress record needs inspection";
    return "Installer stopped (exit " + std::to_string(*result) + "); inspect the install log.";
  }
  if (state.failed) return "Acquisition failed; waiting for installer cleanup";
  return phase_title(state.phase);
}

// ---------------------------------------------------------------- Events

void Events::reset() {
  started_.clear(); ended_.clear(); ticker_kind_.clear(); ticker_serial_ = ticker_current_ = 0;
  warning_.clear(); failed_ = waiting_ = have_result_ = false;
}

void Events::emit(Event e) {
  e.serial = ++serial;
  rows.push_back(std::move(e));
  if (rows.size() > 64) rows.pop_front();
}

void Events::update(const Progress &state, std::optional<int> result, double idle) {
  const Timeline &tl = state.timeline;
  if (tl.started.empty() && !started_.empty()) reset();
  auto label_of = [](const std::string &k) { int i = stage_index(k); return i < 0 ? k : std::string(kStages[i].label); };
  for (auto &key : tl.order) {
    if (!started_.count(key)) {
      started_.insert(key);
      Event e; e.kind = "stage-start"; e.stage = key; e.label = label_of(key); emit(e);
    }
    if (tl.ended.count(key) && !ended_.count(key) && key != tl.failed) {
      ended_.insert(key);
      Event e; e.kind = "stage-done"; e.stage = key; e.label = label_of(key); emit(e);
    }
  }
  const Ticker &t = state.ticker;
  if (t.serial != ticker_serial_) {
    int64_t count = t.serial > ticker_serial_ ? t.serial - ticker_serial_ : 1;
    int64_t previous = t.kind == ticker_kind_ ? ticker_current_ : 0;
    bool crossed = t.current / kMilestone > previous / kMilestone || (t.total && t.current == t.total && previous != t.total);
    Event e; e.kind = "packages"; e.what = t.kind; e.current = t.current; e.total = t.total; e.count = count;
    e.milestone = crossed; emit(e);
    ticker_kind_ = t.kind; ticker_serial_ = t.serial; ticker_current_ = t.current;
  }
  if (!state.warning.empty() && state.warning != warning_) { Event e; e.kind = "warning"; e.text = state.warning; emit(e); }
  warning_ = state.warning;
  if (state.failed && !failed_) { Event e; e.kind = "failed"; emit(e); }
  failed_ = state.failed;
  if (result && !have_result_) {
    Event e; e.kind = "done"; e.result = *result; e.succeeded = *result == 0; emit(e);
  }
  have_result_ = result.has_value();
  bool waiting = !result && idle >= kWaiting && !tl.started.empty();
  if (waiting && !waiting_) { Event e; e.kind = "waiting"; e.seconds = (int64_t)idle; emit(e); }
  waiting_ = waiting;
}

// ---------------------------------------------------------------- Monitor

Monitor::Monitor(const std::string &log, const std::string &status_path, const std::string &journal,
                 std::optional<std::pair<std::string, std::string>> pins, Clock clock, Clock wall,
                 std::set<std::string> expect)
    : state(std::move(pins), clock, wall), clock_(clock), status_path_(status_path), changed_at_(clock()) {
  state.expect = std::move(expect);
  readers_.emplace_back(log);
  if (!journal.empty()) readers_.emplace_back(journal, true);
}

std::optional<int> Monitor::poll() {
  std::string old_key = state.key();
  int64_t old_serial = state.ticker.serial;
  for (int i = 0; i < 8; i++) {
    drained = true;
    for (auto &r : readers_) drained = r.poll(state) && drained;
    if (drained) break;
  }
  if (state.key() != old_key || state.ticker.serial != old_serial) changed_at_ = clock_();
  auto r = read_status(status_path_);
  result = drained ? r : std::nullopt;
  if (result && !finished_) {
    finished_ = true;
    state.timeline.finish(*result != 0 || state.failed);
  }
  if (on_poll) on_poll(state.target_disk, state.target_pool);
  events.update(state, result, idle_seconds());
  return result;
}

std::string Monitor::snapshot_json() const {
  Progress &st = const_cast<Progress &>(state);
  double now = clock_();
  auto rows = st.timeline.rows();
  auto bytes = st.bytes_view(now);
  auto packages = st.packages_view();
  std::ostringstream o;
  // Keys are written in sorted order, as the Python model's json.dumps(sort_keys=True) does.
  o << "{\"activity\":";
  if (activity_json) o << activity_json();
  else o << "{\"available\":false,\"current\":{},\"error\":\"Activity counters unavailable on this system\","
            "\"history\":{},\"peaks\":{},\"samples\":0}";
  o << ",\"done\":" << (result ? "true" : "false");
  o << ",\"elapsed\":" << jnum(state.timeline.total());
  o << ",\"events\":[";
  bool first = true;
  for (auto &e : events.rows) {
    o << (first ? "" : ","); first = false;
    o << "{\"kind\":" << jstr(e.kind);
    if (e.kind == "stage-start" || e.kind == "stage-done") o << ",\"label\":" << jstr(e.label) << ",\"serial\":" << e.serial << ",\"stage\":" << jstr(e.stage);
    else if (e.kind == "packages") o << ",\"count\":" << e.count << ",\"current\":" << e.current << ",\"milestone\":" << (e.milestone ? "true" : "false") << ",\"serial\":" << e.serial << ",\"total\":" << e.total << ",\"what\":" << jstr(e.what);
    else if (e.kind == "warning") o << ",\"serial\":" << e.serial << ",\"text\":" << jstr(e.text);
    else if (e.kind == "done") o << ",\"result\":" << e.result << ",\"serial\":" << e.serial << ",\"succeeded\":" << (e.succeeded ? "true" : "false");
    else if (e.kind == "waiting") o << ",\"seconds\":" << e.seconds << ",\"serial\":" << e.serial;
    else o << ",\"serial\":" << e.serial;
    o << '}';
  }
  o << "],\"failed\":" << (state.failed ? "true" : "false");
  o << ",\"fetch\":";
  if (state.fetch) {
    auto &f = *state.fetch;
    o << "{\"archives\":" << f.archives << ",\"attempt\":" << f.attempt << ",\"bytes\":" << f.bytes << ",\"estimate\":" << jstr(state.fetch_estimate)
      << ",\"file\":" << jstr(f.file) << ",\"file_bytes\":" << f.file_bytes << ",\"file_total\":" << f.file_total << '}';
  } else o << "null";
  o << ",\"idle\":" << jnum(idle_seconds()) << ",\"item\":" << jstr(state.item) << ",\"meter\":";
  if (state.meter) {
    auto &m = *state.meter;
    o << "{\"current\":" << m.current << ",\"label\":" << jstr(m.label) << ",\"total\":" << m.total << ",\"unit\":" << jstr(m.unit) << '}';
  } else o << "null";
  o << ",\"phase\":" << jstr(state.phase) << ",\"plan\":";
  if (state.plan) {
    auto &p = *state.plan;
    o << "{\"archives\":" << p.archives << ",\"download_bytes\":" << p.download_bytes << ",\"installed_bytes\":" << p.installed_bytes << ",\"packages\":" << p.packages << '}';
  } else o << "null";
  o << ",\"recent\":[";
  first = true;
  for (auto &r : state.recent) { o << (first ? "" : ","); first = false; o << jstr(r); }
  o << "],\"result\":" << (result ? std::to_string(*result) : "null");
  o << ",\"schema\":\"daemonarchy/installer-snapshot@1\",\"stages\":[";
  first = true;
  for (auto &r : rows) {
    o << (first ? "" : ","); first = false;
    std::optional<double> expected = baseline(r.key);
    std::string source = "baseline";
    auto avg = st.package_average(now);
    if (r.state == "done") { expected = r.elapsed; source = "measured"; }
    else if (r.state == "active" && r.key == "fetch" && bytes.total && bytes.average) {
      expected = r.elapsed.value_or(0.0) + (double)(bytes.total - bytes.done) / *bytes.average; source = "measured rate";
    } else if (r.state == "active" && r.key == "packages" && packages.total && avg) {
      expected = r.elapsed.value_or(0.0) + (double)(packages.total - packages.done) / *avg; source = "measured rate";
    } else if (r.state == "skipped") expected.reset();
    o << "{\"elapsed\":" << jopt(r.elapsed) << ",\"expected\":" << jopt(expected) << ",\"expected_source\":"
      << (expected ? jstr(source) : "null") << ",\"key\":" << jstr(r.key) << ",\"label\":" << jstr(r.label)
      << ",\"start\":" << jopt(r.start) << ",\"state\":" << jstr(r.state) << '}';
  }
  auto s = st.stats(rows, result, now);
  o << "],\"stats\":{\"baseline\":" << jstr(kBaselineNote) << ",\"bytes\":{\"average\":" << jopt(s.bytes.average)
    << ",\"done\":" << s.bytes.done << ",\"exact\":" << (s.bytes.exact ? "true" : "false") << ",\"rate\":" << jopt(s.bytes.rate)
    << ",\"total\":" << (s.bytes.total ? std::to_string(s.bytes.total) : "null") << "},\"eta\":" << jopt(s.eta)
    << ",\"eta_basis\":" << (s.eta ? jstr(s.eta_basis) : "null") << ",\"packages\":{\"done\":" << s.packages.done
    << ",\"source\":" << (s.packages.source.empty() ? "null" : jstr(s.packages.source)) << ",\"total\":"
    << (s.packages.total ? std::to_string(s.packages.total) : "null") << "},\"percent\":" << jopt(s.percent)
    << ",\"stage_count\":" << s.stage_count << ",\"stage_index\":" << s.stage_index << ",\"stage_label\":" << jstr(s.stage_label) << '}';
  o << ",\"succeeded\":" << (result && *result == 0 ? "true" : "false");
  o << ",\"target\":{\"disk\":" << (state.target_disk.empty() ? "null" : jstr(state.target_disk)) << ",\"encrypted\":"
    << (state.encrypted ? "true" : "false") << ",\"pool\":" << (state.target_pool.empty() ? "null" : jstr(state.target_pool)) << '}';
  bool in_phase = (state.ticker.kind == "fetch" && state.phase == "fetch") || (state.ticker.kind == "install" && state.phase == "install");
  o << ",\"ticker\":{\"current\":" << state.ticker.current << ",\"kind\":" << (state.ticker.kind.empty() ? "null" : jstr(state.ticker.kind))
    << ",\"names\":[";
  first = true;
  if (in_phase) for (auto &n : state.ticker.names) { o << (first ? "" : ","); first = false; o << jstr(n); }
  o << "],\"rate\":" << (in_phase ? jopt(state.ticker.rate(now)) : "null") << ",\"serial\":" << state.ticker.serial
    << ",\"total\":" << state.ticker.total << '}';
  o << ",\"title\":" << jstr(title(state, result)) << ",\"warning\":" << jstr(state.warning) << '}';
  return o.str();
}

// ---------------------------------------------------------------- formatting

std::string format_hms(double seconds) {
  int64_t s = std::max<int64_t>(0, (int64_t)seconds);
  char b[40];
  snprintf(b, sizeof b, "%lld:%02lld:%02lld", (long long)(s / 3600), (long long)(s % 3600 / 60), (long long)(s % 60));
  return b;
}

std::string format_elapsed(std::optional<double> seconds) {
  if (!seconds) return "";
  int64_t s = (int64_t)*seconds;
  char b[40];
  if (s >= 3600) snprintf(b, sizeof b, "%lld:%02lld:%02lld", (long long)(s / 3600), (long long)(s % 3600 / 60), (long long)(s % 60));
  else snprintf(b, sizeof b, "%lld:%02lld", (long long)(s / 60), (long long)(s % 60));
  return b;
}

std::string format_bytes(int64_t v) {
  struct { int64_t scale; const char *suffix; } units[] = {{1LL << 40, "TiB"}, {1LL << 30, "GiB"}, {1LL << 20, "MiB"}, {1LL << 10, "KiB"}};
  char b[64];
  for (auto &u : units) if (v >= u.scale) { snprintf(b, sizeof b, "%.1f %s", (double)v / (double)u.scale, u.suffix); return b; }
  return std::to_string(v) + " B";
}

}  // namespace dainstall
