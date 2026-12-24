#include "http.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <map>

#ifdef DNIX_TLS
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#endif

namespace dnix {

namespace {
std::mutex g_ca_mu;
std::string g_ca_file;
#ifdef DNIX_TLS
std::string current_ca_file() {
  std::lock_guard<std::mutex> lk(g_ca_mu);
  return g_ca_file;
}
#endif

std::string errno_text() { return strerror(errno); }
constexpr int kTimeoutS = 30;
constexpr char kCrlf[] = "\r\n";
constexpr size_t kHeadLimit = 64 << 10;
constexpr size_t kMaxIdlePerOrigin = 16;

std::string lower(std::string s) {
  for (auto &c : s) c = (char)tolower((unsigned char)c);
  return s;
}

std::string origin_key(const Url &u) { return u.scheme + "://" + u.host + ":" + u.port; }

#ifdef DNIX_TLS
std::string tls_error() {
  unsigned long e = ERR_get_error();
  if (!e) return "TLS error";
  char b[256];
  ERR_error_string_n(e, b, sizeof b);
  return b;
}

SSL_CTX *make_tls_ctx(const std::string &ca_file) {
  SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
  if (!ctx) throw Error(tls_error());
  SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
  SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
  if (!ca_file.empty()) {
    if (SSL_CTX_load_verify_locations(ctx, ca_file.c_str(), nullptr) != 1) {
      std::string err = ca_file + ": " + tls_error();
      SSL_CTX_free(ctx);
      throw Error(err);
    }
  } else if (SSL_CTX_set_default_verify_paths(ctx) != 1) {
    std::string err = "no trust anchors: " + tls_error();
    SSL_CTX_free(ctx);
    throw Error(err);
  }
  return ctx;
}
#endif

// One connection: plain, or TLS over the same descriptor.
class Conn {
 public:
  Conn(const Url &u, void *shared_tls_ctx) {
    addrinfo hints{}, *res = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    int rc = getaddrinfo(u.host.c_str(), u.port.c_str(), &hints, &res);
    if (rc) throw Error(u.host + ": " + gai_strerror(rc));
    std::string last = "no address";
    for (addrinfo *a = res; a; a = a->ai_next) {
#ifdef SOCK_CLOEXEC
      int s = socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC, a->ai_protocol);
#else
      int s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
      if (s >= 0) fcntl(s, F_SETFD, FD_CLOEXEC);
#endif
      if (s < 0) { last = errno_text(); continue; }
#ifdef SO_NOSIGPIPE
      int one = 1;
      setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
      int fl = fcntl(s, F_GETFL);
      fcntl(s, F_SETFL, fl | O_NONBLOCK);
      int c = connect(s, a->ai_addr, a->ai_addrlen);
      if (c < 0 && errno == EINPROGRESS) {
        pollfd p{s, POLLOUT, 0};
        if (poll(&p, 1, kTimeoutS * 1000) == 1) {
          int err = 0; socklen_t l = sizeof err;
          getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &l);
          if (err == 0) c = 0; else errno = err;
        } else errno = ETIMEDOUT;
      }
      if (c < 0) { last = errno_text(); close(s); continue; }
      fd_ = s;
      break;
    }
    freeaddrinfo(res);
    if (fd_ < 0) throw Error(u.host + ":" + u.port + ": " + last);
    if (u.scheme == "https") {
      try {
        start_tls(u, shared_tls_ctx);
      } catch (...) {   // the destructor does not run for a constructor that throws
        release();
        throw;
      }
    }
  }
  ~Conn() { release(); }
  void release() {
#ifdef DNIX_TLS
    if (ssl_) SSL_free(ssl_);
    ssl_ = nullptr;
#endif
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
  }
  Conn(const Conn &) = delete;
  Conn &operator=(const Conn &) = delete;

  void write_all(const std::string &d) {
    size_t off = 0;
    while (off < d.size()) {
      ssize_t n = send_some(d.data() + off, d.size() - off);
      off += (size_t)n;
    }
  }
  // 0 at end of stream
  size_t read_some(char *buf, size_t n) { return (size_t)recv_some(buf, n); }

