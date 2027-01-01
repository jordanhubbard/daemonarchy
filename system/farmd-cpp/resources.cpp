// SPDX-License-Identifier: BSD-2-Clause
#include "resources.hpp"

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#ifdef __FreeBSD__
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/devicestat.h>
#endif

namespace farmd {
namespace {
double mono() { using namespace std::chrono; return duration<double>(steady_clock::now().time_since_epoch()).count(); }

#ifdef __FreeBSD__
template <typename T> bool sysctl_get(const char* name, T* v) {
  size_t len = sizeof(T);
  return sysctlbyname(name, v, &len, nullptr, 0) == 0 && len == sizeof(T);
}
#endif
}  // namespace

bool cpu_times(unsigned long long* busy, unsigned long long* total) {
#ifdef __linux__
  std::ifstream f("/proc/stat");
  std::string cpu;
  unsigned long long v[8] = {0};
  unsigned long long idle2 = 0;
  if (!(f >> cpu)) return false;
  for (int i = 0; i < 8; ++i) f >> v[i];
  idle2 = v[3] + v[4];
  unsigned long long sum = 0;
  for (int i = 0; i < 8; ++i) sum += v[i];
  *total = sum; *busy = sum - idle2;
  return true;
#elif defined(__FreeBSD__)
  long cp[5];
  size_t len = sizeof cp;
  if (sysctlbyname("kern.cp_time", cp, &len, nullptr, 0) != 0) return false;
  unsigned long long sum = 0;
  for (long x : cp) sum += static_cast<unsigned long long>(x);
  *total = sum; *busy = sum - static_cast<unsigned long long>(cp[4]);  // user nice sys intr idle
  return true;
#else
  (void)busy; (void)total;
  return false;
#endif
}

bool mem_info(long long* total, long long* avail) {
#ifdef __linux__
  std::ifstream f("/proc/meminfo");
  std::string k, unit;
  long long v, mt = 0, ma = -1, mf = 0;
  while (f >> k >> v) {
    f >> unit;
    if (k == "MemTotal:") mt = v * 1024;
    else if (k == "MemAvailable:") ma = v * 1024;
    else if (k == "MemFree:") mf = v * 1024;
  }
  if (!mt) return false;
  *total = mt; *avail = ma >= 0 ? ma : mf;
  return true;
#elif defined(__FreeBSD__)
  unsigned long phys = 0;
  unsigned int page = 4096, fr = 0, inact = 0, laundry = 0;
  if (!sysctl_get("hw.physmem", &phys)) return false;
  sysctl_get("hw.pagesize", &page);
  sysctl_get("vm.stats.vm.v_free_count", &fr);
  sysctl_get("vm.stats.vm.v_inactive_count", &inact);
  sysctl_get("vm.stats.vm.v_laundry_count", &laundry);
  long long a = static_cast<long long>(fr + inact + laundry) * page;
  unsigned long long arc = 0, arc_min = 0;  // wired, but given back under pressure: count what is above its floor
  if (sysctl_get("kstat.zfs.misc.arcstats.size", &arc) && sysctl_get("kstat.zfs.misc.arcstats.c_min", &arc_min) && arc > arc_min)
    a += static_cast<long long>(arc - arc_min);
  *total = static_cast<long long>(phys); *avail = std::min<long long>(a, *total);
  return true;
#else
  (void)total; (void)avail;
  return false;
#endif
}

// Bytes the host's disks have read and written since boot: FreeBSD's kernel device statistics (the first long is a generation count, then one
// struct devstat per device), Linux's /proc/diskstats (512-byte sectors, whole disks only).  False when the host offers neither.
bool disk_io(long long* read_bytes, long long* write_bytes) {
  *read_bytes = *write_bytes = 0;
#ifdef __FreeBSD__
  size_t n = 0;
  if (sysctlbyname("kern.devstat.all", nullptr, &n, nullptr, 0) != 0 || n < sizeof(long)) return false;
  std::string buf(n + 4096, '\0');
  n = buf.size();
  if (sysctlbyname("kern.devstat.all", &buf[0], &n, nullptr, 0) != 0 || n < sizeof(long)) return false;
  const size_t cnt = (n - sizeof(long)) / sizeof(struct devstat);
  const struct devstat* d = reinterpret_cast<const struct devstat*>(buf.data() + sizeof(long));
  for (size_t i = 0; i < cnt; ++i) {
    if ((d[i].device_type & DEVSTAT_TYPE_MASK) != DEVSTAT_TYPE_DIRECT) continue;
    *read_bytes += static_cast<long long>(d[i].bytes[DEVSTAT_READ]);
    *write_bytes += static_cast<long long>(d[i].bytes[DEVSTAT_WRITE]);
  }
  return true;
#elif defined(__linux__)
  std::ifstream f("/proc/diskstats");
  if (!f) return false;
  static const std::regex whole("^(sd[a-z]+|vd[a-z]+|nvme[0-9]+n[0-9]+|mmcblk[0-9]+)$");
  std::string line;
  while (std::getline(f, line)) {
    std::istringstream ss(line);
    long maj, mnr; std::string name; long long rd_ios, rd_merge, rd_sec, rd_ms, wr_ios, wr_merge, wr_sec;
    if (!(ss >> maj >> mnr >> name >> rd_ios >> rd_merge >> rd_sec >> rd_ms >> wr_ios >> wr_merge >> wr_sec)) continue;
    if (!std::regex_match(name, whole)) continue;
    *read_bytes += rd_sec * 512;
    *write_bytes += wr_sec * 512;
  }
  return true;
#else
  return false;
#endif
}

// Cumulative seconds each disk has had I/O in flight: FreeBSD devstat busy_time, Linux /proc/diskstats io_ticks (ms).  The caller turns two samples into
// a busy fraction per disk; the busiest disk is the pressure.  False when the host offers neither.
bool disk_busy(std::vector<double>* busy_seconds) {
  busy_seconds->clear();
#ifdef __FreeBSD__
  size_t n = 0;
  if (sysctlbyname("kern.devstat.all", nullptr, &n, nullptr, 0) != 0 || n < sizeof(long)) return false;
  std::string buf(n + 4096, '\0');
  n = buf.size();
  if (sysctlbyname("kern.devstat.all", &buf[0], &n, nullptr, 0) != 0 || n < sizeof(long)) return false;
  const size_t cnt = (n - sizeof(long)) / sizeof(struct devstat);
  const struct devstat* d = reinterpret_cast<const struct devstat*>(buf.data() + sizeof(long));
  for (size_t i = 0; i < cnt; ++i) {
    if ((d[i].device_type & DEVSTAT_TYPE_MASK) != DEVSTAT_TYPE_DIRECT) continue;
    busy_seconds->push_back(static_cast<double>(d[i].busy_time.sec) + static_cast<double>(d[i].busy_time.frac) / 18446744073709551616.0);
  }
  return true;
#elif defined(__linux__)
  std::ifstream f("/proc/diskstats");
  if (!f) return false;
  static const std::regex whole("^(sd[a-z]+|vd[a-z]+|nvme[0-9]+n[0-9]+|mmcblk[0-9]+)$");
  std::string line;
  while (std::getline(f, line)) {
    std::istringstream ss(line);
    long maj, mnr; std::string name; long long v[11] = {0};
    if (!(ss >> maj >> mnr >> name)) continue;
    for (int i = 0; i < 11; ++i) ss >> v[i];
    if (!std::regex_match(name, whole)) continue;
    busy_seconds->push_back(static_cast<double>(v[9]) / 1000.0);   // io_ticks: ms the disk had I/O in flight
  }
  return true;
#else
  return false;
#endif
}

bool disk_info(const std::string& path, long long* total, long long* avail) {
  struct statvfs s;
  if (statvfs(path.c_str(), &s) != 0) return false;
  *total = static_cast<long long>(s.f_blocks) * s.f_frsize;
  *avail = static_cast<long long>(s.f_bavail) * s.f_frsize;
  return true;
}

namespace {
std::mutex g_walk_mu;
std::function<void(const std::string&)> g_walk_hook;
}  // namespace

void set_walk_hook(std::function<void(const std::string&)> hook) {
  std::lock_guard<std::mutex> g(g_walk_mu);
  g_walk_hook = std::move(hook);
}

long long tree_size(const std::string& path) {
  long long total = 0;
  std::vector<std::string> stack{path};
  while (!stack.empty()) {
    std::string p = stack.back();
    stack.pop_back();
    std::function<void(const std::string&)> hook;
    { std::lock_guard<std::mutex> g(g_walk_mu); hook = g_walk_hook; }
    if (hook) hook(p);
    DIR* d = opendir(p.c_str());
    if (!d) continue;
    while (struct dirent* e = readdir(d)) {
      if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
      std::string c = p + "/" + e->d_name;
      struct stat st;
      if (lstat(c.c_str(), &st) != 0) continue;
      if (S_ISDIR(st.st_mode)) stack.push_back(c);
      else total += st.st_size;
    }
    closedir(d);
  }
  return total;
}

long long group_rss(int pgid) {
  long long bytes = 0;
#ifdef __linux__
  long page = sysconf(_SC_PAGESIZE);
  DIR* d = opendir("/proc");
  if (!d) return 0;
  while (struct dirent* e = readdir(d)) {
    if (!isdigit(static_cast<unsigned char>(e->d_name[0]))) continue;
    std::ifstream f(std::string("/proc/") + e->d_name + "/stat");
    std::string line;
    if (!std::getline(f, line)) continue;
    size_t rp = line.rfind(')');  // comm may contain spaces and parentheses
    if (rp == std::string::npos) continue;
    std::istringstream is(line.substr(rp + 2));
    std::string state;
    long ppid, pgrp, session, tty, tpgid;
    unsigned long flags, minflt, cminflt, majflt, cmajflt, utime, stime, cutime, cstime, prio, nice, nthr, itreal, start, vsize;
    long rss;
    is >> state >> ppid >> pgrp >> session >> tty >> tpgid >> flags >> minflt >> cminflt >> majflt >> cmajflt >> utime >> stime >> cutime >>
        cstime >> prio >> nice >> nthr >> itreal >> start >> vsize >> rss;
    if (pgrp == pgid) bytes += rss * page;
  }
  closedir(d);
#elif defined(__FreeBSD__)
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PGRP, pgid};
  size_t len = 0;
  if (sysctl(mib, 4, nullptr, &len, nullptr, 0) != 0 || !len) return 0;
  std::vector<char> buf(len * 2);
  len = buf.size();
  if (sysctl(mib, 4, buf.data(), &len, nullptr, 0) != 0) return 0;
  for (size_t off = 0; off + sizeof(struct kinfo_proc) <= len; off += sizeof(struct kinfo_proc)) {
    auto* kp = reinterpret_cast<struct kinfo_proc*>(buf.data() + off);
    bytes += static_cast<long long>(kp->ki_rssize) * getpagesize();
  }
#else
  (void)pgid;
#endif
  return bytes;
}

