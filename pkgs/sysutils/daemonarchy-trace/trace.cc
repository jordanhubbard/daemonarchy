#include "trace.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __FreeBSD__
#include <sys/sysctl.h>
#endif

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

namespace dtrace {

int64_t now_us() {
  return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string json_string(const std::string &in) {
  std::string s = in.size() > 300 ? in.substr(0, 300) : in, o = "\"";
  for (unsigned char c : s) {
    if (c == '"') o += "\\\"";
    else if (c == '\\') o += "\\\\";
    else if (c < 0x20 || c == 0x7f) o += ' ';
    else if (c >= 0x80) o += '?';
    else o += (char)c;
  }
  return o + "\"";
}

bool valid_key(const std::string &k) {
  if (k.empty() || !(k[0] == '_' || (k[0] >= 'a' && k[0] <= 'z'))) return false;
  for (char c : k) if (!(c == '_' || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return false;
  return true;
}

bool valid_label(const std::string &l) {
  if (l.empty() || l.size() > 64 || !isalpha((unsigned char)l[0])) return false;
  for (unsigned char c : l) if (!(isalnum(c) || c == '_' || c == '.' || c == ':' || c == '-')) return false;
  return true;
}

std::string format_event(int64_t t_us, int64_t start_us, const std::string &event, const std::string &phase, const std::string &source, const Fields &fields) {
  std::string o = "{\"t_us\":" + std::to_string(t_us) + ",\"since_start_us\":" + std::to_string(t_us - start_us) + ",\"event\":" + json_string(event) +
                  ",\"phase\":" + json_string(phase);
  if (!source.empty()) o += ",\"source\":" + json_string(source);
  for (auto &f : fields) {
    if (!valid_key(f.key)) continue;
    o += ",\"" + f.key + "\":" + (f.is_raw ? f.str : f.is_string ? json_string(f.str) : std::to_string(f.num));
  }
  return o + "}";
}

// ------------------------------------------------------------------ Trace

namespace {
void append_line(const std::string &path, const std::string &line) {
  int fd = open(path.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0) return;
  std::string l = line + "\n";
  ssize_t ignored = write(fd, l.data(), l.size());   // one write: a line from the engine and one from the sampler never interleave
  (void)ignored;
  close(fd);
}
std::string uname_field(int which) {
  struct utsname u;
  if (uname(&u) != 0) return "unknown";
  return which == 0 ? u.release : u.machine;
}
}  // namespace

bool Trace::open(const std::string &path, bool append) {
  path_.clear();
  int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC | (append ? O_APPEND : O_TRUNC), 0600);
  if (fd < 0) return false;
  fchmod(fd, 0600);
  ::close(fd);
  path_ = path;
  start_us_ = now_us();
  phase_ = "none";
  ops_.clear();
  event("trace_start", {Field::s("schema", SCHEMA), Field::s("kernel", uname_field(0)), Field::s("arch", uname_field(1))});
  return true;
}

bool Trace::attach(const std::string &path, int64_t start_us) {
  if (access(path.c_str(), W_OK) != 0) return false;
  path_ = path;
  start_us_ = start_us ? start_us : now_us();
  return true;
}

Trace Trace::from_env() {
  Trace t;
  const char *f = getenv("DAEMONARCHY_TRACE_FILE"), *s = getenv("DAEMONARCHY_TRACE_START_US");
  if (!f || !*f) return t;
  t.path_ = f;
  t.start_us_ = s && *s ? atoll(s) : now_us();
  return t;
}

void Trace::event(const std::string &name, const Fields &fields, const std::string &source) {
  if (!enabled()) return;
  append_line(path_, format_event(now_us(), start_us_, name, phase_, source, fields));
}

void Trace::phase(const std::string &name) {
  int64_t now = now_us();
  if (phase_ != "none") event("phase_end", {Field::s("name", phase_), Field::i("dur_us", now - phase_us_)});
  phase_ = name;
  phase_us_ = now;
  event("phase_begin", {Field::s("name", name)});
}

void Trace::begin(const std::string &op) {
  ops_.emplace_back(op, now_us());
  event("op_begin", {Field::s("op", op)});
}

void Trace::end(const std::string &op, int status) {
  for (size_t i = ops_.size(); i-- > 0;) {
    if (ops_[i].first != op) continue;
    event("op_end", {Field::s("op", op), Field::i("status", status), Field::i("dur_us", now_us() - ops_[i].second)});
    ops_.erase(ops_.begin() + (long)i);
    return;
  }
}

void Trace::finish(int status) {
  if (!enabled()) return;
  int64_t now = now_us();
  if (phase_ != "none") {
    event("phase_end", {Field::s("name", phase_), Field::i("dur_us", now - phase_us_)});
    phase_ = "none";
  }
  event("exit", {Field::i("status", status), Field::i("dur_us", now - start_us_)});
}

// ------------------------------------------------------------------ Diagnostics

namespace {
bool is_dir(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
void mkdirs(const std::string &p, mode_t m) {
  std::string cur;
  std::istringstream in(p);
  std::string part;
  while (std::getline(in, part, '/')) {
    if (part.empty()) continue;
    cur += "/" + part;
    if (mkdir(cur.c_str(), m) != 0 && errno != EEXIST) return;
  }
}
std::string utc_now() {
  time_t t = time(nullptr);
  struct tm tm;
  gmtime_r(&t, &tm);
  char b[32];
  strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return b;
}
std::string capture(const char *cmd) {
  std::string out;
  if (FILE *p = popen(cmd, "r")) {
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof b, p)) > 0) out.append(b, n);
    pclose(p);
  }
  return out;
}
}  // namespace

void Diagnostics::write(const std::string &name, const std::string &value) const {
  if (dir_.empty()) return;
  std::string tmp = dir_ + "/." + name + ".tmp", dst = dir_ + "/" + name;
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (fd < 0) return;
  std::string v = value + "\n";
  bool ok = ::write(fd, v.data(), v.size()) == (ssize_t)v.size();
  close(fd);
  if (ok) rename(tmp.c_str(), dst.c_str());
  else unlink(tmp.c_str());
}

bool Diagnostics::begin(const std::string &target) {
  std::string t = target;
  while (t.size() > 1 && t.back() == '/') t.pop_back();
  if (!is_dir(t + "/var")) { dir_.clear(); return false; }   // not mounted yet: never create anything under a mount point
  dir_ = dir_for(t);
  mkdirs(dir_, 0700);
  if (!is_dir(dir_)) { dir_.clear(); return false; }
  unlink((dir_ + "/exit-code").c_str());
  unlink((dir_ + "/updated-utc").c_str());
  write("status", "in-progress");
  write("phase", "base");
  write("started-utc", utc_now());
  return true;
}

void Diagnostics::phase(const std::string &name, bool with_kernel_log) {
  if (dir_.empty() || !valid_label(name)) return;
  write("phase", name);
  if (with_kernel_log) write("kernel-" + name + ".log", capture("dmesg -a 2>&1"));
}

void Diagnostics::result(const std::string &status, int exit_code) {
  if (dir_.empty()) return;
  write("status", status);
  write("exit-code", std::to_string(exit_code));
  write("updated-utc", utc_now());
}

// ------------------------------------------------------------------ the sampler

namespace {
std::vector<std::string> words(const std::string &s) {
  std::vector<std::string> w;
  std::istringstream in(s);
  std::string x;
  while (in >> x) w.push_back(x);
  return w;
}
bool all_digits(const std::string &s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return isdigit(c); }); }
bool valid_name(const std::string &s) {
  if (s.empty() || s.size() > 32 || !isalpha((unsigned char)s[0])) return false;
  for (unsigned char c : s) if (!(isalnum(c) || c == '_' || c == '.' || c == ':' || c == '-')) return false;
  return true;
}
}  // namespace

