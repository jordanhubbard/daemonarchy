// SPDX-License-Identifier: BSD-2-Clause
#include "tls.hpp"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <cstdlib>

#ifdef FARMD_TLS
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#endif

namespace farmd {

TlsClientOptions TlsClientOptions::from_env() {
  TlsClientOptions o;
  if (const char* v = getenv("FARMD_CA_FILE")) o.ca_file = v;
  if (const char* v = getenv("FARMD_CLIENT_CERT")) o.cert = v;
  if (const char* v = getenv("FARMD_CLIENT_KEY")) o.key = v;
  if (const char* v = getenv("FARMD_TLS_INSECURE")) o.insecure = std::string(v) == "1";
  return o;
}

#ifdef FARMD_TLS
namespace {

std::string ssl_error(const std::string& what) {
  unsigned long e = ERR_get_error();
  char b[256] = "";
  if (e) ERR_error_string_n(e, b, sizeof b);
  ERR_clear_error();
  return what + (b[0] ? ": " + std::string(b) : "");
}

class Conn : public TlsConn {
 public:
  explicit Conn(SSL* s) : s_(s) {}
  ~Conn() override { SSL_shutdown(s_); SSL_free(s_); }
  ssize_t read(void* buf, size_t n) override { return SSL_read(s_, buf, static_cast<int>(n > 1 << 30 ? 1 << 30 : n)); }
  ssize_t write(const void* buf, size_t n) override { return SSL_write(s_, buf, static_cast<int>(n > 1 << 30 ? 1 << 30 : n)); }

 private:
  SSL* s_;
};

class Server : public TlsServer {
 public:
  explicit Server(SSL_CTX* c) : c_(c) {}
  ~Server() override { SSL_CTX_free(c_); }
  std::unique_ptr<TlsConn> accept(int fd) override {
    SSL* s = SSL_new(c_);
    if (!s) return nullptr;
    SSL_set_fd(s, fd);
    if (SSL_accept(s) != 1) { ERR_clear_error(); SSL_free(s); return nullptr; }
    return std::unique_ptr<TlsConn>(new Conn(s));
  }

 private:
  SSL_CTX* c_;
};

}  // namespace

bool tls_built() { return true; }

std::unique_ptr<TlsServer> tls_server(const TlsServerOptions& o, std::string* err) {
  SSL_CTX* c = SSL_CTX_new(TLS_server_method());
  if (!c) { *err = ssl_error("tls: context"); return nullptr; }
  SSL_CTX_set_min_proto_version(c, TLS1_2_VERSION);
  if (SSL_CTX_use_certificate_chain_file(c, o.cert.c_str()) != 1) { *err = ssl_error("tls: cannot load certificate " + o.cert); SSL_CTX_free(c); return nullptr; }
  if (SSL_CTX_use_PrivateKey_file(c, o.key.c_str(), SSL_FILETYPE_PEM) != 1) { *err = ssl_error("tls: cannot load key " + o.key); SSL_CTX_free(c); return nullptr; }
  if (SSL_CTX_check_private_key(c) != 1) { *err = ssl_error("tls: key does not match certificate"); SSL_CTX_free(c); return nullptr; }
  if (!o.client_ca.empty()) {
    if (SSL_CTX_load_verify_locations(c, o.client_ca.c_str(), nullptr) != 1) { *err = ssl_error("tls: cannot load client_ca " + o.client_ca); SSL_CTX_free(c); return nullptr; }
    SSL_CTX_set_verify(c, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, nullptr);
  }
  return std::unique_ptr<TlsServer>(new Server(c));
}

std::unique_ptr<TlsConn> tls_connect(const TlsClientOptions& o, int fd, const std::string& host, std::string* err) {
  SSL_CTX* c = SSL_CTX_new(TLS_client_method());
  if (!c) { *err = ssl_error("tls: context"); return nullptr; }
  SSL_CTX_set_min_proto_version(c, TLS1_2_VERSION);
  bool ok = true;
  if (!o.ca_file.empty()) ok = SSL_CTX_load_verify_locations(c, o.ca_file.c_str(), nullptr) == 1;
  else ok = SSL_CTX_set_default_verify_paths(c) == 1;
  if (!ok) { *err = ssl_error("tls: cannot load trust anchors"); SSL_CTX_free(c); return nullptr; }
  if (!o.cert.empty()) {
    if (SSL_CTX_use_certificate_chain_file(c, o.cert.c_str()) != 1 ||
        SSL_CTX_use_PrivateKey_file(c, (o.key.empty() ? o.cert : o.key).c_str(), SSL_FILETYPE_PEM) != 1) {
      *err = ssl_error("tls: cannot load client certificate"); SSL_CTX_free(c); return nullptr;
    }
  }
  SSL_CTX_set_verify(c, o.insecure ? SSL_VERIFY_NONE : SSL_VERIFY_PEER, nullptr);
  SSL* s = SSL_new(c);
  SSL_CTX_free(c);  // the session holds a reference
  if (!s) { *err = ssl_error("tls: session"); return nullptr; }
  SSL_set_fd(s, fd);
  unsigned char ip[16];
  bool is_ip = inet_pton(AF_INET, host.c_str(), ip) == 1 || inet_pton(AF_INET6, host.c_str(), ip) == 1;
  if (!is_ip) SSL_set_tlsext_host_name(s, host.c_str());
  if (!o.insecure) { if (is_ip) X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(s), host.c_str()); else SSL_set1_host(s, host.c_str()); }
  if (SSL_connect(s) != 1) { *err = ssl_error("tls: handshake with " + host + " failed"); SSL_free(s); return nullptr; }
  return std::unique_ptr<TlsConn>(new Conn(s));
}

#else

bool tls_built() { return false; }
std::unique_ptr<TlsServer> tls_server(const TlsServerOptions&, std::string* err) { *err = "tls: farmd was built without TLS support"; return nullptr; }
std::unique_ptr<TlsConn> tls_connect(const TlsClientOptions&, int, const std::string&, std::string* err) { *err = "tls: farmd was built without TLS support"; return nullptr; }

#endif

}  // namespace farmd