std::vector<TaskProc> task_procs(int pgid, const std::vector<std::string>& markers) {
  struct P { int pid, ppid, pgrp; long long cpu_ms; bool match; };
  std::vector<P> all;
  auto names = [&](const std::string& args) {
    for (const auto& m : markers) if (args.find(m) != std::string::npos) return true;
    return false;
  };
#ifdef __linux__
  const long hz = sysconf(_SC_CLK_TCK) > 0 ? sysconf(_SC_CLK_TCK) : 100;
  DIR* d = opendir("/proc");
  if (!d) return {};
  while (struct dirent* e = readdir(d)) {
    if (!isdigit(static_cast<unsigned char>(e->d_name[0]))) continue;
    std::ifstream f(std::string("/proc/") + e->d_name + "/stat");
    std::string line;
    if (!std::getline(f, line)) continue;
    size_t rp = line.rfind(')');
    if (rp == std::string::npos) continue;
    std::istringstream is(line.substr(rp + 2));
    std::string state;
    long ppid, pgrp, session, tty, tpgid;
    unsigned long flags, minflt, cminflt, majflt, cmajflt, utime, stime;
    long cutime, cstime;
    is >> state >> ppid >> pgrp >> session >> tty >> tpgid >> flags >> minflt >> cminflt >> majflt >> cmajflt >> utime >> stime >> cutime >> cstime;
    P p{atoi(e->d_name), static_cast<int>(ppid), static_cast<int>(pgrp), static_cast<long long>((utime + stime + static_cast<unsigned long>(cutime + cstime)) * 1000 / static_cast<unsigned long>(hz)), false};
    if (!markers.empty()) {
      std::ifstream c(std::string("/proc/") + e->d_name + "/cmdline", std::ios::binary);
      std::string args((std::istreambuf_iterator<char>(c)), std::istreambuf_iterator<char>());
      p.match = names(args);
    }
    all.push_back(p);
  }
  closedir(d);
#elif defined(__FreeBSD__)
  int mib[3] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC};
  size_t len = 0;
  if (sysctl(mib, 3, nullptr, &len, nullptr, 0) != 0 || !len) return {};
  std::vector<char> buf(len * 2);
  len = buf.size();
  if (sysctl(mib, 3, buf.data(), &len, nullptr, 0) != 0) return {};
  for (size_t off = 0; off + sizeof(struct kinfo_proc) <= len; off += sizeof(struct kinfo_proc)) {
    auto* kp = reinterpret_cast<struct kinfo_proc*>(buf.data() + off);
    P p{kp->ki_pid, kp->ki_ppid, kp->ki_pgid,
        static_cast<long long>(kp->ki_runtime / 1000) + static_cast<long long>(kp->ki_childtime.tv_sec) * 1000 + kp->ki_childtime.tv_usec / 1000, false};
    if (!markers.empty()) {
      int am[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ARGS, kp->ki_pid};
      std::vector<char> args(65536);
      size_t al = args.size();
      if (sysctl(am, 4, args.data(), &al, nullptr, 0) == 0 && al) p.match = names(std::string(args.data(), al));
    }
    all.push_back(p);
  }
