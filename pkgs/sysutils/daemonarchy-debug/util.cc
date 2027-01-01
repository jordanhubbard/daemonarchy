#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>

#include "dbg.h"
#include "system/common/posix.hpp"

namespace ddbg {

namespace {
std::string env_or(const char *name, const char *dflt) { const char *e = getenv(name); return e && *e ? e : dflt; }
}  // namespace

std::string state_dir() { return env_or("DAEMONARCHY_DEBUG_STATE", "/var/db/daemonarchy/remote-debug"); }
std::string status_path() { return env_or("DAEMONARCHY_DEBUG_STATUS", "/var/run/daemonarchy-debug.status"); }
std::string log_dir() { return env_or("DAEMONARCHY_DEBUG_LOGS", "/var/log/daemonarchy-debug"); }
std::string self_path() { return env_or("DAEMONARCHY_DEBUG_SELF", "/usr/sbin/daemonarchy-debug"); }

bool is_fp(const std::string &s) {
  if (s.empty() || s.size() > 100) return false;
  for (unsigned char c : s) if (!(isalnum(c) || c == '+' || c == '/' || c == '=' || c == ':')) return false;
  return true;
}
std::string fp_file(const std::string &fp) {   // SHA256:abc/def+ghi -> SHA256.abc_def-ghi
  std::string o;
  for (char c : fp) o += c == '/' ? '_' : c == '+' ? '-' : c == ':' ? '.' : c;
  return o;
}
void mkdirs(const std::string &p, mode_t m) {
  std::string cur;
  std::istringstream in(p);
  std::string part;
  while (std::getline(in, part, '/')) {
    if (part.empty()) continue;
    cur += "/" + part;
    if (mkdir(cur.c_str(), m) != 0 && errno != EEXIST) { perror(cur.c_str()); exit(1); }
  }
  chmod(p.c_str(), m);
}
bool exists(const std::string &p) { struct stat st; return lstat(p.c_str(), &st) == 0; }
int64_t mtime(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 ? (int64_t)st.st_mtime : 0; }
int64_t file_size(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 ? (int64_t)st.st_size : 0; }
std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream b; b << f.rdbuf(); return b.str(); }
bool spit(const std::string &p, const std::string &t, mode_t m) {
  // Dot-prefixed temporary file beside the target so list_dir() (which skips '.')
  // never observes a half-written record in pending/.
  dposix::WriteOptions opt;
  opt.mode = m;
  opt.fsync_file = true;
  opt.dot_prefix = true;
  return dposix::write_file_atomic(p, t, opt);
}
void append_file(const std::string &p, const std::string &t, mode_t m) {
  int fd = open(p.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, m);
  if (fd < 0) return;
  ssize_t ignored = write(fd, t.data(), t.size());
  (void)ignored;
  close(fd);
}
std::string trim(std::string s) {
  while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
  size_t i = 0;
  while (i < s.size() && isspace((unsigned char)s[i])) i++;
  return s.substr(i);
}
std::vector<std::string> list_dir(const std::string &d) {
  std::vector<std::string> o;
  if (DIR *dir = opendir(d.c_str())) {
    while (dirent *e = readdir(dir)) if (e->d_name[0] != '.') o.push_back(e->d_name);
    closedir(dir);
  }
  std::sort(o.begin(), o.end());
  return o;
}

int run(const std::vector<std::string> &argv, std::string *out, int timeout_s) {
  dposix::ProcessOptions opt;
  opt.stdout_mode = out ? dposix::StreamMode::Capture : dposix::StreamMode::Discard;
  opt.stderr_mode = dposix::StreamMode::Discard;
  opt.merge_stderr = (out != nullptr);
  opt.timeout_ms = timeout_s > 0 ? timeout_s * 1000 : 0;
  opt.new_pgroup = true;
  dposix::ProcessResult r = dposix::run_process(argv, opt);
  if (r.spawn_failed) return -1;
  if (out) *out = std::move(r.out);
  if (r.timed_out) return 124;
  return r.exited ? r.exit_code : -1;
}

std::string utc_now() {
  time_t t = time(nullptr);
  struct tm tm;
  gmtime_r(&t, &tm);
  char b[32];
  strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return b;
}

std::string sanitize_activity(const std::string &raw) {
  std::string o;
  for (unsigned char c : raw) {
    if (c == '\n' || c == '\r' || c == '\t') o += ' ';
    else if (c >= 0x20 && c <= 0x7e) o += (char)c;
    if (o.size() >= 160) break;
  }
  return trim(o);
}

std::string proc_command(pid_t pid) {
  std::string out;
  if (pid <= 1 || run({"ps", "-p", std::to_string(pid), "-o", "command="}, &out) != 0) return "";
  return trim(out);
}

}  // namespace ddbg
