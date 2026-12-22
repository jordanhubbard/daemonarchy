#include "sampler.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sstream>

namespace sampler {

std::string jint(int64_t v) { return std::to_string(v); }

std::string jreal(double v, int decimals) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.*f", decimals, v);
  return buf;
}

std::string jstr(const std::string &s) {
  std::string out = "\"";
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char b[8];
          std::snprintf(b, sizeof b, "\\u%04x", c);
          out += b;
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  return out + "\"";
}

static int64_t wall_us() {
  timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return int64_t(ts.tv_sec) * 1000000 + ts.tv_nsec / 1000;
}

Trace::Trace(std::string path, int64_t start_us, std::function<int64_t()> now_us)
    : path_(std::move(path)), start_us_(start_us), now_us_(now_us ? std::move(now_us) : wall_us) {}

void Trace::event(const std::string &name, const std::vector<Field> &fields) {
  if (path_.empty()) return;
  int64_t now = now_us_();
  std::string row = "{\"t_us\":" + jint(now) + ",\"since_start_us\":" + jint(now - start_us_) +
                    ",\"event\":" + jstr(name) + ",\"source\":\"install-trace-sampler\"";
  for (const auto &f : fields) row += "," + jstr(f.first) + ":" + f.second;
  row += "}\n";
  std::lock_guard<std::mutex> g(lock_);
  if (FILE *out = std::fopen(path_.c_str(), "a")) {
    std::fputs(row.c_str(), out);
    std::fclose(out);
  }
}

int64_t Row::get(const std::string &k) const {
  for (const auto &p : ints)
    if (p.first == k) return p.second;
  return 0;
}

// ^[A-Za-z][A-Za-z0-9_.:-]{0,31}$
bool valid_name(const std::string &s) {
  if (s.empty() || s.size() > 32 || !std::isalpha(static_cast<unsigned char>(s[0]))) return false;
  for (unsigned char c : s)
    if (!(std::isalnum(c) || c == '_' || c == '.' || c == ':' || c == '-')) return false;
  return true;
}

static std::vector<std::string> split_ws(const std::string &line) {
  std::istringstream in(line);
  std::vector<std::string> out;
  for (std::string w; in >> w;) out.push_back(w);
  return out;
}

static bool all_digits(const std::string &s) {
  if (s.empty()) return false;
  for (unsigned char c : s)
    if (!std::isdigit(c)) return false;
  return true;
}

static std::vector<std::string> lines(const std::string &text) {
  std::vector<std::string> out;
  std::istringstream in(text);
  for (std::string l; std::getline(in, l);) out.push_back(l);
  return out;
}

Table parse_netstat(const std::string &text) {
  Table result;
  for (const auto &line : lines(text)) {
    auto f = split_ws(line);
    if (f.size() < 11 || line.find("<Link#") == std::string::npos) continue;
    std::string name = f[0];
    while (!name.empty() && name.back() == '*') name.pop_back();
    if (name.rfind("lo", 0) == 0 || !valid_name(name)) continue;
    bool ok = true;
    for (size_t i = f.size() - 8; i < f.size(); i++) ok = ok && all_digits(f[i]);
    if (!ok) continue;
    auto c = [&](int i) { return int64_t(std::strtoull(f[f.size() - 8 + i].c_str(), nullptr, 10)); };
    Row r;
    // ipkts ierrs idrop ibytes opkts oerrs obytes coll
    r.ints = {{"ipkts", c(0)}, {"ierrs", c(1)}, {"ibytes", c(3)}, {"opkts", c(4)}, {"oerrs", c(5)}, {"obytes", c(6)}};
    result[name] = r;
  }
  return result;
}

