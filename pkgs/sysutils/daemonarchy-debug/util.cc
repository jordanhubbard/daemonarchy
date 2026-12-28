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
  // the temporary file is a dot file beside the target: list_dir() never lists it, so a reader of pending/ cannot take the half-written file for a
  // record (it did, in the first version: the console asked about "<name>.tmp", the approval went to that name and the agent's key waited for the
  // real one until the 60 second timeout)
  size_t slash = p.rfind('/');
  std::string tmp = slash == std::string::npos ? "." + p + ".tmp" : p.substr(0, slash + 1) + "." + p.substr(slash + 1) + ".tmp";
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, m);
  if (fd < 0) return false;
  bool ok = write(fd, t.data(), t.size()) == (ssize_t)t.size();
  fsync(fd);
  close(fd);
  if (!ok || rename(tmp.c_str(), p.c_str()) != 0) { unlink(tmp.c_str()); return false; }
  return true;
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
  int p[2] = {-1, -1};
  if (out && pipe(p) != 0) return -1;
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    int nul = open("/dev/null", O_RDWR);
    if (nul >= 0) dup2(nul, 0);
    if (out) { dup2(p[1], 1); dup2(p[1], 2); close(p[0]); close(p[1]); }
    else if (nul >= 0) { dup2(nul, 1); dup2(nul, 2); }
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  if (out) {
    close(p[1]);
    out->clear();
    char b[4096];
    ssize_t n;
    auto t0 = std::chrono::steady_clock::now();
    bool timed_out = false;
    fcntl(p[0], F_SETFL, fcntl(p[0], F_GETFL) | O_NONBLOCK);
    for (;;) {
      n = read(p[0], b, sizeof b);
      if (n > 0) { out->append(b, (size_t)n); continue; }
      if (n == 0) break;
      if (errno != EAGAIN && errno != EINTR) break;
      if (timeout_s && std::chrono::steady_clock::now() - t0 > std::chrono::seconds(timeout_s)) { kill(pid, SIGKILL); timed_out = true; break; }
      usleep(20000);
    }
    close(p[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    return timed_out ? 124 : WIFEXITED(st) ? WEXITSTATUS(st) : -1;
  }
  int st = 0;
  auto t0 = std::chrono::steady_clock::now();
  for (;;) {
    pid_t r = waitpid(pid, &st, WNOHANG);
    if (r == pid) break;
    if (r < 0) return -1;
    if (timeout_s && std::chrono::steady_clock::now() - t0 > std::chrono::seconds(timeout_s)) { kill(pid, SIGKILL); waitpid(pid, &st, 0); return 124; }
    usleep(20000);
  }
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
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
