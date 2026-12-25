// Tests of the http(s) sources: a loopback server (plain, and TLS when built with DNIX_TLS) serves testdata/dist, and the
// client fetches, verifies and unpacks the signed set through it. The TLS certificate is made at run time; no key is stored.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <thread>

#include "dist.h"
#include "http.h"

#ifdef DNIX_TLS
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#endif

namespace fs = std::filesystem;
using namespace dnix;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                       \
  do {                                                                    \
    checks++;                                                             \
    if (!(cond)) {                                                        \
      failures++;                                                         \
      fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                     \
  } while (0)

static bool throws(const std::function<void()> &f, const std::string &needle = "") {
  try {
    f();
  } catch (const std::exception &e) {
    if (needle.empty() || std::string(e.what()).find(needle) != std::string::npos) return true;
    fprintf(stderr, "  threw '%s', wanted '%s'\n", e.what(), needle.c_str());
  }
  return false;
}
static std::string slurp(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
static std::string trim(std::string s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}

static std::string testdata;

// ---- a tiny server: one request per connection (or keep-alive when asked); the behaviour is chosen by the path prefix
class Server {
 public:
  explicit Server(const std::string &dir, void *tls_ctx = nullptr, bool keep_alive = false)
      : dir_(dir), ctx_(tls_ctx), keep_alive_(keep_alive) {
    (void)ctx_;
    fd_ = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd_, (sockaddr *)&a, sizeof a) || listen(fd_, 32)) { perror("server"); exit(2); }
    socklen_t l = sizeof a;
    getsockname(fd_, (sockaddr *)&a, &l);
    port_ = ntohs(a.sin_port);
    th_ = std::thread([this] { loop(); });
  }
  ~Server() {
    stop_ = true;   // accept() is not woken by shutdown() everywhere: connect to ourselves
    int w = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons((uint16_t)port_);
    connect(w, (sockaddr *)&a, sizeof a);
    close(w);
    th_.join();
    close(fd_);
  }
  int port() const { return port_; }
  std::atomic<int> requests{0};
  std::atomic<int> accepts{0};

 private:
  std::string dir_;
  void *ctx_;
  bool keep_alive_ = false;
  int fd_ = -1, port_ = 0;
  std::atomic<bool> stop_{false};
  std::thread th_;

  void loop() {
    while (!stop_) {
      int c = accept(fd_, nullptr, nullptr);
      if (c < 0) break;
      if (stop_) { close(c); break; }
      accepts++;
      serve(c);
    }
  }

  struct Io {
    int fd;
#ifdef DNIX_TLS
    SSL *ssl = nullptr;
#endif
    bool ok = true;
    size_t rd(char *b, size_t n) {
#ifdef DNIX_TLS
      if (ssl) { int r = SSL_read(ssl, b, (int)n); return r > 0 ? (size_t)r : 0; }
#endif
      ssize_t r = recv(fd, b, n, 0);
      return r > 0 ? (size_t)r : 0;
    }
    void wr(const std::string &s) {
      size_t off = 0;
      while (off < s.size() && ok) {
#ifdef DNIX_TLS
        if (ssl) { int r = SSL_write(ssl, s.data() + off, (int)(s.size() - off)); if (r <= 0) { ok = false; break; } off += (size_t)r; continue; }
#endif
        ssize_t r = send(fd, s.data() + off, s.size() - off, 0);
        if (r <= 0) { ok = false; break; }
        off += (size_t)r;
      }
    }
  };

  void serve(int c) {
    Io io{c};
#ifdef DNIX_TLS
    if (ctx_) {
      io.ssl = SSL_new((SSL_CTX *)ctx_);
      SSL_set_fd(io.ssl, c);
      if (SSL_accept(io.ssl) != 1) { SSL_free(io.ssl); close(c); return; }   // the client refused our certificate
    }
#endif
    std::string buf_in;
    char b[4096];
    while (!stop_ && io.ok) {
      while (buf_in.find("\r\n\r\n") == std::string::npos) {
        size_t n = io.rd(b, sizeof b);
        if (!n) { io.ok = false; break; }
        buf_in.append(b, n);
      }
      if (!io.ok) break;
      size_t hdr_end = buf_in.find("\r\n\r\n");
      std::string req = buf_in.substr(0, hdr_end + 4);
      buf_in.erase(0, hdr_end + 4);
      requests++;
      std::string path = req.substr(req.find(' ') + 1);
      path = path.substr(0, path.find(' '));
      const char *conn_hdr = keep_alive_ ? "Connection: keep-alive\r\n" : "Connection: close\r\n";
      auto reply = [&](const std::string &status, const std::string &extra, const std::string &body) {
        io.wr("HTTP/1.1 " + status + "\r\n" + extra + conn_hdr + "\r\n" + body);
      };
      auto cl = [](const std::string &body) { return "Content-Length: " + std::to_string(body.size()) + "\r\n"; };
      if (path == "/ping") reply("200 OK", cl("pong"), "pong");
      else if (path == "/chunked") {
        std::string body;
        for (const char *piece : {"hello ", "chunked ", "world"}) {
          char h[32];
          snprintf(h, sizeof h, "%zx\r\n", strlen(piece));
          body += h + std::string(piece) + "\r\n";
        }
        body += "0\r\n\r\n";
        reply("200 OK", "Transfer-Encoding: chunked\r\n", body);
      } else if (path == "/short") {
        io.wr("HTTP/1.1 200 OK\r\nContent-Length: 100\r\nConnection: close\r\n\r\nonly a few");
        break;
      } else if (path == "/big") reply("200 OK", cl(std::string(5000, 'x')), std::string(5000, 'x'));
      else if (path == "/gone") reply("404 Not Found", cl(""), "");
      else if (path == "/boom") reply("500 Oops", cl(""), "");
      else if (path == "/redirect") reply("302 Found", "Location: /ping\r\n" + cl(""), "");
      else if (path == "/loop") reply("302 Found", "Location: /loop\r\n" + cl(""), "");
      else if (path == "/downgrade") reply("302 Found", "Location: http://localhost:1/ping\r\n" + cl(""), "");
      else if (path.rfind("/dist/", 0) == 0) {
        std::string f = dir_ + path.substr(5);
        if (path.find("..") != std::string::npos || !fs::is_regular_file(f)) reply("404 Not Found", cl(""), "");
        else { std::string body = slurp(f); reply("200 OK", cl(body), body); }
      } else reply("404 Not Found", cl(""), "");
      if (!keep_alive_) break;
    }
#ifdef DNIX_TLS
    if (io.ssl) { SSL_shutdown(io.ssl); SSL_free(io.ssl); }
#endif
    close(c);
  }
};

