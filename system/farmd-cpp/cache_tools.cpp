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

// Parse "/ac/<sha256>" or "/cas/<sha256>", nothing else.
bool parse_blob_path(const std::string& path, std::string* kind, std::string* digest) {
  if (path.compare(0, 4, "/ac/") == 0) { *kind = "ac"; *digest = path.substr(4); }
  else if (path.compare(0, 5, "/cas/") == 0) { *kind = "cas"; *digest = path.substr(5); }
  else return false;
  return valid_digest(*digest);
}

Response method_not_allowed() {
  Response r = reply(405, "read-only cache: GET and HEAD only\n");
  r.ctype = "text/plain";
  r.headers["Allow"] = "GET, HEAD";
  return r;
}

Response stats_reply(const CacheStats* st) {
  Response r;
  r.body = st ? st->json() : "{}\n";
  return r;
}

// GET one blob from the upstream cache. 200 with the body, or the upstream's status (404 for a miss); -1 for a transport failure.
int upstream_get(const std::string& upstream, const std::string& path, std::string* body) {
  // The upstream may need minutes before the first byte of a large blob it has to fetch from its own backend (the timeout is per read, not total), and a
  // relayed path can drop a connection: one retry. A failure is logged with its path, so a "miss" that is really an error can be told apart.
  for (int attempt = 0; attempt < 2; attempt++) {
    Response r;
    std::string err;
    if (!http_request(upstream, "GET", path, {}, "", &r, &err, 300)) { fprintf(stderr, "cache: upstream GET %s: %s\n", path.c_str(), err.c_str()); continue; }
    if (r.status >= 500) { fprintf(stderr, "cache: upstream GET %s: status %d\n", path.c_str(), r.status); continue; }
    if (r.status == 200) *body = std::move(r.body);
    return r.status;
  }
  return -1;
}

bool store_blob(const std::string& file, const std::string& body) {
  std::string tmp = file + ".tmp." + std::to_string(getpid());
  { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); f << body; if (!f) { unlink(tmp.c_str()); return false; } }
  if (rename(tmp.c_str(), file.c_str()) != 0) { unlink(tmp.c_str()); return false; }
  return true;
}

}  // namespace

std::string CacheStats::json() const {
  return "{\"hits\":" + std::to_string(hits) + ",\"upstream_hits\":" + std::to_string(upstream_hits) + ",\"misses\":" + std::to_string(misses) +
         ",\"puts\":" + std::to_string(puts) + ",\"rejected\":" + std::to_string(rejected) + ",\"upstream_errors\":" + std::to_string(upstream_errors) +
         ",\"bytes_local\":" + std::to_string(bytes_local) + ",\"bytes_upstream\":" + std::to_string(bytes_upstream) +
         ",\"s3_hits\":" + std::to_string(s3_hits) + ",\"s3_puts\":" + std::to_string(s3_puts) + ",\"s3_errors\":" + std::to_string(s3_errors) +
         ",\"bytes_s3\":" + std::to_string(bytes_s3) + "}\n";
}

bool S3Tier::store(S3Store* out, std::string* err) {
  std::lock_guard<std::mutex> g(mu_);
  if (iam_ && time(nullptr) + 300 >= expires_) {
    if (!s3_load_instance_role(&o_, &expires_, err)) return false;
  }
  *out = S3Store(o_);
  return true;
}

bool S3Tier::get(const std::string& key, std::string* body, bool* found, std::string* err) {
  S3Store s({});
  return store(&s, err) && s.get(key, body, found, err);
}

bool S3Tier::put(const std::string& key, const std::string& body, std::string* err) {
  S3Store s({});
  return store(&s, err) && s.put(key, body, err);
}

bool S3Tier::probe(std::string* err) {
  S3Store s({});
  std::vector<std::string> keys;
  return store(&s, err) && s.list("ac/", &keys, err);
}

Response cache_handle_through(const std::string& root, const std::string& upstream, CacheStats* st, const Request& rq) {
  return cache_handle_tiered(root, upstream, nullptr, st, rq);
}

Response cache_handle_tiered(const std::string& root, const std::string& upstream, S3Tier* s3, CacheStats* st, const Request& rq) {
  if (rq.method == "GET" && rq.path == "/_stats") return stats_reply(st);
  std::string kind, digest;
  bool ok = parse_blob_path(rq.path, &kind, &digest);
  const std::string file = root + "/" + kind + "/" + digest;
  if (rq.method == "GET" || rq.method == "HEAD") {
    std::ifstream f(file, std::ios::binary);
    if (ok && f) {
      std::stringstream s;
      s << f.rdbuf();
      if (st) { ++st->hits; st->bytes_local += rq.method == "GET" ? s.str().size() : 0; }
      return reply(200, s.str());   // the server sends no body for HEAD, only its length
    }
    if (ok && s3) {
      std::string body, e;
      bool found = false;
      if (!s3->get(kind + "/" + digest, &body, &found, &e)) { if (st) ++st->s3_errors; }
      else if (found && (kind == "ac" || sha256_hex(body) == digest)) {
        if (st) { ++st->s3_hits; st->bytes_s3 += body.size(); }
        store_blob(file, body);
        return reply(200, std::move(body));
      }
    }
    if (ok && !upstream.empty()) {
      std::string body;
      int code = upstream_get(upstream, rq.path, &body);
      if (code == 200 && (kind == "ac" || sha256_hex(body) == digest)) {
        if (st) { ++st->upstream_hits; st->bytes_upstream += body.size(); }
        store_blob(file, body);   // a failed store only costs the next hit
        std::string e;
        if (s3) { if (s3->put(kind + "/" + digest, body, &e)) { if (st) ++st->s3_puts; } else if (st) ++st->s3_errors; }
        return reply(200, std::move(body));
      }
      if (st && (code < 0 || code == 200 || code >= 500)) ++st->upstream_errors;
    }
    if (st) ++st->misses;
    return reply(404);
  }
  if (rq.method == "PUT") {
    if (!ok || (kind == "cas" && sha256_hex(rq.body) != digest)) return reply(400);
    if (!store_blob(file, rq.body)) return reply(500);
    if (st) ++st->puts;
    std::string e;
    if (s3) { if (s3->put(kind + "/" + digest, rq.body, &e)) { if (st) ++st->s3_puts; } else if (st) ++st->s3_errors; }
    return reply(200);
  }
  return reply(501);
}

