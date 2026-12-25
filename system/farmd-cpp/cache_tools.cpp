// SPDX-License-Identifier: BSD-2-Clause
#include "cache_tools.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#include "sha256.hpp"

namespace farmd {

namespace {

volatile sig_atomic_t g_quit = 0;
void on_quit(int) { g_quit = 1; }

// Connect with a deadline; -1 with *err on failure.
int connect_to(const std::string& host, int port, int timeout_s, std::string* err) {
  struct addrinfo hints, *res = nullptr;
  memset(&hints, 0, sizeof hints);
  hints.ai_socktype = SOCK_STREAM;
  int g = getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res);
  if (g != 0) { *err = gai_strerror(g); return -1; }
  int fd = -1;
  for (struct addrinfo* a = res; a && fd < 0; a = a->ai_next) {
    int s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (s < 0) continue;
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
    int c = connect(s, a->ai_addr, a->ai_addrlen);
    if (c != 0 && errno == EINPROGRESS) {
      struct pollfd p = {s, POLLOUT, 0};
      if (poll(&p, 1, timeout_s * 1000) == 1) {
        int e = 0; socklen_t el = sizeof e;
        getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &el);
        errno = e;
        c = e == 0 ? 0 : -1;
      } else { errno = ETIMEDOUT; c = -1; }
    }
    if (c == 0) { fcntl(s, F_SETFL, fcntl(s, F_GETFL) & ~O_NONBLOCK); fd = s; } else { *err = strerror(errno); close(s); }
  }
  freeaddrinfo(res);
  return fd;
}

bool send_all(int fd, const char* p, size_t n) {
  while (n > 0) {
    ssize_t w = send(fd, p, n, MSG_NOSIGNAL);
    if (w < 0 && errno == EINTR) continue;
    if (w <= 0) return false;
    p += w; n -= static_cast<size_t>(w);
  }
  return true;
}

}  // namespace

bool CacheRelay::listen(const std::string& bind_host, int port, std::string* err) {
  struct addrinfo hints, *res = nullptr;
  memset(&hints, 0, sizeof hints);
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_flags = AI_PASSIVE;
  int g = getaddrinfo(bind_host.c_str(), std::to_string(port).c_str(), &hints, &res);
  if (g != 0) { *err = gai_strerror(g); return false; }
  fd_ = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  int one = 1;
  if (fd_ >= 0) setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  if (fd_ < 0 || bind(fd_, res->ai_addr, res->ai_addrlen) != 0 || ::listen(fd_, 64) != 0) {
    *err = std::string("listen ") + bind_host + ":" + std::to_string(port) + ": " + strerror(errno);
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
    freeaddrinfo(res);
    return false;
  }
  freeaddrinfo(res);
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  getsockname(fd_, reinterpret_cast<struct sockaddr*>(&ss), &sl);
  lport_ = ntohs(ss.ss_family == AF_INET6 ? reinterpret_cast<struct sockaddr_in6*>(&ss)->sin6_port : reinterpret_cast<struct sockaddr_in*>(&ss)->sin_port);
  return true;
}

void CacheRelay::start() {
  th_ = std::thread([this] {
    while (!stop_) {
      struct pollfd p = {fd_, POLLIN, 0};
      if (poll(&p, 1, 200) <= 0) continue;
      int c = accept(fd_, nullptr, nullptr);
      if (c < 0) continue;
      ++active_;
      std::thread([this, c] { handle(c); --active_; }).detach();
    }
  });
}

void CacheRelay::stop() {
  stop_ = true;
  if (th_.joinable()) th_.join();
  if (fd_ >= 0) { close(fd_); fd_ = -1; }
  for (int i = 0; i < 500 && active_ > 0; ++i) usleep(10000);
}