static std::string tmpdir() {
  std::string t = (getenv("TEST_TMPDIR") ? std::string(getenv("TEST_TMPDIR")) : std::string("/tmp")) + "/http_test.XXXXXX";
  std::vector<char> b(t.begin(), t.end());
  b.push_back(0);
  if (!mkdtemp(b.data())) { perror("mkdtemp"); exit(2); }
  return b.data();
}

static void test_url() {
  Url u = Url::parse("https://example.org/a/b");
  CHECK(u.scheme == "https" && u.host == "example.org" && u.port == "443" && u.path == "/a/b");
  u = Url::parse("http://h:8080");
  CHECK(u.port == "8080" && u.path == "/");
  u = Url::parse("http://[::1]:9/x");
  CHECK(u.host == "::1" && u.port == "9" && u.path == "/x");
  CHECK(throws([] { Url::parse("ftp://h/"); }));
  CHECK(throws([] { Url::parse("http://u:p@h/"); }, "credentials"));
  CHECK(throws([] { Url::parse("http:///x"); }));
  CHECK(throws([] { Url::parse("http://h:8x/"); }, "bad port"));
  CHECK(throws([] { Url::parse("nonsense"); }));
}

static void test_plain() {
  std::string dir = testdata + "/dist", set = trim(slurp(testdata + "/SET")), key = trim(slurp(testdata + "/KEY"));
  Server srv(dir);
  std::string base = "http://127.0.0.1:" + std::to_string(srv.port());
  HttpSource h(base);
  CHECK(h.name() == base);
  auto text = [&](const char *p) { Bytes b = h.get(p, 1 << 20); return std::string(b.begin(), b.end()); };
  CHECK(text("ping") == "pong");
  CHECK(text("chunked") == "hello chunked world");
  CHECK(text("redirect") == "pong");
  CHECK(throws([&] { h.get("gone", 100); }, "404"));
  { bool nf = false; try { h.get("gone", 100); } catch (const NotFound &) { nf = true; } CHECK(nf); }
  CHECK(throws([&] { h.get("boom", 100); }, "HTTP 500"));
  CHECK(throws([&] { h.get("short", 1000); }, "shorter than"));
  CHECK(throws([&] { h.get("big", 1000); }, "larger than"));
  CHECK(throws([&] { h.get("loop", 100); }, "too many redirects"));
  HttpSource dead("http://127.0.0.1:1");
  CHECK(throws([&] { dead.get("ping", 10); }));

  // the whole client path over http: verify, unpack, and the same tree as from a directory
  Keys keys = Keys::parse({key});
  Sources src({base + "/dist"});
  UnpackResult r = unpack(set, src, "", &keys, nullptr);
  CHECK(r.paths == 3 && r.chunks >= 3);
  std::string tmp = tmpdir(), store = tmp + "/store";
  UnpackResult u = unpack(set, src, store, &keys, nullptr);
  CHECK(u.paths == 3);
  UnpackResult u2 = unpack(set, src, store, &keys, nullptr);
  CHECK(u2.paths == 0 && u2.skipped == 3);
  // a server that is down is skipped for the directory next to it
  Sources two({"http://127.0.0.1:1/dist", dir});
  CHECK(unpack(set, two, "", &keys, nullptr).paths == 3 && !two.failures.empty());
  // https is refused with a reason when there is no TLS
  if (!tls_supported()) CHECK(throws([] { HttpSource x("https://localhost/"); }, "no TLS"));
  std::error_code ec;
  for (auto &e : fs::recursive_directory_iterator(tmp, ec)) fs::permissions(e.path(), fs::perms::owner_all, fs::perm_options::add, ec);
  fs::remove_all(tmp, ec);
}