#endif
  std::vector<TaskProc> out;
  std::set<int> in;
  const int self = getpid();
  for (const auto& p : all)
    if (p.pid > 1 && p.pid != self && (p.pgrp == pgid || p.match)) { in.insert(p.pid); out.push_back({p.pid, p.cpu_ms, p.pgrp == pgid}); }
  for (bool grew = true; grew;) {
    grew = false;
    for (const auto& p : all)
      if (p.pid > 1 && p.pid != self && !in.count(p.pid) && in.count(p.ppid)) { in.insert(p.pid); out.push_back({p.pid, p.cpu_ms, p.pgrp == pgid}); grew = true; }
  }
  return out;
}

bool proc_alive(int pid) {
  if (kill(pid, 0) != 0 && errno != EPERM) return false;
#ifdef __linux__
  std::ifstream f("/proc/" + std::to_string(pid) + "/stat");
  std::string line;
  if (!std::getline(f, line)) return false;
  size_t rp = line.rfind(')');
  return rp != std::string::npos && rp + 2 < line.size() && line[rp + 2] != 'Z';
#elif defined(__FreeBSD__)
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
  struct kinfo_proc kp;
  size_t len = sizeof kp;
  if (sysctl(mib, 4, &kp, &len, nullptr, 0) != 0 || len != sizeof kp) return false;
  return kp.ki_stat != SZOMB;
#else
  return true;
#endif
}

