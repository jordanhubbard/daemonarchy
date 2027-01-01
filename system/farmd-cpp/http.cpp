// SPDX-License-Identifier: BSD-2-Clause
#include "http.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <grp.h>
#include <sys/un.h>
#include <unistd.h>

#include <fcntl.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <sstream>
#include <vector>

namespace farmd {
namespace {

std::string lower(std::string s) { for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; }

const char* reason(int s) {
  switch (s) {
    case 200: return "OK"; case 201: return "Created"; case 400: return "Bad Request"; case 401: return "Unauthorized";
    case 403: return "Forbidden"; case 404: return "Not Found"; case 409: return "Conflict"; case 411: return "Length Required";
    case 413: return "Payload Too Large"; case 422: return "Unprocessable Entity"; case 429: return "Too Many Requests";
    case 500: return "Internal Server Error"; case 503: return "Service Unavailable"; default: return "Status";
  }
}

// A connected socket, plain or TLS.
struct Io {
  int fd;
  TlsConn* tls = nullptr;
  ssize_t rd(void* b, size_t n) const { return tls ? tls->read(b, n) : recv(fd, b, n, 0); }
  ssize_t wr(const void* b, size_t n) const { return tls ? tls->write(b, n) : send(fd, b, n, MSG_NOSIGNAL); }
};

bool read_all_headers(const Io& io, std::string* head, std::string* rest) {
  std::string buf;
  char tmp[4096];
  while (buf.find("\r\n\r\n") == std::string::npos) {
    if (buf.size() > 65536) return false;
    ssize_t n = io.rd(tmp, sizeof tmp);
    if (n <= 0) return false;
    buf.append(tmp, static_cast<size_t>(n));
  }
  size_t e = buf.find("\r\n\r\n");
  *head = buf.substr(0, e);
  *rest = buf.substr(e + 4);
  return true;
}

bool read_body(const Io& io, size_t want, std::string* body) {
  char tmp[65536];
  while (body->size() < want) {
    ssize_t n = io.rd(tmp, std::min(sizeof tmp, want - body->size()));
    if (n <= 0) return false;
    body->append(tmp, static_cast<size_t>(n));
  }
  return true;
}

bool send_all(const Io& io, const std::string& s) {
  size_t off = 0;
  while (off < s.size()) {
    ssize_t n = io.wr(s.data() + off, s.size() - off);
    if (n <= 0) return false;
    off += static_cast<size_t>(n);
  }
  return true;
}

void timeouts(int fd, int secs) {
  struct timeval tv;
  tv.tv_sec = secs; tv.tv_usec = 0;
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
}

// connect() bounded by SECS. SO_SNDTIMEO does not bound it everywhere (FreeBSD waits out the SYN retransmits, about 75 s), and one
// unreachable mesh peer must not stall a whole gossip round.
bool connect_within(int fd, const struct sockaddr* a, socklen_t len, int secs) {
  int fl = fcntl(fd, F_GETFL, 0);
  if (fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) != 0) return connect(fd, a, len) == 0;
  bool ok = connect(fd, a, len) == 0;
  if (!ok && errno == EINPROGRESS) {
    struct pollfd p = {fd, POLLOUT, 0};
    int r = poll(&p, 1, (secs > 0 ? secs : 1) * 1000);
    if (r == 0) errno = ETIMEDOUT;
    else if (r > 0) {
      int e = 0;
      socklen_t el = sizeof e;
      if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &el) == 0 && e == 0) ok = true;
      else errno = e ? e : EIO;
    }
  }
  if (ok) fcntl(fd, F_SETFL, fl);
  return ok;
}

TlsClientOptions g_client_tls = TlsClientOptions::from_env();

}  // namespace

void set_client_tls(const TlsClientOptions& o) { g_client_tls = o; }

std::string url_decode(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() + 0 && isxdigit(static_cast<unsigned char>(s[i + 1])) && isxdigit(static_cast<unsigned char>(s[i + 2]))) {
      o.push_back(static_cast<char>(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)));
      i += 2;
    } else if (s[i] == '+') {
      o.push_back(' ');
    } else {
      o.push_back(s[i]);
    }
  }
  return o;
}

std::string url_encode(const std::string& s) {
  std::string o;
  char b[4];
  for (unsigned char c : s) {
    if (isalnum(c) || strchr("-._~", c)) o.push_back(static_cast<char>(c));
    else { snprintf(b, sizeof b, "%%%02X", c); o += b; }
  }
  return o;
}