 private:
  int fd_ = -1;
#ifdef DNIX_TLS
  SSL *ssl_ = nullptr;
#endif

  void wait(short ev) {
    pollfd p{fd_, ev, 0};
    int r = poll(&p, 1, kTimeoutS * 1000);
    if (r == 0) throw Error("timed out");
    if (r < 0 && errno != EINTR) throw Error(errno_text());
  }

#ifdef DNIX_TLS
  void start_tls(const Url &u, void *shared_tls_ctx) {
    SSL_CTX *ctx = static_cast<SSL_CTX *>(shared_tls_ctx);
    if (!ctx) throw Error("missing TLS context");
    ssl_ = SSL_new(ctx);
    if (!ssl_) throw Error(tls_error());
    SSL_set_fd(ssl_, fd_);
    bool ip = u.host.find(':') != std::string::npos || (!u.host.empty() && isdigit((unsigned char)u.host[0]) && u.host.find_first_not_of("0123456789.") == std::string::npos);
    if (ip) {
      if (X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl_), u.host.c_str()) != 1) throw Error("bad address " + u.host);
    } else {
      SSL_set_tlsext_host_name(ssl_, u.host.c_str());
      if (SSL_set1_host(ssl_, u.host.c_str()) != 1) throw Error("bad host name " + u.host);
    }
    for (;;) {
      int r = SSL_connect(ssl_);
      if (r == 1) break;
      int e = SSL_get_error(ssl_, r);
      if (e == SSL_ERROR_WANT_READ) wait(POLLIN);
      else if (e == SSL_ERROR_WANT_WRITE) wait(POLLOUT);
      else {
        long v = SSL_get_verify_result(ssl_);
        if (v != X509_V_OK) throw Error(u.host + ": certificate not accepted: " + X509_verify_cert_error_string(v));
        throw Error(u.host + ": TLS handshake failed: " + tls_error());
      }
    }
  }
  ssize_t tls_send(const char *p, size_t n) {
    for (;;) {
      int r = SSL_write(ssl_, p, (int)std::min<size_t>(n, 1 << 20));
      if (r > 0) return r;
      int e = SSL_get_error(ssl_, r);
      if (e == SSL_ERROR_WANT_READ) wait(POLLIN);
      else if (e == SSL_ERROR_WANT_WRITE) wait(POLLOUT);
      else throw Error("TLS write failed: " + tls_error());
    }
  }
  ssize_t tls_recv(char *p, size_t n) {
    for (;;) {
      int r = SSL_read(ssl_, p, (int)std::min<size_t>(n, 1 << 20));
      if (r > 0) return r;
      int e = SSL_get_error(ssl_, r);
      if (e == SSL_ERROR_ZERO_RETURN) return 0;
      if (e == SSL_ERROR_WANT_READ) wait(POLLIN);
      else if (e == SSL_ERROR_WANT_WRITE) wait(POLLOUT);
      else if (e == SSL_ERROR_SYSCALL && r == 0) return 0;   // peer closed without close_notify; the length checks catch a short body
      else throw Error("TLS read failed: " + tls_error());
    }
  }
  bool tls() const { return ssl_ != nullptr; }
#else
  void start_tls(const Url &, void *) { throw Error("https is not available: this build has no TLS (DNIX_TLS)"); }
  bool tls() const { return false; }
  ssize_t tls_send(const char *, size_t) { return -1; }
  ssize_t tls_recv(char *, size_t) { return -1; }
#endif

  ssize_t send_some(const char *p, size_t n) { return tls() ? tls_send(p, n) : plain_send(p, n); }
  ssize_t recv_some(char *p, size_t n) { return tls() ? tls_recv(p, n) : plain_recv(p, n); }

  ssize_t plain_send(const char *p, size_t n) {
    for (;;) {
#ifdef MSG_NOSIGNAL
      ssize_t r = ::send(fd_, p, n, MSG_NOSIGNAL);
#else
      ssize_t r = ::send(fd_, p, n, 0);
#endif
      if (r >= 0) return r;
      if (errno == EINTR) continue;
      if (errno == EAGAIN) { wait(POLLOUT); continue; }
      throw Error(std::string("send: ") + errno_text());
    }
  }
  ssize_t plain_recv(char *p, size_t n) {
    for (;;) {
      ssize_t r = ::recv(fd_, p, n, 0);
      if (r >= 0) return r;
      if (errno == EINTR) continue;
      if (errno == EAGAIN) { wait(POLLIN); continue; }
      throw Error(std::string("recv: ") + errno_text());
    }
  }
};

