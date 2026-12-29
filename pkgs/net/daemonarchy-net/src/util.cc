#include "util.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

namespace dnet {

std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::vector<std::string> split_ws(const std::string &s) {
  std::vector<std::string> v;
  std::istringstream is(s);
  std::string w;
  while (is >> w) v.push_back(w);
  return v;
}
std::vector<std::string> split(const std::string &s, char sep) {
  std::vector<std::string> v;
  size_t a = 0;
  for (;;) {
    size_t b = s.find(sep, a);
    v.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
    if (b == std::string::npos) break;
    a = b + 1;
  }
  return v;
}
std::string join(const std::vector<std::string> &v, const std::string &sep) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
  return o;
}
std::string lower(std::string s) {
  for (auto &c : s) c = (char)tolower((unsigned char)c);
  return s;
}
bool starts_with(const std::string &s, const std::string &p) { return s.compare(0, p.size(), p) == 0; }
bool ends_with(const std::string &s, const std::string &p) { return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0; }
bool has_word(const std::string &line, const std::string &word) {
  for (auto &w : split_ws(line)) if (w == word) return true;
  return false;
}

bool valid_ipv4(const std::string &s) {
  auto parts = split(s, '.');
  if (parts.size() != 4) return false;
  int v[4];
  for (size_t i = 0; i < 4; i++) {
    if (parts[i].empty() || parts[i].size() > 3) return false;
    for (char c : parts[i]) if (!isdigit((unsigned char)c)) return false;
    v[i] = std::stoi(parts[i]);
    if (v[i] > 255) return false;
  }
  return v[0] != 0 && v[0] != 127 && v[0] < 224;
}
bool valid_cidr(const std::string &s) {
  size_t slash = s.find('/');
  if (slash == std::string::npos || !valid_ipv4(s.substr(0, slash))) return false;
  std::string p = s.substr(slash + 1);
  if (p.empty() || p.size() > 2) return false;
  for (char c : p) if (!isdigit((unsigned char)c)) return false;
  return std::stoi(p) <= 32;
}
bool valid_ifname(const std::string &s) {
  if (s.size() < 2 || s.size() > 16 || !islower((unsigned char)s[0]) || !isdigit((unsigned char)s.back())) return false;
  for (char c : s) if (!(islower((unsigned char)c) || isdigit((unsigned char)c) || c == '_')) return false;
  return true;
}
bool valid_bssid(const std::string &s) {
  if (s.size() != 17) return false;
  for (size_t i = 0; i < 17; i++) {
    if (i % 3 == 2) { if (s[i] != ':') return false; }
    else if (!isxdigit((unsigned char)s[i])) return false;
  }
  return true;
}
bool valid_country(const std::string &s) { return s.size() == 2 && isupper((unsigned char)s[0]) && isupper((unsigned char)s[1]); }
std::string hex_encode(const std::string &s) {
  static const char *d = "0123456789abcdef";
  std::string o;
  for (unsigned char c : s) { o += d[c >> 4]; o += d[c & 15]; }
  return o;
}

bool read_file(const std::string &path, std::string *out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}
bool file_exists(const std::string &path) { struct stat st; return stat(path.c_str(), &st) == 0; }
bool is_dir(const std::string &path) { struct stat st; return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
long file_mtime(const std::string &path) { struct stat st; return stat(path.c_str(), &st) == 0 ? (long)st.st_mtime : -1; }
bool mkdirs(const std::string &path, unsigned mode) {
  if (path.empty() || is_dir(path)) return true;
  size_t slash = path.find_last_of('/');
  if (slash != std::string::npos && slash > 0 && !mkdirs(path.substr(0, slash), mode)) return false;
  return mkdir(path.c_str(), mode) == 0 || is_dir(path);
}
bool write_atomic(const std::string &path, const std::string &content, unsigned mode, bool durable) {
  std::string tmp = path + ".new." + std::to_string((long)getpid());
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, mode);
  if (fd < 0) return false;
  size_t off = 0;
  while (off < content.size()) {
    ssize_t n = write(fd, content.data() + off, content.size() - off);
    if (n <= 0) { close(fd); unlink(tmp.c_str()); return false; }
    off += (size_t)n;
  }
  fchmod(fd, mode);
  if (durable) fsync(fd);
  close(fd);
  if (rename(tmp.c_str(), path.c_str()) != 0) { unlink(tmp.c_str()); return false; }
  if (!durable) return true;
  size_t slash = path.find_last_of('/');
  int dfd = open(slash == std::string::npos ? "." : (slash == 0 ? "/" : path.substr(0, slash)).c_str(), O_RDONLY);
  if (dfd >= 0) { fsync(dfd); close(dfd); }
  return true;
}

std::map<std::string, std::string> parse_kv(const std::string &text) {
  std::map<std::string, std::string> m;
  std::istringstream is(text);
  std::string line;
  while (std::getline(is, line)) {
    size_t eq = line.find('=');
    if (eq == std::string::npos || eq == 0) continue;
    m[line.substr(0, eq)] = line.substr(eq + 1);
  }
  return m;
}
std::map<std::string, std::string> Kv::all() const {
  std::string t;
  if (path_.empty() || !read_file(path_, &t)) return {};
  return parse_kv(t);
}
std::string Kv::get(const std::string &key) const {
  auto m = all();
  auto it = m.find(key);
  return it == m.end() ? "" : it->second;
}
bool Kv::set(const std::string &key, const std::string &value) {
  auto m = all();
  std::string v = value;
  for (auto &c : v) if (c == '\n' || c == '\r') c = ' ';
  m[key] = v;
  std::string out;
  for (auto &kv : m) out += kv.first + "=" + kv.second + "\n";
  size_t slash = path_.find_last_of('/');
  if (slash != std::string::npos) mkdirs(path_.substr(0, slash), 0700);
  return write_atomic(path_, out, 0600);
}

std::string utc_stamp(long t) {
  time_t tt = (time_t)t;
  struct tm tm;
  gmtime_r(&tt, &tm);
  char b[32];
  strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return b;
}
void Log::line(const std::string &msg) const {
  if (path_.empty()) return;
  FILE *f = fopen(path_.c_str(), "a");
  if (!f) return;
  fprintf(f, "%s %s\n", utc_stamp((long)time(nullptr)).c_str(), msg.c_str());
  fclose(f);
}

}  // namespace dnet

namespace dnet {
std::string resolve_link(const std::string &path) {
  std::string cur = path;
  for (int i = 0; i < 8; i++) {
    char buf[4096];
    ssize_t n = readlink(cur.c_str(), buf, sizeof buf - 1);
    if (n <= 0) return cur;
    std::string t(buf, (size_t)n);
    if (t[0] != '/') {
      size_t slash = cur.find_last_of('/');
      t = (slash == std::string::npos ? "" : cur.substr(0, slash + 1)) + t;
    }
    cur = t;
  }
  return cur;
}
}  // namespace dnet