void CacheRelay::handle(int client) {
  std::string err;
  int up = connect_to(host_, port_, 10, &err);
  if (up < 0) {
    fprintf(stderr, "cache-relay: cannot reach %s:%d: %s\n", host_.c_str(), port_, err.c_str());
    close(client);
    return;
  }
  int fds[2] = {client, up};
  bool open_in[2] = {true, true};   // still reading from fds[i]
  char buf[1 << 16];
  while ((open_in[0] || open_in[1]) && !stop_) {
    struct pollfd p[2];
    int n = 0, idx[2];
    for (int i = 0; i < 2; i++) if (open_in[i]) { idx[n] = i; p[n++] = {fds[i], POLLIN, 0}; }
    if (poll(p, n, 500) <= 0) continue;
    for (int k = 0; k < n; k++) {
      if (!(p[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
      int i = idx[k];
      ssize_t r = read(fds[i], buf, sizeof buf);
      if (r > 0) {
        if (send_all(fds[1 - i], buf, static_cast<size_t>(r))) continue;
        open_in[0] = open_in[1] = false;     // the peer went away: both directions end
        break;
      }
      open_in[i] = false;                    // EOF or error: pass the half-close on, let the other direction finish
      shutdown(fds[1 - i], SHUT_WR);
    }
  }
  close(client);
  close(up);
}

namespace {

bool valid_digest(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

Response reply(int status, std::string body = "") {
  Response r;
  r.status = status;
  r.body = std::move(body);
  r.ctype = "application/octet-stream";
  return r;
}

}  // namespace

Response cache_handle(const std::string& root, const Request& rq) {
  // /ac/<sha256> or /cas/<sha256>, nothing else
  std::string kind, digest;
  if (rq.path.compare(0, 4, "/ac/") == 0) { kind = "ac"; digest = rq.path.substr(4); }
  else if (rq.path.compare(0, 5, "/cas/") == 0) { kind = "cas"; digest = rq.path.substr(5); }
  bool ok = !kind.empty() && valid_digest(digest);
  const std::string file = root + "/" + kind + "/" + digest;
  if (rq.method == "GET" || rq.method == "HEAD") {
    std::ifstream f(file, std::ios::binary);
    if (!ok || !f) return reply(404);
    std::stringstream s;
    s << f.rdbuf();
    return reply(200, s.str());   // the server sends no body for HEAD, only its length
  }
  if (rq.method == "PUT") {
    if (!ok || (kind == "cas" && sha256_hex(rq.body) != digest)) return reply(400);
    std::string tmp = file + ".tmp." + std::to_string(getpid());
    { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); f << rq.body; if (!f) { unlink(tmp.c_str()); return reply(500); } }
    if (rename(tmp.c_str(), file.c_str()) != 0) { unlink(tmp.c_str()); return reply(500); }
    return reply(200);
  }
  return reply(501);
}

int cache_main(const std::string& sub, const std::vector<std::string>& a) {
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = on_quit;
  sigaction(SIGINT, &sa, nullptr);
  sigaction(SIGTERM, &sa, nullptr);
  if (sub == "relay") {
    size_t c = a.empty() ? std::string::npos : a[0].rfind(':');
    if (c == std::string::npos || a.size() > 3) {
      fprintf(stderr, "usage: farmctl cache relay DEST_HOST:PORT [LISTEN_PORT] [LISTEN_HOST]\n");
      return 2;
    }
    CacheRelay relay(a[0].substr(0, c), atoi(a[0].substr(c + 1).c_str()));
    std::string err;
    if (!relay.listen(a.size() > 2 ? a[2] : "127.0.0.1", a.size() > 1 ? atoi(a[1].c_str()) : 9200, &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return 1; }
    relay.start();
    while (!g_quit) pause();
    return 0;
  }
  if (sub == "serve") {
    if (a.size() < 2 || a.size() > 3) { fprintf(stderr, "usage: farmctl cache serve DIR PORT [HOST]   (HOST defaults to 127.0.0.1)\n"); return 2; }
    char rp[4096];
    std::string root = realpath(a[0].c_str(), rp) ? rp : a[0];
    if (!realpath(a[0].c_str(), rp)) { mkdir(a[0].c_str(), 0755); root = realpath(a[0].c_str(), rp) ? rp : a[0]; }
    for (const char* s : {"ac", "cas"}) mkdir((root + "/" + s).c_str(), 0755);
    HttpServer srv([root](const Request& rq) { return cache_handle(root, rq); }, 1u << 30);
    std::string err;
    if (!srv.listen_tcp((a.size() > 2 ? a[2] : "127.0.0.1") + ":" + a[1], &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return 1; }
    srv.start();
    while (!g_quit) pause();
    srv.stop();
    return 0;
  }
  fprintf(stderr, "usage: farmctl cache relay|serve ...\n");
  return 2;
}

}  // namespace farmd