struct StaleKeepAlive {};

struct Reply {
  int status = 0;
  std::string location;
  Bytes body;
  bool reusable = false;
};

// Reads the response of one GET. The body is read in full up to limit.
Reply read_reply(Conn &c, size_t limit, bool reused_conn) {
  std::string head;
  Bytes rest;
  char buf[1 << 16];
  size_t end = std::string::npos;
  while (end == std::string::npos) {
    size_t n = c.read_some(buf, sizeof buf);
    if (n == 0) {
      if (reused_conn && head.empty()) throw StaleKeepAlive{};
      throw Error("connection closed before the response headers");
    }
    head.append(buf, n);
    end = head.find("\r\n\r\n");
    if (end == std::string::npos && head.size() > kHeadLimit) throw Error("response headers too large");
  }
  rest.assign(head.begin() + (long)end + 4, head.end());
  head.resize(end);
  Reply r;
  size_t eol = head.find("\r\n");
  std::string line = head.substr(0, eol);
  if (line.compare(0, 5, "HTTP/") != 0 || line.size() < 12) throw Error("malformed status line");
  bool http10 = line.compare(0, 8, "HTTP/1.0") == 0;
  r.status = atoi(line.c_str() + line.find(' ') + 1);
  long clen = -1;
  bool chunked = false;
  bool conn_close = http10;
  size_t pos = eol == std::string::npos ? head.size() : eol + 2;
  while (pos < head.size()) {
    size_t e = head.find("\r\n", pos);
    if (e == std::string::npos) e = head.size();
    std::string h = head.substr(pos, e - pos);
    pos = e + 2;
    size_t colon = h.find(':');
    if (colon == std::string::npos) continue;
    std::string k = lower(h.substr(0, colon)), v = h.substr(colon + 1);
    v.erase(0, v.find_first_not_of(" \t"));
    if (k == "content-length") {
      char *ep = nullptr;
      errno = 0;
      clen = strtol(v.c_str(), &ep, 10);
      if (errno || ep == v.c_str() || clen < 0) throw Error("bad Content-Length");
    } else if (k == "transfer-encoding" && lower(v).find("chunked") != std::string::npos) {
      chunked = true;
    } else if (k == "connection") {
      std::string lv = lower(v);
      if (lv.find("close") != std::string::npos) conn_close = true;
      else if (lv.find("keep-alive") != std::string::npos) conn_close = false;
    } else if (k == "location") {
      r.location = v;
    }
  }

  auto more = [&](Bytes &into) {
    size_t n = c.read_some(buf, sizeof buf);
    into.insert(into.end(), buf, buf + n);
    return n;
  };

  // For non-200 replies, drain any small explicit Content-Length body if we want to reuse the socket; else close.
  if (r.status != 200) {
    if (!conn_close && !chunked && clen >= 0 && clen <= 65536) {
      while (rest.size() < (size_t)clen) {
        if (more(rest) == 0) { conn_close = true; break; }
      }
      r.reusable = !conn_close && rest.size() == (size_t)clen;
    }
    return r;
  }
  if (clen >= 0 && !chunked && (size_t)clen > limit) throw Error("object larger than " + std::to_string(limit) + " bytes");

  if (!chunked) {
    r.body = std::move(rest);
    while (clen < 0 || r.body.size() < (size_t)clen) {
      if (more(r.body) == 0) break;
      if (r.body.size() > limit) throw Error("object larger than " + std::to_string(limit) + " bytes");
    }
    if (clen >= 0) {
      if (r.body.size() < (size_t)clen) throw Error("body shorter than Content-Length");
      bool exact = r.body.size() == (size_t)clen;
      r.body.resize((size_t)clen);
      r.reusable = !conn_close && exact;
    }
    return r;
  }
  // chunked: size CRLF data CRLF ... 0 CRLF [trailers CRLF] CRLF
  Bytes in = std::move(rest);
  size_t p = 0;
  auto need = [&](size_t upto) {
    while (in.size() < upto)
      if (more(in) == 0) throw Error("chunked body cut short");
  };
  for (;;) {
    for (;;) {   // find the end of the size line
      auto it = std::search(in.begin() + (long)p, in.end(), kCrlf, kCrlf + 2);
      if (it != in.end()) break;
      if (in.size() - p > 1024) throw Error("bad chunk header");
      if (more(in) == 0) throw Error("chunked body cut short");
    }
    auto it = std::search(in.begin() + (long)p, in.end(), kCrlf, kCrlf + 2);
    std::string sz(in.begin() + (long)p, it);
    char *ep = nullptr;
    errno = 0;
    unsigned long n = strtoul(sz.c_str(), &ep, 16);
    if (errno || ep == sz.c_str()) throw Error("bad chunk size");
    p = (size_t)(it - in.begin()) + 2;
    if (n == 0) {
      // Consume optional trailers and terminating CRLF so keep-alive stream stays aligned.
      for (;;) {
        need(p + 2);
        if (in[p] == '\r' && in[p + 1] == '\n') { p += 2; break; }
        auto tl = std::search(in.begin() + (long)p, in.end(), kCrlf, kCrlf + 2);
        while (tl == in.end()) {
          if (in.size() - p > kHeadLimit) throw Error("chunked trailers too large");
          if (more(in) == 0) throw Error("chunked body cut short");
          tl = std::search(in.begin() + (long)p, in.end(), kCrlf, kCrlf + 2);
        }
        p = (size_t)(tl - in.begin()) + 2;
      }
      r.reusable = !conn_close && (p == in.size());
      break;
    }
    if (r.body.size() + n > limit) throw Error("object larger than " + std::to_string(limit) + " bytes");
    need(p + n + 2);
    r.body.insert(r.body.end(), in.begin() + (long)p, in.begin() + (long)(p + n));
    if (in[p + n] != '\r' || in[p + n + 1] != '\n') throw Error("bad chunk end");
    p += n + 2;
    if (p > (1 << 20)) { in.erase(in.begin(), in.begin() + (long)p); p = 0; }
  }
  return r;
}
}  // namespace