std::vector<NetRow> parse_netstat(const std::string &text) {
  std::vector<NetRow> rows;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    auto f = words(line);
    if (f.size() < 11 || line.find("<Link#") == std::string::npos) continue;
    std::string name = f[0];
    while (!name.empty() && name.back() == '*') name.pop_back();
    if (name.rfind("lo", 0) == 0 || !valid_name(name)) continue;
    bool ok = true;
    for (size_t i = f.size() - 8; i < f.size(); i++) ok = ok && all_digits(f[i]);
    if (!ok) continue;
    auto c = [&](size_t i) { return (int64_t)atoll(f[f.size() - 8 + i].c_str()); };
    NetRow r;
    r.name = name;
    r.ipkts = c(0); r.ierrs = c(1); r.ibytes = c(3); r.opkts = c(4); r.oerrs = c(5); r.obytes = c(6);
    rows.push_back(r);
  }
  return rows;
}

std::vector<DiskRow> parse_iostat(const std::string &text) {
  std::vector<DiskRow> rows;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    auto f = words(line);
    if (f.size() != 8 || !valid_name(f[0]) || f[0].rfind("pass", 0) == 0 || f[0].rfind("device", 0) == 0) continue;
    double v[7];
    bool ok = true;
    for (int i = 0; i < 7; i++) {
      char *end = nullptr;
      v[i] = strtod(f[(size_t)i + 1].c_str(), &end);
      ok = ok && end && *end == 0;
    }
    if (!ok) continue;
    DiskRow r;
    r.name = f[0];
    r.reads = (int64_t)v[0]; r.writes = (int64_t)v[1]; r.read_kib = (int64_t)v[2]; r.write_kib = (int64_t)v[3]; r.qlen = (int64_t)v[4];
    r.svc_s = std::round(v[5] * 1000) / 1000; r.busy_s = std::round(v[6] * 1000) / 1000;
    rows.push_back(r);
  }
  return rows;
}

