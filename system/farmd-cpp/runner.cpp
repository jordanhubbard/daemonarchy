// SPDX-License-Identifier: BSD-2-Clause
#include "runner.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef __FreeBSD__
#include <sys/param.h>
#include <sys/jail.h>
#endif

namespace farmd {
namespace {

class ProcessRunner : public Runner {
 public:
  const char* name() const override { return "process"; }
};

#ifdef __linux__

bool write_file(const std::string& path, const std::string& s) {
  int fd = open(path.c_str(), O_WRONLY);
  if (fd < 0) return false;
  ssize_t n = write(fd, s.data(), s.size());
  int e = errno;
  close(fd);
  errno = e;
  return n == static_cast<ssize_t>(s.size());
}

std::string read_file_str(const std::string& path) {
  std::ifstream f(path);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

bool mkdir_p(const std::string& p) {
  std::string cur;
  for (size_t i = 0; i < p.size();) {
    size_t e = p.find('/', i == 0 ? 1 : i);
    if (e == std::string::npos) e = p.size();
    cur = p.substr(0, e);
    if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) return false;
    i = e + 1;
  }
  return true;
}

class CgroupRunner : public Runner {
 public:
  explicit CgroupRunner(const RunnerConfig& c) : cfg_(c) {}
  const char* name() const override { return "cgroup"; }

  bool setup(std::string* err) {
    struct stat st;
    if (stat("/sys/fs/cgroup/cgroup.controllers", &st) != 0) { *err = "runner cgroup: no cgroup v2 hierarchy at /sys/fs/cgroup"; return false; }
    std::string own;
    for (const std::string& line : split_lines(read_file_str("/proc/self/cgroup")))
      if (line.rfind("0::", 0) == 0) own = "/sys/fs/cgroup" + line.substr(3);
    root_ = cfg_.cgroup_root.empty() ? own : cfg_.cgroup_root;
    if (root_.empty()) { *err = "runner cgroup: cannot find this process's cgroup"; return false; }
    if (!mkdir_p(root_)) { *err = "runner cgroup: cannot create " + root_ + ": " + strerror(errno); return false; }
    // A cgroup that holds processes cannot hand controllers to its children: move farmd into a leaf of its own.
    if (!read_file_str(root_ + "/cgroup.procs").empty()) {
      std::string leaf = root_ + "/farmd-main";
      if (mkdir(leaf.c_str(), 0755) != 0 && errno != EEXIST) { *err = "runner cgroup: cannot create " + leaf + ": " + strerror(errno); return false; }
      if (!write_file(leaf + "/cgroup.procs", std::to_string(getpid()))) { *err = "runner cgroup: cannot move into " + leaf + ": " + strerror(errno); return false; }
    }
    if (!write_file(root_ + "/cgroup.subtree_control", "+memory +pids")) {
      *err = std::string("runner cgroup: cannot enable the memory and pids controllers in ") + root_ + ": " + strerror(errno) +
             " (is the cgroup delegated to this user?)";
      return false;
    }
    // groups left by an earlier farmd that are empty now
    if (DIR* d = opendir(root_.c_str())) {
      while (auto* e = readdir(d)) if (strncmp(e->d_name, "t-", 2) == 0) rmdir((root_ + "/" + e->d_name).c_str());
      closedir(d);
    }
    return true;
  }

  bool prepare(const std::string& id, const Limits& res, RunnerPrep* p, std::string* err) override {
    std::string g = dir(id);
    if (mkdir(g.c_str(), 0755) != 0 && errno != EEXIST) { *err = "cgroup: " + std::string(strerror(errno)); return false; }
    if (!write_file(g + "/memory.max", std::to_string(res.mem_bytes))) { *err = "cgroup: memory.max: " + std::string(strerror(errno)); rmdir(g.c_str()); return false; }
    write_file(g + "/memory.swap.max", "0");   // not every kernel has swap accounting
    if (!write_file(g + "/pids.max", std::to_string(cfg_.cgroup_pids))) { *err = "cgroup: pids.max: " + std::string(strerror(errno)); rmdir(g.c_str()); return false; }
    p->procs = g + "/cgroup.procs";
    return true;
  }

  bool enter(const RunnerPrep& p) override {
    int fd = open(p.procs.c_str(), O_WRONLY);
    if (fd < 0) return false;
    char b[32];
    int n = snprintf(b, sizeof b, "%d", static_cast<int>(getpid()));
    bool ok = write(fd, b, static_cast<size_t>(n)) == n;
    close(fd);
    return ok;
  }