std::string proc_start(int pid) {
#ifdef __linux__
  std::ifstream f("/proc/" + std::to_string(pid) + "/stat");
  std::string line;
  if (!std::getline(f, line)) return "";
  size_t rp = line.rfind(')');
  if (rp == std::string::npos) return "";
  std::istringstream is(line.substr(rp + 2));
  std::string tok;
  for (int i = 0; i < 20; ++i) is >> tok;  // fields 3..22; field 22 is starttime
  return tok;
#elif defined(__FreeBSD__)
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
  struct kinfo_proc kp;
  size_t len = sizeof kp;
  if (sysctl(mib, 4, &kp, &len, nullptr, 0) != 0 || len != sizeof kp || kp.ki_pid != pid) return "";
  struct timeval bt;
  size_t bl = sizeof bt;
  if (sysctlbyname("kern.boottime", &bt, &bl, nullptr, 0) != 0) return std::to_string(kp.ki_start.tv_sec) + "." + std::to_string(kp.ki_start.tv_usec);
  // ki_start is boot time plus the start offset, so the difference is the offset: it survives a step of the wall clock
  long long us = (static_cast<long long>(kp.ki_start.tv_sec) - bt.tv_sec) * 1000000LL + (static_cast<long long>(kp.ki_start.tv_usec) - bt.tv_usec);
  return "b" + std::to_string(us);
#else
  (void)pid;
  return "";
#endif
}

bool proc_start_matches(int pid, const std::string& recorded) {
  if (recorded.empty()) return false;
  std::string now = proc_start(pid);
  if (now.empty()) return false;
  if (now == recorded) return true;
#ifdef __FreeBSD__
  if (recorded.find('.') != std::string::npos) {   // recorded by a farmd before the boot-relative form: compare the wall-clock start it used
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
    struct kinfo_proc kp;
    size_t len = sizeof kp;
    if (sysctl(mib, 4, &kp, &len, nullptr, 0) == 0 && len == sizeof kp && kp.ki_pid == pid)
      return recorded == std::to_string(kp.ki_start.tv_sec) + "." + std::to_string(kp.ki_start.tv_usec);
  }
#endif
  return false;
}

