// SPDX-License-Identifier: BSD-2-Clause
// Optional TLS and mutual TLS over an already connected socket (OpenSSL). Off unless configured.
#pragma once
#include <sys/types.h>

#include <memory>
#include <string>

namespace farmd {

struct TlsServerOptions {
  std::string cert, key;  // PEM chain and key
  std::string client_ca;  // when set, a client certificate signed by it is required (mutual TLS)
};

struct TlsClientOptions {
  std::string ca_file;                  // trust anchor; empty: the system store
  std::string cert, key;                // client certificate for mutual TLS
  bool insecure = false;                // do not verify the server certificate
  static TlsClientOptions from_env();   // FARMD_CA_FILE, FARMD_CLIENT_CERT, FARMD_CLIENT_KEY, FARMD_TLS_INSECURE=1
};

// One TLS session on a connected fd; the fd stays owned by the caller.
class TlsConn {
 public:
  virtual ~TlsConn() = default;
  virtual ssize_t read(void* buf, size_t n) = 0;
  virtual ssize_t write(const void* buf, size_t n) = 0;
};

class TlsServer {
 public:
  virtual ~TlsServer() = default;
  virtual std::unique_ptr<TlsConn> accept(int fd) = 0;  // nullptr when the handshake fails
};

bool tls_built();  // false when farmd was built without OpenSSL
std::unique_ptr<TlsServer> tls_server(const TlsServerOptions& o, std::string* err);
std::unique_ptr<TlsConn> tls_connect(const TlsClientOptions& o, int fd, const std::string& host, std::string* err);

}  // namespace farmd