#ifdef DNIX_TLS
static EVP_PKEY *make_key() { return EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "P-256"); }
static X509 *make_cert(EVP_PKEY *k, const char *dns) {
  X509 *x = X509_new();
  X509_set_version(x, 2);
  ASN1_INTEGER_set(X509_get_serialNumber(x), 1);
  X509_gmtime_adj(X509_getm_notBefore(x), -3600);
  X509_gmtime_adj(X509_getm_notAfter(x), 24 * 3600);
  X509_set_pubkey(x, k);
  X509_NAME *n = X509_get_subject_name(x);
  X509_NAME_add_entry_by_txt(n, "CN", MBSTRING_ASC, (const unsigned char *)"dnix test", -1, -1, 0);
  X509_set_issuer_name(x, n);
  X509V3_CTX c;
  X509V3_set_ctx_nodb(&c);
  X509V3_set_ctx(&c, x, x, nullptr, nullptr, 0);
  std::string v = std::string("DNS:") + dns;
  X509_EXTENSION *e = X509V3_EXT_conf_nid(nullptr, &c, NID_subject_alt_name, v.c_str());
  X509_add_ext(x, e, -1);
  X509_EXTENSION_free(e);
  X509_sign(x, k, EVP_sha256());
  return x;
}
static SSL_CTX *server_ctx(EVP_PKEY *k, X509 *x) {
  SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
  SSL_CTX_use_certificate(ctx, x);
  SSL_CTX_use_PrivateKey(ctx, k);
  return ctx;
}
static void write_pem(const std::string &p, X509 *x) {
  FILE *f = fopen(p.c_str(), "w");
  PEM_write_X509(f, x);
  fclose(f);
}