struct HttpSource::Pool {
  std::mutex mu;
  std::map<std::string, std::vector<std::unique_ptr<Conn>>> idle;
#ifdef DNIX_TLS
  SSL_CTX *tls_ctx = nullptr;
  std::string tls_ca;
  ~Pool() {
    idle.clear();
    if (tls_ctx) SSL_CTX_free(tls_ctx);
  }
  SSL_CTX *ensure_tls_ctx() {
    std::string want = current_ca_file();
    std::lock_guard<std::mutex> lk(mu);
    if (!tls_ctx || tls_ca != want) {
      idle.clear();
      if (tls_ctx) SSL_CTX_free(tls_ctx);
      tls_ctx = nullptr;
      tls_ctx = make_tls_ctx(want);
      tls_ca = want;
    }
    return tls_ctx;
  }
#else
  void *ensure_tls_ctx() { return nullptr; }
#endif

  std::unique_ptr<Conn> take(const Url &u) {
    std::lock_guard<std::mutex> lk(mu);
    auto it = idle.find(origin_key(u));
    if (it == idle.end() || it->second.empty()) return nullptr;
    auto c = std::move(it->second.back());
    it->second.pop_back();
    return c;
  }

  void put(const Url &u, std::unique_ptr<Conn> c) {
    if (!c) return;
    std::lock_guard<std::mutex> lk(mu);
    auto &vec = idle[origin_key(u)];
    if (vec.size() < kMaxIdlePerOrigin) vec.push_back(std::move(c));
  }
};

bool tls_supported() {
#ifdef DNIX_TLS
  return true;
#else
  return false;
#endif
}

void set_ca_file(const std::string &path) {
  std::lock_guard<std::mutex> lk(g_ca_mu);
  g_ca_file = path;
}

