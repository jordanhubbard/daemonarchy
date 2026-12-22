// http(s) package sources: a small HTTP/1.1 GET client (Connection: close, Content-Length or chunked bodies, a few redirects).
// https needs TLS: built with DNIX_TLS (in-tree OpenSSL, FreeBSD builds) the peer certificate and host name are always checked;
// without it an https source is refused. TLS is only transport, sets are still verified by signature.
#pragma once
#include <string>

#include "dist.h"

namespace dnix {

bool tls_supported();                         // true when built with DNIX_TLS
void set_ca_file(const std::string &path);    // trust anchors for https (default: the system's)

struct Url {
  std::string scheme, host, port, path;       // path always begins with '/'
  static Url parse(const std::string &s);     // throws Error
};

class HttpSource : public Source {
 public:
  explicit HttpSource(std::string base);      // "http(s)://host[:port][/prefix]"
  Bytes get(const std::string &rel, size_t limit) override;
  std::string name() const override { return base_; }

 private:
  std::string base_;
  Url url_;
};

}  // namespace dnix