  void kill_all(const std::string& id) override {
    std::string g = dir(id);
    if (write_file(g + "/cgroup.kill", "1")) return;
    std::istringstream is(read_file_str(g + "/cgroup.procs"));
    int pid;
    while (is >> pid) kill(pid, SIGKILL);
  }

  void cleanup(const std::string& id) override {
    kill_all(id);
    std::string g = dir(id);
    for (int i = 0; i < 50; ++i) {   // a killed process leaves the group a moment later
      if (rmdir(g.c_str()) == 0 || errno == ENOENT) return;
      usleep(20000);
    }
  }

  std::string note(const std::string& id) override {
    std::istringstream is(read_file_str(dir(id) + "/memory.events"));
    std::string k;
    long long v;
    while (is >> k >> v) if (k == "oom_kill" && v > 0) return "killed by the cgroup memory limit";
    return "";
  }

 private:
  static std::vector<std::string> split_lines(const std::string& s) {
    std::vector<std::string> o;
    std::istringstream is(s);
    std::string l;
    while (std::getline(is, l)) o.push_back(l);
    return o;
  }
  std::string dir(const std::string& id) const { return root_ + "/t-" + id; }
  RunnerConfig cfg_;
  std::string root_;
};

#endif  // __linux__

#ifdef __FreeBSD__

class JailRunner : public Runner {
 public:
  explicit JailRunner(const RunnerConfig& c) : cfg_(c) {}
  const char* name() const override { return "jail"; }

  bool setup(std::string* err) {
    if (geteuid() != 0) { *err = "runner jail: jail(2) needs root"; return false; }
    struct stat st;
    if (stat(cfg_.jail_path.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) { *err = "runner jail: jail.path " + cfg_.jail_path + " is not a directory"; return false; }
    return true;
  }

  bool prepare(const std::string& id, const Limits&, RunnerPrep* p, std::string* err) override {
    (void)err;
    // jail parameters as name, value pairs: strings include their NUL, ip4 and ip6 are ints (libjail would convert the keywords)
    auto mode = [](const std::string& m) { return m == "disable" ? JAIL_SYS_DISABLE : m == "new" ? JAIL_SYS_NEW : JAIL_SYS_INHERIT; };
    p->strs = {"name", "farmd-" + id, "path", cfg_.jail_path, "ip4", "ip6"};
    p->ints[0] = mode(cfg_.jail_ip4);
    p->ints[1] = mode(cfg_.jail_ip6);
    p->iov.clear();
    auto add = [&](const void* base, size_t len) { struct iovec v; v.iov_base = const_cast<void*>(base); v.iov_len = len; p->iov.push_back(v); };
    add(p->strs[0].c_str(), p->strs[0].size() + 1); add(p->strs[1].c_str(), p->strs[1].size() + 1);
    add(p->strs[2].c_str(), p->strs[2].size() + 1); add(p->strs[3].c_str(), p->strs[3].size() + 1);
    add(p->strs[4].c_str(), p->strs[4].size() + 1); add(&p->ints[0], sizeof(int));
    add(p->strs[5].c_str(), p->strs[5].size() + 1); add(&p->ints[1], sizeof(int));
    return true;
  }

  bool enter(const RunnerPrep& p) override {
    return jail_set(const_cast<struct iovec*>(p.iov.data()), static_cast<unsigned>(p.iov.size()), JAIL_CREATE | JAIL_ATTACH) >= 0;
  }

  void kill_all(const std::string& id) override {
    std::string n = "farmd-" + id;
    struct iovec v[2];
    char key[] = "name";
    v[0].iov_base = key; v[0].iov_len = sizeof key;
    v[1].iov_base = const_cast<char*>(n.c_str()); v[1].iov_len = n.size() + 1;
    int jid = jail_get(v, 2, 0);
    if (jid > 0) jail_remove(jid);   // kills every process in the jail
  }

 private:
  RunnerConfig cfg_;
};

#endif  // __FreeBSD__

}  // namespace

std::unique_ptr<Runner> Runner::make(const RunnerConfig& c, std::string* err) {
  if (c.kind == "process") return std::unique_ptr<Runner>(new ProcessRunner);
#ifdef __linux__
  if (c.kind == "cgroup") {
    std::unique_ptr<CgroupRunner> r(new CgroupRunner(c));
    if (!r->setup(err)) return nullptr;
    return std::unique_ptr<Runner>(r.release());
  }
#endif
#ifdef __FreeBSD__
  if (c.kind == "jail") {
    std::unique_ptr<JailRunner> r(new JailRunner(c));
    if (!r->setup(err)) return nullptr;
    return std::unique_ptr<Runner>(r.release());
  }
#endif
  *err = "runner " + c.kind + " is not available on this platform";
  return nullptr;
}

}  // namespace farmd
