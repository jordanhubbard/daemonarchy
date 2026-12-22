#include "trace.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace logintrace {

static bool digits(const std::string &s) {
  if (s.empty()) return false;
  for (unsigned char c : s)
    if (!std::isdigit(c)) return false;
  return true;
}

// str.split(None, 4): up to 5 fields, the last keeps the rest of the line.
static std::vector<std::string> split5(const std::string &line) {
  std::vector<std::string> out;
  size_t i = 0, n = line.size();
  while (i < n && out.size() < 4) {
    while (i < n && std::isspace(static_cast<unsigned char>(line[i]))) i++;
    if (i >= n) break;
    size_t j = i;
    while (j < n && !std::isspace(static_cast<unsigned char>(line[j]))) j++;
    out.push_back(line.substr(i, j - i));
    i = j;
  }
  while (i < n && std::isspace(static_cast<unsigned char>(line[i]))) i++;
  if (i < n && out.size() == 4) {
    size_t e = line.find_last_not_of(" \t\r\n");
    out.push_back(line.substr(i, e - i + 1));
  }
  return out;
}

std::vector<Proc> parse_ps(const std::string &text) {
  std::vector<Proc> rows;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    auto p = split5(line);
    if (p.size() < 4 || !digits(p[0]) || !digits(p[1]) || !digits(p[2])) continue;
    Proc r;
    r.pid = std::stoi(p[0]);
    r.ppid = std::stoi(p[1]);
    r.uid = std::stoi(p[2]);
    r.comm = p[3];
    r.args = p.size() > 4 ? p[4] : "";
    rows.push_back(r);
  }
  return rows;
}

void Recorder::mark(const std::string &name, int64_t t_us) {
  for (const auto &e : events_)
    if (e.first == name) return;
  events_.push_back({name, t_us});
}

bool Recorder::has(const std::string &name) const {
  for (const auto &e : events_)
    if (e.first == name) return true;
  return false;
}

int64_t Recorder::at(const std::string &name) const {
  for (const auto &e : events_)
    if (e.first == name) return e.second;
  return 0;
}

static bool contains(const std::string &s, const char *needle) { return s.find(needle) != std::string::npos; }

void Recorder::observe(const std::vector<Proc> &rows, int64_t t, bool wayland_socket, bool monitor_ready) {
  for (const auto &r : rows) {
    bool comp = r.comm == "Hyprland" || r.comm == "hyprland";
    bool user = r.uid >= kUserUid && r.uid != sddm_uid_;
    if (r.comm == "sddm") {
      mark("sddm", t);
    } else if (comp && r.uid == sddm_uid_) {
      mark("greeter_compositor", t);
    } else if (r.comm == "sddm-helper" && contains(r.args, "--start")) {
      mark(contains(r.args, "--greeter") ? "greeter_ready" : "login", t);
    } else if (user && contains(r.args.substr(0, r.args.find(" -- ")), "ck-launch-session")) {
      mark("ck_launch_session", t);
    } else if (user && r.args.rfind("dbus-run-session", 0) == 0) {
      mark("dbus_run_session", t);
    } else if (comp && user) {
      mark("user_compositor", t);
    } else if (r.comm == "quickshell" && user) {
      mark("quickshell", t);
    } else if (r.comm == "Xwayland" && user) {
      mark("xwayland", t);
    }
  }
  if (wayland_socket) mark("wayland_socket", t);
  if (monitor_ready) mark("monitor_ready", t);
}

bool Recorder::done() const {
  return has("login") && has("user_compositor") && has("monitor_ready") && has("quickshell");
}

std::string Recorder::record(int64_t boot_us, bool complete) const {
  auto by_time = [](std::vector<std::pair<std::string, int64_t>> v) {
    std::stable_sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.second < b.second; });
    return v;
  };
  std::string out = "{\"schema\":\"daemonarchy/login-trace@1\",\"boot_us\":" + std::to_string(boot_us) +
                    ",\"complete\":" + (complete ? "true" : "false") + ",\"events\":{";
  bool first = true;
  for (const auto &e : by_time(events_)) {
    out += (first ? "\"" : ",\"") + e.first + "\":" + std::to_string(e.second);
    first = false;
  }
  out += "},\"since_login_ms\":{";
  std::vector<std::pair<std::string, int64_t>> since;
  if (has("login")) {
    int64_t login = at("login");
    for (const auto &e : events_) {
      if (e.second < login || e.first == "login") continue;
      // Python round(): half to even on the millisecond quotient.
      double ms = double(e.second - login) / 1000.0;
      since.push_back({e.first, int64_t(std::nearbyint(ms))});
    }
  }
  first = true;
  for (const auto &e : by_time(since)) {
    out += (first ? "\"" : ",\"") + e.first + "\":" + std::to_string(e.second);
    first = false;
  }
  return out + "}}";
}

void write_record(const std::string &record, const std::string &path) {
  std::vector<std::string> lines;
  {
    std::ifstream in(path);
    for (std::string l; std::getline(in, l);) lines.push_back(l);
  }
  if (lines.size() > size_t(kKeepLines - 1)) lines.erase(lines.begin(), lines.end() - (kKeepLines - 1));
  lines.push_back(record);
  if (FILE *f = std::fopen(path.c_str(), "w")) {
    for (const auto &l : lines) std::fprintf(f, "%s\n", l.c_str());
    std::fclose(f);
  }
}

}  // namespace logintrace