Url Url::parse(const std::string &s) {
  Url u;
  size_t sch = s.find("://");
  if (sch == std::string::npos) throw Error(s + ": not a URL");
  u.scheme = lower(s.substr(0, sch));
  if (u.scheme != "http" && u.scheme != "https") throw Error(s + ": only http and https");
  std::string rest = s.substr(sch + 3);
  size_t slash = rest.find('/');
  std::string auth = rest.substr(0, slash);
  u.path = slash == std::string::npos ? "/" : rest.substr(slash);
  if (auth.find('@') != std::string::npos) throw Error(s + ": credentials in a URL are not accepted");
  if (!auth.empty() && auth[0] == '[') {
    size_t rb = auth.find(']');
    if (rb == std::string::npos) throw Error(s + ": bad address");
    u.host = auth.substr(1, rb - 1);
    if (rb + 1 < auth.size() && auth[rb + 1] == ':') u.port = auth.substr(rb + 2);
  } else {
    size_t colon = auth.rfind(':');
    u.host = auth.substr(0, colon);
    if (colon != std::string::npos) u.port = auth.substr(colon + 1);
  }
  if (u.host.empty()) throw Error(s + ": no host");
  if (u.port.empty()) u.port = u.scheme == "https" ? "443" : "80";
  if (u.port.find_first_not_of("0123456789") != std::string::npos) throw Error(s + ": bad port");
  return u;
}

HttpSource::HttpSource(std::string base) : base_(std::move(base)), url_(Url::parse(base_)), pool_(std::make_unique<Pool>()) {
  while (url_.path.size() > 1 && url_.path.back() == '/') url_.path.pop_back();
  if (url_.path == "/") url_.path.clear();
  if (url_.scheme == "https" && !tls_supported()) throw Error(base_ + ": https is not available: this build has no TLS");
}

HttpSource::~HttpSource() = default;

Bytes HttpSource::get(const std::string &rel, size_t limit) {
  Url u = url_;
  u.path += "/" + rel;
  for (int hop = 0; hop < 4; hop++) {
    void *tls_ctx = u.scheme == "https" ? static_cast<void *>(pool_->ensure_tls_ctx()) : nullptr;
    std::string host = u.host.find(':') != std::string::npos ? "[" + u.host + "]" : u.host;
    bool dflt = (u.scheme == "http" && u.port == "80") || (u.scheme == "https" && u.port == "443");
    std::string req = "GET " + u.path + " HTTP/1.1\r\nHost: " + host + (dflt ? "" : ":" + u.port) +
                      "\r\nUser-Agent: dnix/1\r\nAccept: */*\r\nConnection: keep-alive\r\n\r\n";

    Reply r;
    std::unique_ptr<Conn> c = pool_->take(u);
    bool reused = (c != nullptr);
    for (int attempt = 0; attempt < 2; attempt++) {
      if (!c) {
        c = std::make_unique<Conn>(u, tls_ctx);
        reused = false;
      }
      try {
        c->write_all(req);
        r = read_reply(*c, limit, reused);
        break;
      } catch (const StaleKeepAlive &) {
        c.reset();
        continue;
      } catch (...) {
        if (reused && attempt == 0) {
          c.reset();
          continue;
        }
        throw;
      }
    }
    if (r.reusable) pool_->put(u, std::move(c));
    else c.reset();

    if (r.status == 200) return std::move(r.body);
    if (r.status == 404 || r.status == 410) throw NotFound(u.scheme + "://" + u.host + u.path + ": " + std::to_string(r.status));
    if ((r.status == 301 || r.status == 302 || r.status == 307 || r.status == 308) && !r.location.empty()) {
      Url n;
      if (r.location[0] == '/') { n = u; n.path = r.location; }
      else n = Url::parse(r.location);
      if (u.scheme == "https" && n.scheme != "https") throw Error("redirect from https to http refused");
      if (n.scheme == "https" && !tls_supported()) throw Error("redirect to https: this build has no TLS");
      u = n;
      continue;
    }
    throw Error(u.scheme + "://" + u.host + u.path + ": HTTP " + std::to_string(r.status));
  }
  throw Error("too many redirects");
}

}  // namespace dnix