bool HttpServer::listen_tcp(const std::string& spec, std::string* err) {
  size_t c = spec.rfind(':');
  std::string host = c == std::string::npos ? "127.0.0.1" : spec.substr(0, c);
  int port = atoi(spec.substr(c == std::string::npos ? 0 : c + 1).c_str());
  if (host.size() > 1 && host.front() == '[') host = host.substr(1, host.size() - 2);
  if (host.empty()) host = "127.0.0.1";
  struct addrinfo hints, *res = nullptr;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM; hints.ai_flags = AI_PASSIVE;
  if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) { *err = "cannot resolve " + host; return false; }
  fd_ = socket(res->ai_family, SOCK_STREAM, 0);
  if (fd_ >= 0) fcntl(fd_, F_SETFD, FD_CLOEXEC);   // nothing this program starts may keep the port
  int one = 1;
  setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  if (fd_ < 0 || bind(fd_, res->ai_addr, res->ai_addrlen) != 0 || ::listen(fd_, 64) != 0) {
    *err = std::string("listen: ") + strerror(errno);
    freeaddrinfo(res);
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
    return false;
  }
  freeaddrinfo(res);
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  getsockname(fd_, reinterpret_cast<struct sockaddr*>(&ss), &sl);
  port_ = ss.ss_family == AF_INET ? ntohs(reinterpret_cast<struct sockaddr_in*>(&ss)->sin_port) : ntohs(reinterpret_cast<struct sockaddr_in6*>(&ss)->sin6_port);
  return true;
}

bool HttpServer::listen_unix(const std::string& path, std::string* err, int mode, const std::string& group) {
  if ((mode != 0600 && mode != 0660) || (mode == 0660 && group.empty())) { *err = "unix socket mode must be 0600, or 0660 with a group"; return false; }
  if (geteuid() == 0) {   // a root-owned socket must not live where anyone can replace it
    std::string dir = path.find('/') == std::string::npos ? "." : path.substr(0, path.rfind('/'));
    if (dir.empty()) dir = "/";
    struct stat ds;
    if (stat(dir.c_str(), &ds) == 0 && (ds.st_mode & S_IWOTH)) { *err = "unix_socket directory is world-writable"; return false; }
  }
  struct stat st;
  if (lstat(path.c_str(), &st) == 0) {
    if (!S_ISSOCK(st.st_mode)) { *err = "unix_socket path exists and is not a socket"; return false; }
    unlink(path.c_str());
  }
  fd_ = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd_ >= 0) fcntl(fd_, F_SETFD, FD_CLOEXEC);   // nothing this program starts may keep the port
  struct sockaddr_un a;
  memset(&a, 0, sizeof a);
  a.sun_family = AF_UNIX;
  if (path.size() >= sizeof a.sun_path) { *err = "socket path too long"; return false; }
  strcpy(a.sun_path, path.c_str());
  mode_t old = umask(0177);
  int r = bind(fd_, reinterpret_cast<struct sockaddr*>(&a), sizeof a);
  umask(old);
  if (r != 0 || ::listen(fd_, 64) != 0) { *err = std::string("listen: ") + strerror(errno); close(fd_); fd_ = -1; return false; }
  gid_t gid = static_cast<gid_t>(-1);
  if (!group.empty()) {
    struct group* g = getgrnam(group.c_str());
    if (!g) { *err = "unix_socket_group does not exist"; close(fd_); fd_ = -1; unlink(path.c_str()); return false; }
    gid = g->gr_gid;
  }
  if (chmod(path.c_str(), static_cast<mode_t>(mode)) != 0 || (gid != static_cast<gid_t>(-1) && chown(path.c_str(), static_cast<uid_t>(-1), gid) != 0)) {
    *err = std::string("unix socket permissions: ") + strerror(errno);
    close(fd_); fd_ = -1; unlink(path.c_str());
    return false;
  }
  unix_path_ = path;
  return true;
}

void HttpServer::start() {
  th_ = std::thread([this] {
    while (!stop_) {
      struct pollfd p = {fd_, POLLIN, 0};
      if (poll(&p, 1, 100) <= 0) continue;
      int c = accept(fd_, nullptr, nullptr);
      if (c < 0) continue;
      fcntl(c, F_SETFD, FD_CLOEXEC);
      ++active_;
      std::thread([this, c] { serve_conn(c); close(c); --active_; }).detach();
    }
  });
}

void HttpServer::stop() {
  if (stop_.exchange(true)) return;
  if (th_.joinable()) th_.join();
  if (fd_ >= 0) { close(fd_); fd_ = -1; }
  if (!unix_path_.empty()) unlink(unix_path_.c_str());
  for (int i = 0; i < 500 && active_ > 0; ++i) usleep(10000);
}

