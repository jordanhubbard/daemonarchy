#include "util.h"

#include <sys/types.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>

namespace bt {

static std::string err() { return std::strerror(errno); }
static std::string err_text() { return std::strerror(errno); }

std::string read_file(const std::string &path) {
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) throw Fail(path + ": " + err());
  std::string out;
  char buf[1 << 16];
  for (;;) {
    ssize_t n = read(fd, buf, sizeof buf);
    if (n < 0) { std::string e = err(); close(fd); throw Fail(path + ": " + e); }
    if (n == 0) break;
    out.append(buf, (size_t)n);
  }
  close(fd);
  return out;
}

void write_file(const std::string &path, const std::string &data) {
  int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (fd < 0) throw Fail(path + ": " + err());
  size_t off = 0;
  while (off < data.size()) {
    ssize_t n = write(fd, data.data() + off, data.size() - off);
    if (n < 0) { std::string e = err(); close(fd); throw Fail(path + ": " + e); }
    off += (size_t)n;
  }
  if (close(fd) != 0) throw Fail(path + ": " + err());
}

void mkdir_p(const std::string &path) {
  if (path.empty() || path == ".") return;
  struct stat st;
  if (stat(path.c_str(), &st) == 0) {
    if (S_ISDIR(st.st_mode)) return;
    throw Fail(path + ": exists and is not a directory");
  }
  mkdir_p(dir_name(path));
  if (mkdir(path.c_str(), 0777) != 0 && errno != EEXIST) throw Fail(path + ": " + err());
}

bool is_symlink(const std::string &p) {
  struct stat st;
  return lstat(p.c_str(), &st) == 0 && S_ISLNK(st.st_mode);
}
bool is_dir(const std::string &p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
bool is_file(const std::string &p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}
bool exists(const std::string &p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0;
}

std::string readlink_str(const std::string &p) {
  char buf[PATH_MAX + 1];
  ssize_t n = readlink(p.c_str(), buf, PATH_MAX);
  if (n < 0) throw Fail(p + ": " + err());
  return std::string(buf, (size_t)n);
}

std::string base_name(const std::string &p) {
  size_t e = p.find_last_not_of('/');
  if (e == std::string::npos) return p.empty() ? "" : "/";
  size_t s = p.find_last_of('/', e);
  size_t b = s == std::string::npos ? 0 : s + 1;
  return p.substr(b, e - b + 1);
}

std::string dir_name(const std::string &p) {
  size_t e = p.find_last_not_of('/');
  if (e == std::string::npos) return p.empty() ? "" : "/";
  size_t s = p.find_last_of('/', e);
  if (s == std::string::npos) return "";
  size_t t = p.find_last_not_of('/', s);
  return t == std::string::npos ? "/" : p.substr(0, t + 1);
}

std::string join(const std::string &a, const std::string &b) {
  if (!b.empty() && b[0] == '/') return b;
  if (a.empty() || a.back() == '/') return a + b;
  return a + "/" + b;
}

std::string normpath(const std::string &p) {
  if (p.empty()) return ".";
  bool abs = p[0] == '/';
  size_t lead = abs ? (p.size() >= 2 && p[1] == '/' && (p.size() == 2 || p[2] != '/') ? 2 : 1) : 0;
  std::vector<std::string> out;
  for (const auto &c : split(p, '/')) {
    if (c.empty() || c == ".") continue;
    if (c != ".." || (!abs && (out.empty() || out.back() == ".."))) out.push_back(c);
    else if (!out.empty()) out.pop_back();
  }
  std::string r = join_lines(out, "/");
  if (abs) r = std::string(lead, '/') + r;
  return r.empty() ? "." : r;
}

std::string abspath(const std::string &p) {
  if (!p.empty() && p[0] == '/') return normpath(p);
  char buf[PATH_MAX + 1];
  if (!getcwd(buf, sizeof buf)) throw Fail("getcwd: " + err());
  return normpath(std::string(buf) + "/" + p);
}

std::string realpath_str(const std::string &p) {
  char buf[PATH_MAX + 1];
  if (!realpath(p.c_str(), buf)) return abspath(p);
  return buf;
}

std::vector<std::string> split(const std::string &s, char sep) {
  std::vector<std::string> out;
  size_t b = 0;
  for (;;) {
    size_t e = s.find(sep, b);
    if (e == std::string::npos) { out.push_back(s.substr(b)); return out; }
    out.push_back(s.substr(b, e - b));
    b = e + 1;
  }
}

std::vector<std::string> splitlines(const std::string &s) {
  std::vector<std::string> out;
  size_t b = 0, i = 0;
  while (i < s.size()) {
    if (s[i] == '\n' || s[i] == '\r') {
      out.push_back(s.substr(b, i - b));
      if (s[i] == '\r' && i + 1 < s.size() && s[i + 1] == '\n') i++;
      b = ++i;
    } else {
      i++;
    }
  }
  if (b < s.size()) out.push_back(s.substr(b));
  return out;
}

std::string strip(const std::string &s) {
  auto sp = [](unsigned char c) { return c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f); };
  size_t b = 0, e = s.size();
  while (b < e && sp(s[b])) b++;
  while (e > b && sp(s[e - 1])) e--;
  return s.substr(b, e - b);
}

