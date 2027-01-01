// daemonarchy-trace: the installation trace's sampler and helper.
//
//   daemonarchy-trace run [SECONDS]      append net_sample, disk_sample, cpu_sample and device_event lines to $DAEMONARCHY_TRACE_FILE until SIGTERM
//   daemonarchy-trace probe HOST...      append a net_probe line per host: DNS, TCP connect, TLS handshake and HTTP first byte on port 443
//   daemonarchy-trace event NAME [K=V]   append one event (a number value is written as a number); for rc(8) scripts and tests
//
// Only counters, device and interface names, host names and times are written: no addresses, network names, user data, credentials or command lines.
// Without DAEMONARCHY_TRACE_FILE nothing is written.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef DTRACE_TLS
#include <netdb.h>
#include <openssl/ssl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#endif

#include "trace.h"

#ifdef DTRACE_TLS
namespace {

int64_t mono_us() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<int64_t>(ts.tv_sec) * 1000000 + ts.tv_nsec / 1000;
}

bool valid_host(const std::string &h) {
  if (h.empty() || h.size() > 253) return false;
  for (unsigned char c : h)
    if (!(std::isalnum(c) || c == '.' || c == '-')) return false;
  return true;
}

int run_tls_probe(const std::string &path, int64_t start_us, const std::vector<std::string> &hosts) {
  dtrace::Trace tr;
  if (!tr.attach(path, start_us)) return 1;
  for (const auto &host : hosts) {
    if (!valid_host(host)) continue;
    dtrace::Fields f{dtrace::Field::s("host", host)};
    auto emit_err = [&](const char *what) {
      f.push_back(dtrace::Field::s("error", what));
      tr.event("net_probe", f, "install-trace-sampler");
    };
    int64_t t0 = mono_us();
    addrinfo hints{}, *res = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), "443", &hints, &res) != 0 || !res) {
      emit_err("dns");
      continue;
    }
    int64_t t1 = mono_us();
    int fd = socket(res->ai_family, res->ai_socktype | SOCK_CLOEXEC, res->ai_protocol);
    timeval tv{8, 0};
    if (fd >= 0) {
      setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
      setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    }
    if (fd < 0 || connect(fd, res->ai_addr, res->ai_addrlen) < 0) {
      freeaddrinfo(res);
      if (fd >= 0) close(fd);
      f.push_back(dtrace::Field::i("dns_us", t1 - t0));
      emit_err("connect");
      continue;
    }
    freeaddrinfo(res);
    int64_t t2 = mono_us();
    SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
    if (!ctx) {
      close(fd);
      f.push_back(dtrace::Field::i("dns_us", t1 - t0));
      f.push_back(dtrace::Field::i("connect_us", t2 - t1));
      emit_err("tls");
      continue;
    }
    SSL_CTX_set_default_verify_paths(ctx);
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
    SSL *ssl = SSL_new(ctx);
    if (!ssl) {
      SSL_CTX_free(ctx);
      close(fd);
      f.push_back(dtrace::Field::i("dns_us", t1 - t0));
      f.push_back(dtrace::Field::i("connect_us", t2 - t1));
      emit_err("tls");
      continue;
    }
    SSL_set_fd(ssl, fd);
    SSL_set_tlsext_host_name(ssl, host.c_str());
    SSL_set1_host(ssl, host.c_str());
    auto cleanup = [&] { SSL_free(ssl); SSL_CTX_free(ctx); close(fd); };
    if (SSL_connect(ssl) != 1) {
      cleanup();
      f.push_back(dtrace::Field::i("dns_us", t1 - t0));
      f.push_back(dtrace::Field::i("connect_us", t2 - t1));
      emit_err("tls");
      continue;
    }
    int64_t t3 = mono_us();
    std::string req = "HEAD / HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n";
    char head[65] = {0};
    int n = 0;
    if (SSL_write(ssl, req.data(), static_cast<int>(req.size())) > 0) n = SSL_read(ssl, head, 64);
    int64_t t4 = mono_us();
    SSL_shutdown(ssl);
    cleanup();
    int status = 0;
    if (n >= 12 && !std::strncmp(head, "HTTP/", 5)) {
      const char *p = head + 5;
      while (*p && *p != ' ') p++;
      if (*p == ' ') status = std::atoi(p + 1);
    }
    f.push_back(dtrace::Field::i("dns_us", t1 - t0));
    f.push_back(dtrace::Field::i("connect_us", t2 - t1));
    f.push_back(dtrace::Field::i("tls_us", t3 - t2));
    f.push_back(dtrace::Field::i("first_byte_us", t4 - t3));
    f.push_back(dtrace::Field::i("status", status));
    tr.event("net_probe", f, "install-trace-sampler");
  }
  return 0;
}

}  // namespace
#endif

int main(int argc, char **argv) {
  std::vector<std::string> a(argv + 1, argv + argc);
  const char *f = getenv("DAEMONARCHY_TRACE_FILE"), *s = getenv("DAEMONARCHY_TRACE_START_US");
  std::string path = f ? f : "";
  int64_t start = s && *s ? atoll(s) : 0;
  if (a.empty()) { fputs("usage: daemonarchy-trace run [SECONDS] | probe HOST... | event NAME [KEY=VALUE]...\n", stderr); return 64; }
  if (path.empty()) return a[0] == "run" || a[0] == "probe" || a[0] == "event" ? 0 : 64;
  if (a[0] == "run") {
    double interval = 1.0;
    if (a.size() > 1) interval = atof(a[1].c_str());
    else if (const char *e = getenv("DAEMONARCHY_TRACE_INTERVAL")) interval = atof(e);
    return dtrace::run_sampler(path, start, interval > 0 ? interval : 1.0);
  }
  if (a[0] == "probe") {
    std::vector<std::string> hosts(a.begin() + 1, a.end());
#ifdef DTRACE_TLS
    return run_tls_probe(path, start, hosts);
#else
    return dtrace::run_probe(path, start, hosts);
#endif
  }
  if (a[0] == "event" && a.size() >= 2) {
    dtrace::Trace t;
    if (!t.attach(path, start)) return 1;
    dtrace::Fields fields;
    for (size_t i = 2; i < a.size(); i++) {
      size_t eq = a[i].find('=');
      if (eq == std::string::npos) continue;
      std::string k = a[i].substr(0, eq), v = a[i].substr(eq + 1);
      char *end = nullptr;
      long long n = strtoll(v.c_str(), &end, 10);
      if (!v.empty() && end && !*end) fields.push_back(dtrace::Field::i(k, n));
      else fields.push_back(dtrace::Field::s(k, v));
    }
    t.event(a[1], fields, "daemonarchy-trace");
    return 0;
  }
  fputs("daemonarchy-trace: unknown command\n", stderr);
  return 64;
}