void HttpServer::serve_conn(int fd) {
  timeouts(fd, 30);
  std::unique_ptr<TlsConn> tc;
  Io io{fd, nullptr};
  if (tls_ && !unix_path_.size()) {
    tc = tls_->accept(fd);
    if (!tc) return;
    io.tls = tc.get();
  }
  std::string head, body;
  if (!read_all_headers(io, &head, &body)) return;
  std::istringstream is(head);
  std::string line;
  Request rq;
  std::getline(is, line);
  std::istringstream rl(line);
  std::string target, ver;
  rl >> rq.method >> target >> ver;
  while (std::getline(is, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t c = line.find(':');
    if (c == std::string::npos) continue;
    std::string v = line.substr(c + 1);
    v.erase(0, v.find_first_not_of(" \t"));
    rq.headers[lower(line.substr(0, c))] = v;
  }
  if (!unix_path_.empty()) {   // fail closed: without kernel credentials a unix peer is not served
#if defined(__linux__)
    struct ucred u;
    socklen_t ul = sizeof u;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &u, &ul) != 0) return;
    rq.peer_uid = static_cast<long>(u.uid); rq.peer_gid = static_cast<long>(u.gid);
#else
    uid_t pu; gid_t pg;
    if (getpeereid(fd, &pu, &pg) != 0) return;
    rq.peer_uid = static_cast<long>(pu); rq.peer_gid = static_cast<long>(pg);
#endif
    rq.unix_peer = true;
  }
  Response resp;
  if (rq.method.empty() || target.empty()) return;
  if (rq.headers.count("transfer-encoding")) {
    resp.status = 411; resp.body = "{\"error\":\"length_required\",\"message\":\"Content-Length required\"}";
  } else {
    size_t want = static_cast<size_t>(atoll(rq.header("content-length").c_str()));
    if (want > max_body_) { resp.status = 413; resp.body = "{\"error\":\"too_large\",\"message\":\"body too large\"}"; }
    else if (!read_body(io, want, &body)) return;
    else {
      size_t q = target.find('?');
      rq.path = url_decode(target.substr(0, q));
      if (q != std::string::npos) {
        std::istringstream qs(target.substr(q + 1));
        std::string kv;
        while (std::getline(qs, kv, '&')) {
          size_t e = kv.find('=');
          rq.query[url_decode(kv.substr(0, e))] = e == std::string::npos ? "" : url_decode(kv.substr(e + 1));
        }
      }
      rq.body = body.substr(0, want);
      resp = handler_(rq);
    }
  }
  if (resp.stream && rq.method != "HEAD") {
    std::ostringstream sh;
    sh << "HTTP/1.1 " << resp.status << " " << reason(resp.status) << "\r\nContent-Type: " << resp.ctype << "\r\nCache-Control: no-cache\r\nConnection: close\r\n";
    for (const auto& kv : resp.headers) sh << kv.first << ": " << kv.second << "\r\n";
    sh << "\r\n";
    if (!send_all(io, sh.str())) return;
    resp.stream([&](const std::string& piece) { return send_all(io, piece); });
    return;
  }
  struct stat fst;
  int ffd = -1;
  if (!resp.body_file.empty()) {
    ffd = open(resp.body_file.c_str(), O_RDONLY);
    if (ffd >= 0 && (fstat(ffd, &fst) != 0 || !S_ISREG(fst.st_mode))) { close(ffd); ffd = -1; }
    if (ffd < 0) { resp.status = 404; resp.body = "{\"error\":\"not_found\",\"message\":\"no such file\"}"; resp.ctype = "application/json"; resp.body_file.clear(); }
  }
  std::ostringstream out;
  out << "HTTP/1.1 " << resp.status << " " << reason(resp.status) << "\r\nContent-Type: " << resp.ctype << "\r\nContent-Length: " << (ffd >= 0 ? static_cast<unsigned long long>(fst.st_size) : static_cast<unsigned long long>(resp.body.size()))
      << "\r\nConnection: close\r\n";
  for (const auto& kv : resp.headers) out << kv.first << ": " << kv.second << "\r\n";
  out << "\r\n";
  send_all(io, out.str());
  if (ffd >= 0) {
    if (rq.method != "HEAD") {
      std::vector<char> buf(65536);
      unsigned long long left = static_cast<unsigned long long>(fst.st_size);
      while (left > 0) {
        ssize_t n = read(ffd, buf.data(), static_cast<size_t>(std::min<unsigned long long>(buf.size(), left)));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0 || !send_all(io, std::string(buf.data(), static_cast<size_t>(n)))) break;
        left -= static_cast<unsigned long long>(n);
      }
    }
    close(ffd);
    return;
  }
  if (rq.method != "HEAD") send_all(io, resp.body);   // HEAD carries the length, not the body
}