std::string join_lines(const std::vector<std::string> &v, const std::string &sep) {
  std::string out;
  for (size_t i = 0; i < v.size(); i++) out += (i ? sep : "") + v[i];
  return out;
}

bool starts_with(const std::string &s, const std::string &p) { return s.compare(0, p.size(), p) == 0; }
bool ends_with(const std::string &s, const std::string &p) { return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0; }

std::string octal(unsigned v, int width) {
  char buf[40];
  snprintf(buf, sizeof buf, "%0*o", width, v);
  return buf;
}

long parse_octal(const std::string &s) {
  std::string t = strip(s);
  if (t.empty()) throw Fail("invalid literal for int() with base 8: '" + s + "'");
  for (char c : t) if (c < '0' || c > '7') throw Fail("invalid literal for int() with base 8: '" + s + "'");
  return strtol(t.c_str(), nullptr, 8);
}

void walk(const std::string &top, std::vector<WalkDir> *out) {
  // top down, depth first, names sorted
  struct Rec {
    std::vector<WalkDir> *out;
    void go(const std::string &path, const std::string &rel) {
      WalkDir d;
      d.path = path;
      d.rel = rel;
      DIR *dir = opendir(path.c_str());
      if (!dir) return;   // os.walk ignores a directory it cannot list
      std::vector<std::string> names;
      while (struct dirent *e = readdir(dir)) {
        std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
      }
      closedir(dir);
      std::sort(names.begin(), names.end());
      for (const auto &n : names) {
        std::string p = path + "/" + n;
        if (is_dir(p)) {
          d.dirs.push_back(n);
          d.dir_is_link.push_back(is_symlink(p));
        } else {
          d.files.push_back(n);
        }
      }
      out->push_back(d);
      for (size_t i = 0; i < d.dirs.size(); i++)
        if (!d.dir_is_link[i]) go(path + "/" + d.dirs[i], rel == "." ? d.dirs[i] : rel + "/" + d.dirs[i]);
    }
  } rec{out};
  rec.go(top, ".");
}

std::string sorted_join(const std::set<std::string> &s) {
  std::string out;
  for (const auto &x : s) out += x + "\n";
  return out;
}

}  // namespace bt

#include <sys/wait.h>
#include <poll.h>
#include <signal.h>
#include <chrono>

