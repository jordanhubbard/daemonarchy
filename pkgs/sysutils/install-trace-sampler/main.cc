// install-trace-sampler run [INTERVAL_SECONDS]   until SIGTERM; default 1 second
// install-trace-sampler probe HOST...            time DNS, connect, TLS and first byte
// Appends JSON lines to the file named by DAEMONARCHY_TRACE_FILE (docs/install-trace.md); without it nothing is written.
#include <netdb.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "sampler.h"

using namespace sampler;

static std::atomic<bool> g_stop{false};

static std::string run_text(const std::string &cmd) {
  std::string out;
  if (FILE *p = popen((cmd + " 2>/dev/null").c_str(), "r")) {
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.append(buf, n);
    pclose(p);
  }
  return out;
}

static std::vector<std::string> sysctl(const std::string &name) {
  std::vector<std::string> out;
  std::string t = run_text("sysctl -n " + name), w;
  for (char c : t) {
    if (c == ' ' || c == '\n' || c == '\t') {
      if (!w.empty()) out.push_back(w);
      w.clear();
    } else {
      w += c;
    }
  }
  if (!w.empty()) out.push_back(w);
  return out;
}

static std::vector<int64_t> cp_time() {
  std::vector<int64_t> v;
  for (const auto &s : sysctl("kern.cp_time")) v.push_back(std::atoll(s.c_str()));
  return v;
}

static void sleep_interval(double seconds) {
  for (double left = seconds; left > 0 && !g_stop; left -= 0.05) usleep(50000);
}

static void sample_loop(Trace &trace, double interval) {
  Table nets, disks;
  auto cpu_before = cp_time();
  auto ps = sysctl("hw.pagesize");
  int64_t page = ps.empty() ? 4096 : std::atoll(ps[0].c_str());
  int64_t last_us = trace.now();
  const std::vector<std::string> nk = {"ibytes", "obytes", "ipkts", "opkts", "ierrs", "oerrs"};
  const std::vector<std::string> dk = {"reads", "writes", "read_kib", "write_kib"};
  while (true) {
    sleep_interval(interval);
    if (g_stop) return;
    int64_t now = trace.now();
    Table n = parse_netstat(run_text("netstat -ibn"));
    nets = nets.empty() ? n : diff_rows(trace, "net_sample", n, nets, last_us, nk);
    Table d = parse_iostat(run_text("iostat -x -I -d"));
    disks = disks.empty() ? d : diff_rows(trace, "disk_sample", d, disks, last_us, dk);
    auto cpu_after = cp_time();
    if (cpu_before.size() == 5 && cpu_after.size() == 5) {
      auto fr = sysctl("vm.stats.vm.v_free_count");
      int64_t free_pages = fr.empty() ? 0 : std::atoll(fr[0].c_str());
      std::string load1 = "0";
      for (const auto &x : sysctl("vm.loadavg")) {
        size_t dot = x.find('.');
        if (dot != std::string::npos && dot > 0 && dot + 1 < x.size() &&
            x.find_first_not_of("0123456789", dot + 1) == std::string::npos &&
            x.find_first_not_of("0123456789") == dot) {
          load1 = x;
          break;
        }
      }
      std::vector<Field> f = {{"interval_us", jint(now - last_us)}, {"free_mib", jint(free_pages * page / (1 << 20))},
                              {"load1", load1}};
      for (const auto &p : cpu_percent(cpu_before, cpu_after)) f.push_back({p.first, jreal(p.second, 1)});
      trace.event("cpu_sample", f);
    }
    cpu_before = cpu_after;
    last_us = now;
  }
}

static void devd_loop(Trace *trace) {
  int s = socket(AF_UNIX, SOCK_SEQPACKET, 0);
  if (s < 0) return;
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  std::strncpy(a.sun_path, "/var/run/devd.seqpacket.pipe", sizeof a.sun_path - 1);
  if (connect(s, reinterpret_cast<sockaddr *>(&a), sizeof a) < 0) {
    close(s);
    return;
  }
  timeval tv{1, 0};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  char buf[8192];
  while (!g_stop) {
    ssize_t n = recv(s, buf, sizeof buf, 0);
    if (n < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue;
      break;
    }
    if (n == 0) break;
    std::string data(buf, size_t(n)), line;
    for (size_t i = 0; i <= data.size(); i++) {
      if (i == data.size() || data[i] == '\n') {
        if (auto d = parse_devd(line)) {
          std::vector<Field> f = {{"kind", jstr(d->kind)}};
          if (!d->device.empty()) f.push_back({"device", jstr(d->device)});
          for (const auto &k : d->keys) f.push_back({k.first, jstr(k.second)});
          trace->event("device_event", f);
        }
        line.clear();
      } else {
        line += data[i];
      }
    }
  }
  close(s);
}