bool parse_devd(const std::string &raw, Fields &out) {
  std::string line = raw;
  while (!line.empty() && isspace((unsigned char)line.back())) line.pop_back();
  size_t b = 0;
  while (b < line.size() && isspace((unsigned char)line[b])) b++;
  line = line.substr(b);
  out.clear();
  if (line.empty()) return false;
  if (line[0] == '+' || line[0] == '-') {
    std::string dev = line.substr(1, line.find(' ') == std::string::npos ? std::string::npos : line.find(' ') - 1);
    if (!valid_name(dev)) return false;
    out = {Field::s("kind", line[0] == '+' ? "attach" : "detach"), Field::s("device", dev)};
    return true;
  }
  if (line[0] != '!') return false;
  Fields f{Field::s("kind", "notify")};
  for (auto &item : words(line.substr(1))) {
    size_t eq = item.find('=');
    if (eq == std::string::npos) continue;
    std::string k = item.substr(0, eq), v = item.substr(eq + 1);
    if (k != "system" && k != "subsystem" && k != "type" && k != "cdev") continue;
    bool ok = !v.empty() && v.size() <= 48;
    for (unsigned char c : v) ok = ok && (isalnum(c) || c == '_' || c == '.' || c == ':' || c == '-');
    if (ok) f.push_back(Field::s(k, v));
  }
  if (f.size() < 2) return false;
  out = f;
  return true;
}

std::vector<std::pair<std::string, double>> cpu_percent(const std::vector<int64_t> &before, const std::vector<int64_t> &after) {
  static const char *names[5] = {"user", "nice", "system", "interrupt", "idle"};
  std::vector<std::pair<std::string, double>> o;
  if (before.size() != 5 || after.size() != 5) return o;
  int64_t d[5], total = 0;
  for (int i = 0; i < 5; i++) { d[i] = after[(size_t)i] - before[(size_t)i]; total += d[i]; }
  if (total == 0) total = 1;
  for (int i = 0; i < 5; i++) o.emplace_back(names[i], std::round(1000.0 * (double)d[i] / (double)total) / 10.0);
  return o;
}