Resources::Resources(std::string work_root, std::vector<std::string> metrics) : root_(std::move(work_root)), metrics_(std::move(metrics)) {
  cpu_times(&prev_busy_, &prev_total_);
  prev_t_ = mono();
  sample();
}

HostTotals Resources::totals() {
  HostTotals t;
  long long a;
  t.cpus = std::max<long>(1, sysconf(_SC_NPROCESSORS_ONLN));
  mem_info(&t.mem_total, &a);
  disk_info(root_, &t.disk_total, &t.disk_free);
  return t;
}

Util Resources::sample() {
  std::lock_guard<std::mutex> g(mu_);
  unsigned long long busy, total;
  double now = mono();
  if (!cpu_times(&busy, &total)) {
    double la[1];
    cpu_ = getloadavg(la, 1) == 1 ? std::min(1.0, la[0] / std::max<long>(1, sysconf(_SC_NPROCESSORS_ONLN))) : 0;
  } else if (now - prev_t_ >= 1.0 && total > prev_total_) {  // a window of at least a second, so a short tick does not read noise
    cpu_ = static_cast<double>(busy - prev_busy_) / static_cast<double>(total - prev_total_);
    prev_busy_ = busy; prev_total_ = total; prev_t_ = now;
  }
  Util u;
  long long mt = 0, ma = 0, dt = 0, df = 0;
  u.cpu = std::clamp(cpu_, 0.0, 1.0);
  if (mem_info(&mt, &ma) && mt) u.mem = std::clamp(1.0 - static_cast<double>(ma) / static_cast<double>(mt), 0.0, 1.0);
  if (disk_info(root_, &dt, &df) && dt) u.disk = std::clamp(1.0 - static_cast<double>(df) / static_cast<double>(dt), 0.0, 1.0);
  {  // disk I/O pressure: the fraction of the last window the busiest disk had I/O in flight
    std::vector<double> busy;
    if (disk_busy(&busy)) {
      if (prev_busy_s_.size() == busy.size() && now - prev_io_t_ >= 1.0) {
        double worst = 0;
        for (size_t i = 0; i < busy.size(); ++i) worst = std::max(worst, (busy[i] - prev_busy_s_[i]) / (now - prev_io_t_));
        io_ = std::clamp(worst, 0.0, 1.0);
        prev_busy_s_ = busy; prev_io_t_ = now;
      } else if (prev_busy_s_.size() != busy.size()) {
        prev_busy_s_ = busy; prev_io_t_ = now;
      }
    }
    u.io = io_;
  }
  double la[1], load = 0;
  if (getloadavg(la, 1) == 1) load = std::max(0.0, la[0] / std::max<long>(1, sysconf(_SC_NPROCESSORS_ONLN)));
  last_ = observe_locked(u, load, clock_ ? clock_() : now);
  return last_;
}

void Resources::set_windows(double w1m, double w5m, double reject) {
  std::lock_guard<std::mutex> g(mu_);
  w1_ = w1m > 0 ? w1m : 60; w5_ = w5m > 0 ? w5m : 300; wrej_ = reject > 0 ? reject : 60;
  win_.set_keep(std::max(w1_, std::max(w5_, wrej_)));
}

Util Resources::observe(Util raw, double load, double now) {
  std::lock_guard<std::mutex> g(mu_);
  last_ = observe_locked(raw, load, now);
  return last_;
}

Util Resources::observe_locked(Util u, double load, double now) {
  u.max = 0;
  for (const auto& m : metrics_) u.max = std::max(u.max, m == "cpu" ? u.cpu : m == "mem" ? u.mem : m == "io" ? u.io : u.disk);
  u.load = load;
  if (now - last_add_ >= 0.25 || win_.empty()) { win_.add(now, u, load); last_add_ = now; }
  u.has_means = true;
  u.window_1m = w1_; u.window_5m = w5_; u.reject_window = wrej_;
  u.mean_1m = win_.mean(now, w1_, metrics_);
  u.mean_5m = win_.mean(now, w5_, metrics_);
  UtilMean r = win_.mean(now, wrej_, metrics_);
  u.gate = 0;   // admission: the oscillating signals by their mean, memory and disk space as they are (they do not oscillate; exhausting them refuses at once)
  for (const auto& m : metrics_) u.gate = std::max(u.gate, m == "cpu" ? r.cpu : m == "io" ? r.io : m == "mem" ? u.mem : u.disk);
  return u;
}

Util Resources::utilization() { std::lock_guard<std::mutex> g(mu_); return last_; }

}  // namespace farmd