bool http_request(const std::string& endpoint, const std::string& method, const std::string& path,
                  const std::map<std::string, std::string>& headers, const std::string& body, Response* out, std::string* err, int timeout_s, const BodySink* sink) {
  int fd = -1;
  std::string hostheader = "farmd", tls_host;
  bool use_tls = false;
  if (endpoint.rfind("unix:", 0) == 0) {
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    std::string p = endpoint.substr(5);
    if (p.size() >= sizeof a.sun_path) { *err = "socket path too long"; close(fd); return false; }
    strcpy(a.sun_path, p.c_str());
    timeouts(fd, timeout_s);
    if (connect(fd, reinterpret_cast<struct sockaddr*>(&a), sizeof a) != 0) { *err = std::string("connect: ") + strerror(errno); close(fd); return false; }
  } else {
    use_tls = endpoint.rfind("https://", 0) == 0;
    std::string rest = endpoint.rfind("http://", 0) == 0 ? endpoint.substr(7) : use_tls ? endpoint.substr(8) : endpoint;
    while (!rest.empty() && rest.back() == '/') rest.pop_back();
    size_t c = rest.rfind(':');
    std::string host = rest.substr(0, c), port = c == std::string::npos ? (use_tls ? "443" : "80") : rest.substr(c + 1);
    if (host.size() > 1 && host.front() == '[') host = host.substr(1, host.size() - 2);
    hostheader = rest;
    tls_host = host;
    struct addrinfo hints, *res = nullptr;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) { *err = "cannot resolve " + host; return false; }
    fd = socket(res->ai_family, SOCK_STREAM, 0);
    timeouts(fd, timeout_s);
    if (fd < 0 || !connect_within(fd, res->ai_addr, res->ai_addrlen, timeout_s)) {
      *err = std::string("connect: ") + strerror(errno);
      freeaddrinfo(res);
      if (fd >= 0) close(fd);
      return false;
    }
    freeaddrinfo(res);
  }
  std::ostringstream rq;
  rq << method << " " << path << " HTTP/1.1\r\nHost: " << hostheader << "\r\nConnection: close\r\nContent-Length: " << body.size() << "\r\n";
  for (const auto& kv : headers) rq << kv.first << ": " << kv.second << "\r\n";
  rq << "\r\n";
  std::unique_ptr<TlsConn> tc;
  Io io{fd, nullptr};
  if (use_tls) {
    tc = tls_connect(g_client_tls, fd, tls_host, err);
    if (!tc) { close(fd); return false; }
    io.tls = tc.get();
  }
  bool ok = send_all(io, rq.str()) && send_all(io, body);
  std::string head, rest;
  if (!ok || !read_all_headers(io, &head, &rest)) { *err = "connection failed"; tc.reset(); close(fd); return false; }
  std::istringstream is(head);
  std::string line, ver;
  std::getline(is, line);
  std::istringstream sl(line);
  sl >> ver >> out->status;
  out->headers.clear();
  size_t want = std::string::npos;
  while (std::getline(is, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t c = line.find(':');
    if (c == std::string::npos) continue;
    std::string v = line.substr(c + 1);
    v.erase(0, v.find_first_not_of(" \t"));
    out->headers[lower(line.substr(0, c))] = v;
  }
  if (out->headers.count("content-length")) want = static_cast<size_t>(atoll(out->headers["content-length"].c_str()));
  if (method == "HEAD") want = 0;   // the length of the object, not a body
  if (sink && out->status == 200) {   // streamed: never more than a piece in memory
    out->body.clear();
    size_t got = 0;
    bool good = true;
    auto push = [&](const char* p, size_t n) {
      if (want != std::string::npos && got + n > want) n = want - got;
      got += n;
      if (n && good && !(*sink)(p, n)) good = false;
    };
    push(rest.data(), rest.size());
    char tmp[65536];
    while (good && (want == std::string::npos || got < want)) {
      ssize_t n = io.rd(tmp, want == std::string::npos ? sizeof tmp : std::min(sizeof tmp, want - got));
      if (n <= 0) break;
      push(tmp, static_cast<size_t>(n));
    }
    out->ctype = out->headers.count("content-type") ? out->headers["content-type"] : "";
    tc.reset();
    close(fd);
    if (!good) { *err = "the receiver stopped the transfer"; return false; }
    if (want != std::string::npos && got < want) { *err = "connection closed after " + std::to_string(got) + " of " + std::to_string(want) + " bytes"; return false; }
    return true;
  }
  out->body = rest;
  if (want != std::string::npos) { if (out->body.size() < want) read_body(io, want, &out->body); out->body.resize(std::min(out->body.size(), want)); }
  else { char tmp[65536]; ssize_t n; while ((n = io.rd(tmp, sizeof tmp)) > 0) out->body.append(tmp, static_cast<size_t>(n)); }
  out->ctype = out->headers.count("content-type") ? out->headers["content-type"] : "";
  tc.reset();
  close(fd);
  return true;
}

}  // namespace farmd