Table parse_iostat(const std::string &text) {
  Table result;
  for (const auto &line : lines(text)) {
    auto f = split_ws(line);
    if (f.size() != 8 || !valid_name(f[0]) || f[0].rfind("pass", 0) == 0 || f[0].rfind("device", 0) == 0) continue;
    double v[7];
    bool ok = true;
    for (int i = 0; i < 7; i++) {
      char *end = nullptr;
      v[i] = std::strtod(f[i + 1].c_str(), &end);
      if (end == f[i + 1].c_str() || *end) ok = false;
    }
    if (!ok) continue;
    Row r;
    r.ints = {{"reads", int64_t(v[0])}, {"writes", int64_t(v[1])}, {"read_kib", int64_t(v[2])},
              {"write_kib", int64_t(v[3])}, {"qlen", int64_t(v[4])}};
    r.reals = {{"svc_s", v[5]}, {"busy_s", v[6]}};
    result[f[0]] = r;
  }
  return result;
}

static bool valid_devd_value(const std::string &v) {
  if (v.empty() || v.size() > 48) return false;
  for (unsigned char c : v)
    if (!(std::isalnum(c) || c == '_' || c == '.' || c == ':' || c == '-')) return false;
  return true;
}

std::optional<Devd> parse_devd(const std::string &raw) {
  size_t b = raw.find_first_not_of(" \t\r\n"), e = raw.find_last_not_of(" \t\r\n");
  if (b == std::string::npos) return std::nullopt;
  std::string line = raw.substr(b, e - b + 1);
  Devd d;
  switch (line[0]) {
    case '+': d.kind = "attach"; break;
    case '-': d.kind = "detach"; break;
    case '!': d.kind = "notify"; break;
    default: return std::nullopt;
  }
  if (d.kind != "notify") {
    std::string rest = line.substr(1);
    d.device = rest.substr(0, rest.find(' '));
    if (!valid_name(d.device)) return std::nullopt;
    return d;
  }
  for (const auto &item : split_ws(line.substr(1))) {
    size_t eq = item.find('=');
    if (eq == std::string::npos) continue;
    std::string key = item.substr(0, eq), val = item.substr(eq + 1);
    if ((key == "system" || key == "subsystem" || key == "type" || key == "cdev") && valid_devd_value(val)) {
      bool seen = false;
      for (auto &k : d.keys)
        if (k.first == key) { k.second = val; seen = true; }
      if (!seen) d.keys.push_back({key, val});
    }
  }
  if (d.keys.empty()) return std::nullopt;
  return d;
}

std::vector<std::pair<std::string, double>> cpu_percent(const std::vector<int64_t> &before,
                                                        const std::vector<int64_t> &after) {
  static const char *names[] = {"user", "nice", "system", "interrupt", "idle"};
  int64_t total = 0;
  std::vector<int64_t> delta;
  for (size_t i = 0; i < 5 && i < before.size() && i < after.size(); i++) {
    delta.push_back(after[i] - before[i]);
    total += delta.back();
  }
  if (total == 0) total = 1;
  std::vector<std::pair<std::string, double>> out;
  for (size_t i = 0; i < delta.size(); i++) {
    double p = 100.0 * double(delta[i]) / double(total);
    out.push_back({names[i], std::round(p * 10.0) / 10.0});
  }
  return out;
}

Table diff_rows(Trace &trace, const std::string &event, const Table &now, const Table &last, int64_t last_us,
                const std::vector<std::string> &keys) {
  int64_t elapsed = last_us ? std::max<int64_t>(trace.now() - last_us, 1) : 0;
  for (const auto &[name, row] : now) {
    auto it = last.find(name);
    if (it == last.end()) continue;
    std::vector<Field> deltas;
    bool moved = false;
    for (const auto &k : keys) {
      int64_t d = row.get(k) - it->second.get(k);
      moved = moved || d != 0;
      deltas.push_back({"d_" + k, jint(d)});
    }
    if (!moved) continue;
    std::vector<Field> f = {{"name", jstr(name)}, {"interval_us", jint(elapsed)}};
    for (const auto &p : row.ints) f.push_back({p.first, jint(p.second)});
    for (const auto &p : row.reals) f.push_back({p.first, jreal(p.second, 3)});
    f.insert(f.end(), deltas.begin(), deltas.end());
    trace.event(event, f);
  }
  return now;
}

}  // namespace sampler