namespace {
volatile sig_atomic_t g_stop = 0;
void on_term(int) { g_stop = 1; }

std::vector<int64_t> cp_time() {
#ifdef __FreeBSD__
  long c[5];
  size_t n = sizeof c;
  if (sysctlbyname("kern.cp_time", c, &n, nullptr, 0) == 0 && n == sizeof c) return {c[0], c[1], c[2], c[3], c[4]};
  return {};
#else
  std::ifstream f("/proc/stat");
  std::string cpu;
  int64_t u = 0, n = 0, s = 0, i = 0, w = 0, irq = 0, sirq = 0;
  if (!(f >> cpu >> u >> n >> s >> i >> w >> irq >> sirq)) return {};
  return {u, n, s, irq + sirq, i + w};
#endif
}

int64_t free_mib() {
#ifdef __FreeBSD__
  unsigned int pages = 0;
  size_t n = sizeof pages;
  if (sysctlbyname("vm.stats.vm.v_free_count", &pages, &n, nullptr, 0) != 0) return 0;
  return (int64_t)pages * (int64_t)sysconf(_SC_PAGESIZE) / (1 << 20);
#else
  return (int64_t)sysconf(_SC_AVPHYS_PAGES) * (int64_t)sysconf(_SC_PAGESIZE) / (1 << 20);
#endif
}

template <class Row, class Keys>
void diff_rows(Trace &tr, const char *event, const std::map<std::string, Row> &now, std::map<std::string, Row> &last, int64_t elapsed, const Keys &keys) {
  for (auto &kv : now) {
    auto it = last.find(kv.first);
    if (it == last.end()) continue;
    Fields f{Field::s("name", kv.first), Field::i("interval_us", elapsed)};
    bool moved = false;
    for (auto &k : keys) {
      int64_t cur = k.get(kv.second), d = cur - k.get(it->second);
      f.push_back(Field::i(k.name, cur));
      f.push_back(Field::i(std::string("d_") + k.name, d));
      if (d) moved = true;
    }
    if (moved) tr.event(event, f, "install-trace-sampler");
  }
  last = now;
}
template <class Row> struct Key { const char *name; int64_t (*get)(const Row &); };

int open_devd() {
  int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
  if (fd < 0) return -1;
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  strncpy(a.sun_path, "/var/run/devd.seqpacket.pipe", sizeof a.sun_path - 1);
  if (connect(fd, (sockaddr *)&a, sizeof a) != 0) { close(fd); return -1; }
  return fd;
}
}  // namespace

int run_sampler(const std::string &path, int64_t start_us, double interval_s) {
  Trace tr;
  if (!tr.attach(path, start_us)) return 1;
  struct sigaction sa{};
  sa.sa_handler = on_term;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGTERM, &sa, nullptr);
  sigaction(SIGINT, &sa, nullptr);
  if (interval_s < 0.1) interval_s = 0.1;
  int devd = open_devd();
  std::map<std::string, NetRow> nets_last;
  std::map<std::string, DiskRow> disks_last;
  auto net_now = [] { std::map<std::string, NetRow> m; for (auto &r : parse_netstat(capture("netstat -ibn 2>/dev/null"))) m[r.name] = r; return m; };
  auto disk_now = [] { std::map<std::string, DiskRow> m; for (auto &r : parse_iostat(capture("iostat -x -I -d 2>/dev/null"))) m[r.name] = r; return m; };
  nets_last = net_now();
  disks_last = disk_now();
  std::vector<int64_t> cpu_before = cp_time();
  int64_t last_us = now_us(), next_us = last_us + (int64_t)(interval_s * 1e6);
  const Key<NetRow> nk[] = {{"ibytes", [](const NetRow &r) { return r.ibytes; }}, {"obytes", [](const NetRow &r) { return r.obytes; }},
                            {"ipkts", [](const NetRow &r) { return r.ipkts; }},   {"opkts", [](const NetRow &r) { return r.opkts; }},
                            {"ierrs", [](const NetRow &r) { return r.ierrs; }},   {"oerrs", [](const NetRow &r) { return r.oerrs; }}};
  const Key<DiskRow> dk[] = {{"reads", [](const DiskRow &r) { return r.reads; }}, {"writes", [](const DiskRow &r) { return r.writes; }},
                             {"read_kib", [](const DiskRow &r) { return r.read_kib; }}, {"write_kib", [](const DiskRow &r) { return r.write_kib; }}};
  while (!g_stop) {
    int64_t wait_ms = std::max<int64_t>(0, (next_us - now_us()) / 1000);
    pollfd p{devd, POLLIN, 0};
    int r = poll(&p, devd >= 0 ? 1 : 0, (int)std::min<int64_t>(wait_ms, 1000));
    if (g_stop) break;
    if (r > 0 && (p.revents & (POLLIN | POLLHUP))) {
      char buf[8192];
      ssize_t n = recv(devd, buf, sizeof buf - 1, 0);
      if (n <= 0) { close(devd); devd = -1; }
      else {
        buf[n] = 0;
        std::istringstream in(buf);
        std::string line;
        while (std::getline(in, line)) { Fields f; if (parse_devd(line, f)) tr.event("device_event", f, "install-trace-sampler"); }
      }
    }
    int64_t now = now_us();
    if (now < next_us) continue;
    int64_t elapsed = now - last_us;
    diff_rows(tr, "net_sample", net_now(), nets_last, elapsed, nk);
    diff_rows(tr, "disk_sample", disk_now(), disks_last, elapsed, dk);
    std::vector<int64_t> after = cp_time();
    auto pc = cpu_percent(cpu_before, after);
    if (!pc.empty()) {
      double load[1] = {0};
      if (getloadavg(load, 1) < 1) load[0] = 0;
      Fields f{Field::i("interval_us", elapsed), Field::i("free_mib", free_mib())};
      f.push_back(Field::d("load1", load[0]));
      for (auto &kv : pc) f.push_back(Field::d(kv.first, kv.second));
      tr.event("cpu_sample", f, "install-trace-sampler");
    }
    cpu_before = after;
    last_us = now;
    next_us = now + (int64_t)(interval_s * 1e6);
  }
  if (devd >= 0) close(devd);
  return 0;
}

