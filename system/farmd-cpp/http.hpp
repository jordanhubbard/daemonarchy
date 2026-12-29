// SPDX-License-Identifier: BSD-2-Clause
// Minimal HTTP/1.1 server and client over POSIX sockets (TCP and unix). One request per connection.
#pragma once
#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <thread>

#include "tls.hpp"

namespace farmd {

struct Request {
  std::string method, path, body;
  std::map<std::string, std::string> query, headers;  // header names lower-case
  // Set only by the server for a unix-socket connection, from the kernel's peer credentials; never from anything the client sends.
  bool unix_peer = false;
  long peer_uid = -1, peer_gid = -1;
  std::string header(const std::string& k) const { auto it = headers.find(k); return it == headers.end() ? "" : it->second; }
};

struct Response {
  int status = 200;
  std::string body, ctype = "application/json";
  // Server only: send this file as the body (Content-Length from its size), read and written in 64 KiB pieces: a shard of 100 MB never sits in memory.
  // `body` is ignored when it is set. A file that cannot be opened answers 404.
  std::string body_file;
  std::map<std::string, std::string> headers;
  // Server only: an open-ended body (Server-Sent Events). Headers are sent without Content-Length, then `stream` runs on the connection's thread and calls
  // the writer it is given for each piece; the writer returns false when the peer is gone or did not read within the send timeout (30 s). `body` is ignored.
  std::function<void(const std::function<bool(const std::string&)>&)> stream;
};

using Handler = std::function<Response(const Request&)>;

class HttpServer {
 public:
  explicit HttpServer(Handler h, size_t max_body = 4 << 20) : handler_(std::move(h)), max_body_(max_body) {}
  ~HttpServer() { stop(); }
  // spec: "HOST:PORT" (port 0 picks one) or, with unix=true, a socket path (mode 0600). Returns false and sets *err on failure.
  bool listen_tcp(const std::string& spec, std::string* err);
  // mode is 0600 or 0660 (group-restricted, needs group); the socket is owned by the user farmd runs as (root on a host service).
  bool listen_unix(const std::string& path, std::string* err, int mode = 0600, const std::string& group = "");
  int port() const { return port_; }
  // Serve TLS on the TCP listener (the unix socket stays plaintext). Call before start().
  void set_tls(std::unique_ptr<TlsServer> t) { tls_ = std::move(t); }
  void start();  // accept loop in a background thread
  void stop();

 private:
  void serve_conn(int fd);
  Handler handler_;
  size_t max_body_;
  int fd_ = -1, port_ = 0;
  std::string unix_path_;
  std::atomic<bool> stop_{false};
  std::atomic<int> active_{0};
  std::thread th_;
  std::unique_ptr<TlsServer> tls_;
};

// Client. endpoint: "http://host:port", "https://host:port" (options from set_client_tls, default TlsClientOptions::from_env()) or "unix:/path". Returns false with *err on a transport failure.
// With a `sink`, the body of a 200 answer is passed to it piece by piece instead of being collected in out->body (which stays empty); the sink returns false to
// stop (the call then fails). Any other status is collected as usual, so an error text can be read.
using BodySink = std::function<bool(const char*, size_t)>;
bool http_request(const std::string& endpoint, const std::string& method, const std::string& path,
                  const std::map<std::string, std::string>& headers, const std::string& body, Response* out, std::string* err,
                  int timeout_s = 30, const BodySink* sink = nullptr);

void set_client_tls(const TlsClientOptions& o);

std::string url_decode(const std::string& s);
std::string url_encode(const std::string& s);

}  // namespace farmd
