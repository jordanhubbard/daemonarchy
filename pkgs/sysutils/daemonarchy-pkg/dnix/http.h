// http(s) package sources: an HTTP/1.1 GET client with persistent keep-alive connection pooling, Content-Length or chunked
// bodies, and bounded redirects. https needs TLS: built with DNIX_TLS (in-tree OpenSSL, FreeBSD builds) the peer certificate and
// host name are always checked and trust anchors are parsed once per source; without it an https source is refused. TLS is only
// transport, sets are still verified by signature.
#pragma once
#include <memory>
#include <mutex>
#include <string>
#include <vector>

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
  ~HttpSource() override;
  Bytes get(const std::string &rel, size_t limit) override;
  std::string name() const override { return base_; }

 private:
  struct Pool;
  std::string base_;
  Url url_;
  std::unique_ptr<Pool> pool_;
};

}  // namespace dnix