namespace bt {

static int spawn(const std::vector<std::string> &argv, const std::string &cwd, const std::string *input, std::string *out, std::string *err, int timeout_ms = -1) {
  int po[2], pe[2], pi[2] = {-1, -1};
  if (pipe(po) != 0 || pipe(pe) != 0) throw Fail("pipe: " + err_text());
  if (input && pipe(pi) != 0) throw Fail("pipe: " + err_text());
  pid_t pid = fork();
  if (pid < 0) throw Fail("fork: " + err_text());
  if (pid == 0) {
    if (!cwd.empty() && chdir(cwd.c_str()) != 0) _exit(127);
    if (input) { dup2(pi[0], 0); close(pi[0]); close(pi[1]); }
    dup2(po[1], 1);
    dup2(pe[1], 2);
    close(po[0]); close(po[1]); close(pe[0]); close(pe[1]);
    std::vector<char *> av;
    for (const auto &s : argv) av.push_back(const_cast<char *>(s.c_str()));
    av.push_back(nullptr);
    execvp(av[0], av.data());
    _exit(127);
  }
  close(po[1]); close(pe[1]);
  // The input is written from the poll loop, not before it: a child that answers before it has read everything (xz, on a large file) would
  // otherwise block on a full stdout pipe while this process blocks on the full stdin pipe.
  size_t off = 0;
  if (input) {
    close(pi[0]);
    fcntl(pi[1], F_SETFL, fcntl(pi[1], F_GETFL) | O_NONBLOCK);
    if (input->empty()) { close(pi[1]); pi[1] = -1; }
  }
  struct pollfd fds[3] = {{po[0], POLLIN, 0}, {pe[0], POLLIN, 0}, {input && pi[1] >= 0 ? pi[1] : -1, POLLOUT, 0}};
  int open_fds = 2;
  char buf[1 << 16];
  auto start = std::chrono::steady_clock::now();
  bool timed_out = false;
  signal(SIGPIPE, SIG_IGN);   // a child that exits without reading its input is an exit status, not a signal for us
  while (open_fds > 0) {
    int wait = -1;
    if (timeout_ms >= 0) {
      long left = timeout_ms - (long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
      if (left <= 0) { timed_out = true; kill(pid, SIGKILL); break; }
      wait = (int)left;
    }
    int pr = poll(fds, 3, wait);
    if (pr == 0) continue;
    if (pr < 0) { if (errno == EINTR) continue; break; }
    if (fds[2].fd >= 0 && (fds[2].revents & (POLLOUT | POLLERR | POLLHUP))) {
      ssize_t n = write(fds[2].fd, input->data() + off, std::min<size_t>(input->size() - off, 1 << 16));
      if (n > 0) off += (size_t)n;
      if ((n < 0 && errno != EAGAIN && errno != EINTR) || off >= input->size()) { close(fds[2].fd); fds[2].fd = -1; }
    }
    for (int i = 0; i < 2; i++) {
      if (fds[i].fd < 0 || !(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
      ssize_t n = read(fds[i].fd, buf, sizeof buf);
      if (n > 0) (i == 0 ? out : err)->append(buf, (size_t)n);
      else { close(fds[i].fd); fds[i].fd = -1; open_fds--; }
    }
  }
  for (auto &f : fds) if (f.fd >= 0) close(f.fd);
  int status = 0;
  waitpid(pid, &status, 0);
  if (timed_out) return 124;
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

int run_capture(const std::vector<std::string> &argv, const std::string &cwd, std::string *out, std::string *err, int timeout_ms) {
  std::string e;
  return spawn(argv, cwd, nullptr, out, err ? err : &e, timeout_ms);
}

int run_pipe(const std::vector<std::string> &argv, const std::string &input, std::string *out) {
  std::string e;
  return spawn(argv, "", &input, out, &e);
}

std::vector<std::string> list_dir(const std::string &path) {
  std::vector<std::string> names;
  if (DIR *dir = opendir(path.c_str())) {
    while (struct dirent *e = readdir(dir)) {
      std::string n = e->d_name;
      if (n != "." && n != "..") names.push_back(n);
    }
    closedir(dir);
  }
  std::sort(names.begin(), names.end());
  return names;
}

}  // namespace bt

namespace bt {

Opts parse_opts(const Args &args, const std::set<std::string> &with_value, const std::set<std::string> &flag_names) {
  Opts o;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string &a = args[i];
    if (a.rfind("--", 0) != 0) { o.positional.push_back(a); continue; }
    std::string name = a, val;
    bool inline_val = false;
    size_t eq = a.find('=');
    if (eq != std::string::npos) { name = a.substr(0, eq); val = a.substr(eq + 1); inline_val = true; }
    if (flag_names.count(name)) { o.flags.insert(name); continue; }
    if (!with_value.count(name)) throw Fail("unrecognized argument: " + a);
    if (!inline_val) {
      if (i + 1 >= args.size()) throw Fail("argument " + name + ": expected one argument");
      val = args[++i];
    }
    o.values[name].push_back(val);
  }
  return o;
}

}  // namespace bt