Response cache_handle(const std::string& root, const Request& rq) { return cache_handle_through(root, "", nullptr, rq); }

Response cache_proxy_handle(const std::string& upstream, CacheStats* st, const Request& rq) {
  if (rq.method == "GET" && rq.path == "/_stats") return stats_reply(st);
  if (rq.method != "GET" && rq.method != "HEAD") { if (st) ++st->rejected; return method_not_allowed(); }
  std::string kind, digest, body;
  if (!parse_blob_path(rq.path, &kind, &digest)) { if (st) ++st->misses; return reply(404); }
  int code = upstream_get(upstream, rq.path, &body);
  if (code == 200 && (kind == "ac" || sha256_hex(body) == digest)) {
    if (st) { ++st->upstream_hits; st->bytes_upstream += body.size(); st->bytes_local += rq.method == "GET" ? body.size() : 0; }
    return reply(200, std::move(body));
  }
  if (st) { if (code < 0 || code == 200 || code >= 500) ++st->upstream_errors; ++st->misses; }
  return reply(404);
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
    std::vector<std::string> pos;
    std::string upstream, bucket, region = "us-east-2", endpoint;
    for (size_t i = 0; i < a.size(); i++) {
      if (a[i] == "--upstream" && i + 1 < a.size()) upstream = a[++i];
      else if (a[i] == "--s3-bucket" && i + 1 < a.size()) bucket = a[++i];
      else if (a[i] == "--s3-region" && i + 1 < a.size()) region = a[++i];
      else if (a[i] == "--s3-endpoint" && i + 1 < a.size()) endpoint = a[++i];
      else pos.push_back(a[i]);
    }
    if (pos.size() < 2 || pos.size() > 3) {
      fprintf(stderr, "usage: farmctl cache serve DIR PORT [HOST] [--upstream URL] [--s3-bucket B [--s3-region R] [--s3-endpoint URL]]\n"
                      "   HOST defaults to 127.0.0.1; --upstream: read-through, GET only; --s3-bucket: durable tier, credentials of the EC2 instance role (IMDSv2), none stored\n");
      return 2;
    }
    char rp[4096];
    std::string root = realpath(pos[0].c_str(), rp) ? rp : pos[0];
    if (!realpath(pos[0].c_str(), rp)) { mkdir(pos[0].c_str(), 0755); root = realpath(pos[0].c_str(), rp) ? rp : pos[0]; }
    for (const char* s : {"ac", "cas"}) mkdir((root + "/" + s).c_str(), 0755);
    CacheStats stats;
    std::unique_ptr<S3Tier> s3;
    if (!bucket.empty()) {
      S3Options o;
      o.endpoint = endpoint.empty() ? "https://s3." + region + ".amazonaws.com" : endpoint;
      o.bucket = bucket;
      o.region = region;
      o.timeout = 120;
      s3.reset(new S3Tier(o, true));
      std::string perr;
      if (!s3->probe(&perr)) fprintf(stderr, "farmctl: S3 tier not usable now (%s); serving from the directory and the upstream, retrying on use\n", perr.c_str());
    }
    S3Tier* s3p = s3.get();
    HttpServer srv([&root, &upstream, &stats, s3p](const Request& rq) { return cache_handle_tiered(root, upstream, s3p, &stats, rq); }, 1u << 30);
    std::string err;
    if (!srv.listen_tcp((pos.size() > 2 ? pos[2] : "127.0.0.1") + ":" + pos[1], &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return 1; }
    srv.start();
    while (!g_quit) pause();
    srv.stop();
    fprintf(stderr, "cache serve: %s", stats.json().c_str());
    return 0;
  }
  if (sub == "proxy") {
    if (a.size() < 2 || a.size() > 3) { fprintf(stderr, "usage: farmctl cache proxy UPSTREAM_URL PORT [HOST]   read-only (GET/HEAD) proxy; HOST defaults to 127.0.0.1\n"); return 2; }
    std::string upstream = a[0];
    CacheStats stats;
    HttpServer srv([&upstream, &stats](const Request& rq) { return cache_proxy_handle(upstream, &stats, rq); }, 1u << 20);   // writes are refused: a small body limit
    std::string err;
    if (!srv.listen_tcp((a.size() > 2 ? a[2] : "127.0.0.1") + ":" + a[1], &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return 1; }
    srv.start();
    while (!g_quit) pause();
    srv.stop();
    fprintf(stderr, "cache proxy: %s", stats.json().c_str());
    return 0;
  }
  fprintf(stderr, "usage: farmctl cache relay|serve|proxy ...\n");
  return 2;
}

}  // namespace farmd