int run_probe(const std::string &path, int64_t start_us, const std::vector<std::string> &hosts) {
  Trace tr;
  if (!tr.attach(path, start_us)) return 1;
  for (auto &host : hosts) {
    bool ok = !host.empty() && host.size() <= 253;
    for (unsigned char c : host) ok = ok && (isalnum(c) || c == '.' || c == '-');
    if (!ok) continue;
    Fields f{Field::s("host", host)};
    int64_t t0 = now_us();
    addrinfo hints{}, *res = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), "443", &hints, &res) != 0 || !res) { f.push_back(Field::s("error", "dns")); tr.event("net_probe", f, "install-trace-sampler"); continue; }
    int64_t t1 = now_us();
    f.push_back(Field::i("dns_us", t1 - t0));
    int fd = socket(res->ai_family, res->ai_socktype | SOCK_CLOEXEC, res->ai_protocol);
    bool up = false;
    if (fd >= 0) {
      fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
      int c = connect(fd, res->ai_addr, res->ai_addrlen);
      if (c == 0) up = true;
      else if (errno == EINPROGRESS) {
        pollfd p{fd, POLLOUT, 0};
        int e = 0;
        socklen_t l = sizeof e;
        if (poll(&p, 1, 8000) > 0 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &l) == 0 && e == 0) up = true;
      }
      close(fd);
    }
    freeaddrinfo(res);
    if (up) f.push_back(Field::i("connect_us", now_us() - t1));
    else f.push_back(Field::s("error", "connect"));
    tr.event("net_probe", f, "install-trace-sampler");
  }
  return 0;
}

int start_sampler_child(const std::string &path, int64_t start_us) {
  const char *e = getenv("DAEMONARCHY_TRACE_BIN");
  std::string bin = e && *e ? e : "/usr/sbin/daemonarchy-trace";
  if (access(bin.c_str(), X_OK) != 0) return 0;
  pid_t pid = fork();
  if (pid < 0) return 0;
  if (pid == 0) {
    setenv("DAEMONARCHY_TRACE_START_US", std::to_string(start_us).c_str(), 1);
    int nul = open("/dev/null", O_RDWR);
    if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
    execl(bin.c_str(), bin.c_str(), "run", (char *)nullptr);
    _exit(127);
  }
  return (int)pid;
}

void stop_child(int pid) {
  if (pid <= 0) return;
  kill(pid, SIGTERM);
  for (int i = 0; i < 30; i++) {
    int st;
    if (waitpid(pid, &st, WNOHANG) == pid) return;
    usleep(100000);
  }
  kill(pid, SIGKILL);
  waitpid(pid, nullptr, 0);
}

}  // namespace dtrace
