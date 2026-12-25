// Package caches on the local link (CACHE-001, docs/roadmap/package-cache-design.md): the read-only server that hands package content to LAN peers
// (was scripts/peer-serve.py) and the DNS-SD discovery of such servers (was scripts/peer-discover.py). The verified fetcher (scripts/peer-fetch.py) is
// retired: the dnix HttpSource is the bounded reader and every object is checked against its digest by dnix whichever source delivered it.
#pragma once
#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace bt {

struct ServeOptions {
  std::string store;                                          // catalogue families: <store>/<family>/<digest>
  std::map<std::string, std::set<std::string>> catalogue;    // family -> digests the operator has verified
  std::string dist_store;                                     // DIST-001 object store served under /chunks, /paths and /sets (with dist_sets)
  std::vector<std::string> dist_sets;                         // set digests whose reachable manifests and chunks are served
  std::string host = "127.0.0.1";
  int port = 0;
  int max_clients = 8;                                        // further requests get 503
  long rate = 0;                                              // bytes per second per transfer, 0: unlimited
};

// `GET /<family>/<digest>` returns <store>/<family>/<digest> and nothing else, only when the digest is in the catalogue AND the file exists AND its
// SHA-256 still matches. DIST-001 objects are served by route (`/chunks/<sha256>`, `/paths/<sha256>`, `/sets/<sha256>`) and by store name
// (`/chunks/<aa>/<sha256>.zst`, `/paths/<sha256>.json`, `/sets/<sha256>.json`: what dnix's HttpSource asks for): a chunk only after it decompresses to the
// bytes of the digest and size its path manifest records, a manifest only if it still hashes to its name. No listing, no write, no other path.
class PeerServer {
 public:
  explicit PeerServer(const ServeOptions &o);   // loads and checks the catalogue (throws Fail on a tampered manifest) and binds
  ~PeerServer();
  int port() const { return port_; }
  void run();                                   // accept loop; returns after stop()
  void start();                                 // run() on a thread
  void stop();

 private:
  void handle(int fd);
  bool dist_body(const std::string &family, const std::string &digest, std::string *body);
  ServeOptions o_;
  std::string store_real_, dist_real_;
  std::set<std::string> dist_sets_, dist_paths_;
  std::map<std::string, long> chunk_size_;
  int listen_fd_ = -1, port_ = 0;
  std::atomic<int> active_{0};
  std::atomic<bool> stopping_{false};
  std::thread thread_;
};

// avahi-browse -rtpk output -> peers; select() keeps those that speak this version and hold the family.
struct Peer { std::string address; int port = 0; int version = 4; std::map<std::string, std::string> txt; };
std::vector<Peer> parse_browse(const std::string &text);
std::vector<std::string> select_peers(const std::vector<Peer> &peers, const std::string &family);   // base URLs, IPv4 first, at most 16; throws Fail for a bad family
std::vector<std::string> discover_peers(const std::string &family, int timeout_ms = 3000);          // any failure of the browser: no peers
std::vector<std::string> advertise_command(int port, const std::vector<std::string> &families, const std::string &name = "daemonarchy-cache");

int serve_main(const std::vector<std::string> &args);
int discover_main(const std::vector<std::string> &args);

}  // namespace bt