static void test_tls() {
  CHECK(tls_supported());
  std::string dir = testdata + "/dist", set = trim(slurp(testdata + "/SET")), key = trim(slurp(testdata + "/KEY"));
  std::string tmp = tmpdir();
  EVP_PKEY *k = make_key(), *k2 = make_key();
  X509 *x = make_cert(k, "localhost"), *other = make_cert(k2, "localhost");
  write_pem(tmp + "/ca.pem", x);
  write_pem(tmp + "/other.pem", other);
  SSL_CTX *ctx = server_ctx(k, x);
  Server srv(dir, ctx);
  std::string port = std::to_string(srv.port());

  set_ca_file(tmp + "/ca.pem");
  {
    HttpSource h("https://localhost:" + port);
    Bytes b = h.get("ping", 100);
    CHECK(std::string(b.begin(), b.end()) == "pong");
    b = h.get("chunked", 100);
    CHECK(std::string(b.begin(), b.end()) == "hello chunked world");
    CHECK(throws([&] { h.get("gone", 100); }, "404"));
    CHECK(throws([&] { h.get("downgrade", 100); }, "https to http"));
    Keys keys = Keys::parse({key});
    Sources src({"https://localhost:" + port + "/dist"});
    CHECK(unpack(set, src, "", &keys, nullptr).paths == 3);
  }
  {   // the name in the certificate must match the host asked for
    HttpSource h("https://127.0.0.1:" + port);
    CHECK(throws([&] { h.get("ping", 100); }, "certificate"));
  }
  set_ca_file(tmp + "/other.pem");   // a certificate nobody trusts
  {
    HttpSource h("https://localhost:" + port);
    CHECK(throws([&] { h.get("ping", 100); }, "certificate"));
  }
  set_ca_file(tmp + "/missing.pem");
  {
    HttpSource h("https://localhost:" + port);
    CHECK(throws([&] { h.get("ping", 100); }));
  }
  set_ca_file("");
  {   // a plain connection to a TLS port and a TLS client against a plain server both fail cleanly
    HttpSource h("http://localhost:" + port);
    CHECK(throws([&] { h.get("ping", 100); }));
  }
  SSL_CTX_free(ctx);
  EVP_PKEY_free(k); EVP_PKEY_free(k2); X509_free(x); X509_free(other);
  std::error_code ec;
  fs::remove_all(tmp, ec);
}
#endif

static void test_keep_alive() {
  std::string dir = testdata + "/dist";
  Server srv(dir, nullptr, true);
  std::string base = "http://127.0.0.1:" + std::to_string(srv.port());
  {
    HttpSource ka(base);
    for (int i = 0; i < 4; i++) {
      Bytes b = ka.get("ping", 1 << 20);
      CHECK(std::string(b.begin(), b.end()) == "pong");
    }
    Bytes ch = ka.get("chunked", 1 << 20);
    CHECK(std::string(ch.begin(), ch.end()) == "hello chunked world");
  }
  CHECK(srv.requests.load() == 5 && srv.accepts.load() == 1);   // 5 HTTP requests reused 1 TCP connection
}

int main() {
  const char *src = getenv("TEST_SRCDIR");
  testdata = src ? std::string(src) + "/_main/pkgs/sysutils/daemonarchy-pkg/dnix/testdata" : "testdata";
  test_url();
  test_plain();
  test_keep_alive();
#ifdef DNIX_TLS
  test_tls();
#else
  printf("(built without TLS: the https tests are not run)\n");
#endif
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