static int64_t mono_us() {
  timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return int64_t(ts.tv_sec) * 1000000 + ts.tv_nsec / 1000;
}

// Time one HTTPS request to a fixed host, phase by phase.
static void probe(Trace &trace, const std::string &host) {
  std::vector<Field> row = {{"host", jstr(host)}};
  auto fail = [&](const char *what) {
    row.push_back({"error", jstr(what)});
    trace.event("net_probe", row);
  };
  int64_t t0 = mono_us();
  addrinfo hints{}, *res = nullptr;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host.c_str(), "443", &hints, &res) != 0 || !res) return fail("gaierror");
  int64_t t1 = mono_us();
  int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  timeval tv{8, 0};
  if (fd >= 0) {
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  }
  if (fd < 0 || connect(fd, res->ai_addr, res->ai_addrlen) < 0) {
    freeaddrinfo(res);
    if (fd >= 0) close(fd);
    return fail("OSError");
  }
  freeaddrinfo(res);
  int64_t t2 = mono_us();
  SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
  SSL_CTX_set_default_verify_paths(ctx);
  SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
  SSL *ssl = SSL_new(ctx);
  SSL_set_fd(ssl, fd);
  SSL_set_tlsext_host_name(ssl, host.c_str());
  SSL_set1_host(ssl, host.c_str());
  auto cleanup = [&] { SSL_free(ssl); SSL_CTX_free(ctx); close(fd); };
  if (SSL_connect(ssl) != 1) {
    cleanup();
    return fail("SSLError");
  }
  int64_t t3 = mono_us();
  std::string req = "HEAD / HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n";
  char head[65] = {0};
  int n = 0;
  if (SSL_write(ssl, req.data(), int(req.size())) > 0) n = SSL_read(ssl, head, 64);
  int64_t t4 = mono_us();
  SSL_shutdown(ssl);
  cleanup();
  int status = 0;
  if (n >= 12 && !std::strncmp(head, "HTTP/", 5)) {
    const char *p = head + 5;
    while (*p && *p != ' ') p++;
    if (*p == ' ') status = std::atoi(p + 1);
  }
  row.push_back({"dns_us", jint(t1 - t0)});
  row.push_back({"connect_us", jint(t2 - t1)});
  row.push_back({"tls_us", jint(t3 - t2)});
  row.push_back({"first_byte_us", jint(t4 - t3)});
  row.push_back({"status", jint(status)});
  trace.event("net_probe", row);
}

static bool valid_host(const std::string &h) {
  if (h.empty() || h.size() > 253) return false;
  for (unsigned char c : h)
    if (!(std::isalnum(c) || c == '.' || c == '-')) return false;
  return true;
}

int main(int argc, char **argv) {
  const char *path = std::getenv("DAEMONARCHY_TRACE_FILE");
  const char *start = std::getenv("DAEMONARCHY_TRACE_START_US");
  int64_t start_us = (start && *start && std::strspn(start, "0123456789") == std::strlen(start)) ? std::atoll(start) : 0;
  Trace trace(path ? path : "", start_us);
  std::string mode = argc >= 2 ? argv[1] : "";
  if (mode == "probe") {
    for (int i = 2; i < argc; i++)
      if (valid_host(argv[i])) probe(trace, argv[i]);
    return 0;
  }
  if (mode == "run") {
    double interval = 1.0;
    const char *iv = argc > 2 ? argv[2] : std::getenv("DAEMONARCHY_TRACE_INTERVAL");
    if (iv) {
      char *end = nullptr;
      double v = std::strtod(iv, &end);
      if (end != iv && !*end) interval = v;
    }
    struct sigaction sa{};
    sa.sa_handler = [](int) { g_stop = true; };
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    std::thread(devd_loop, &trace).detach();
    sample_loop(trace, interval < 0.1 ? 0.1 : interval);
    return 0;
  }
  std::fprintf(stderr,
               "usage: install-trace-sampler run [INTERVAL_SECONDS]\n"
               "       install-trace-sampler probe HOST...\n");
  return 2;
}
