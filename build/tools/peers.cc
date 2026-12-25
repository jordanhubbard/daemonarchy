#include "build/tools/peers.h"

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <unistd.h>
#include <zstd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <tuple>
#include <iostream>
#include <regex>

#include "build/tools/distlib.h"
#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/dist.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace bt {
namespace {

const std::regex kFamily("[A-Za-z0-9][A-Za-z0-9._-]{0,127}"), kDigest("[0-9a-f]{64}");
constexpr size_t kBlock = 1 << 16;

std::string file_sha256(const std::string &path) {
  std::string data = read_file(path);
  return sha256_hex_of(data);
}

void send_all(int fd, const std::string &s) {
  size_t off = 0;
  while (off < s.size()) {
    ssize_t n = send(fd, s.data() + off, s.size() - off, MSG_NOSIGNAL);
    if (n <= 0) return;
    off += (size_t)n;
  }
}

void refuse(int fd, int code) {
  const char *text = code == 404 ? "Not Found" : code == 405 ? "Method Not Allowed" : code == 503 ? "Service Unavailable" : "Bad Request";
  send_all(fd, "HTTP/1.1 " + std::to_string(code) + " " + text + "\r\nServer: daemonarchy-cache\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
}

}  // namespace

PeerServer::PeerServer(const ServeOptions &o) : o_(o) {
  char buf[4096];
  store_real_ = realpath(o.store.c_str(), buf) ? buf : o.store;
  if (!o.dist_store.empty()) {
    dist_real_ = realpath(o.dist_store.c_str(), buf) ? buf : o.dist_store;
    // read the set manifests and what they list; every manifest is checked against its digest and canonical form, so a tampered one stops the server
    dnix::Sources src({dist_real_});
    for (const auto &sd : o.dist_sets) {
      if (!std::regex_match(sd, kDigest)) throw Fail("bad set digest '" + sd + "'");
      dnix::Json sm = src.manifest("sets", sd);
      dist_sets_.insert(sd);
      for (const auto &pd : sm.at("paths").a) {
        dnix::Json pm = src.manifest("paths", pd.s);
        dist_paths_.insert(pd.s);
        for (const auto &c : pm.at("chunks").a) chunk_size_[c.a[0].s] = (long)c.a[1].i;
      }
    }
  }
  listen_fd_ = socket(AF_INET, SOCK_STREAM, 0);
  if (listen_fd_ < 0) throw Fail("socket: " + std::string(strerror(errno)));
  int one = 1;
  setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons((uint16_t)o.port);
  if (inet_pton(AF_INET, o.host.c_str(), &a.sin_addr) != 1) throw Fail("bad host " + o.host);
  if (bind(listen_fd_, (sockaddr *)&a, sizeof a) != 0 || listen(listen_fd_, 64) != 0) throw Fail("bind " + o.host + ": " + std::string(strerror(errno)));
  socklen_t len = sizeof a;
  getsockname(listen_fd_, (sockaddr *)&a, &len);
  port_ = ntohs(a.sin_port);
}

PeerServer::~PeerServer() {
  stop();
  if (listen_fd_ >= 0) close(listen_fd_);
}

void PeerServer::run() {
  while (!stopping_) {
    pollfd p{listen_fd_, POLLIN, 0};
    if (poll(&p, 1, 200) <= 0) continue;
    int fd = accept(listen_fd_, nullptr, nullptr);
    if (fd < 0) continue;
    std::thread([this, fd] { handle(fd); close(fd); }).detach();
  }
}

void PeerServer::start() { thread_ = std::thread([this] { run(); }); }

void PeerServer::stop() {
  stopping_ = true;
  if (thread_.joinable()) thread_.join();
  while (active_ > 0) std::this_thread::sleep_for(std::chrono::milliseconds(5));
}

// The verified bytes of a DIST-001 object, or false. Never reads outside the object store.
bool PeerServer::dist_body(const std::string &family, const std::string &digest, std::string *body) {
  std::string rel;
  if (family == "chunks") {
    if (!chunk_size_.count(digest)) return false;
    rel = "chunks/" + digest.substr(0, 2) + "/" + digest + ".zst";
  } else if ((family == "paths" && dist_paths_.count(digest)) || (family == "sets" && dist_sets_.count(digest))) {
    rel = family + "/" + digest + ".json";
  } else {
    return false;
  }
  std::string path = dist_real_ + "/" + rel;
  char buf[4096];
  struct stat st;
  if (!realpath(path.c_str(), buf) || path != buf || stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return false;
  long limit = family == "chunks" ? chunk_size_[digest] + (chunk_size_[digest] >> 3) + 4096 : 64 << 20;
  if (st.st_size > limit) return false;
  try {
    *body = read_file(path);
    if (family == "chunks") {
      std::string raw((size_t)chunk_size_[digest] + 1, '\0');
      size_t n = ZSTD_decompress(&raw[0], raw.size(), body->data(), body->size());
      if (ZSTD_isError(n) || (long)n != chunk_size_[digest]) return false;
      raw.resize(n);
      if (sha256_hex_of(raw) != digest) return false;
    } else {
      dnix::parse_manifest(*body, digest, family.substr(0, family.size() - 1));   // throws unless the digest and the canonical form hold
    }
  } catch (const std::exception &) {
    return false;   // damaged on disk: not passed on
  }
  return true;
}

void PeerServer::handle(int fd) {
  struct Slot {
    std::atomic<int> &n;
    explicit Slot(std::atomic<int> &a) : n(a) { n++; }
    ~Slot() { n--; }
  } slot(active_);
  std::string req;
  char buf[2048];
  while (req.find("\r\n\r\n") == std::string::npos && req.size() < 8192) {
    pollfd p{fd, POLLIN, 0};
    if (poll(&p, 1, 5000) <= 0) return;
    ssize_t n = recv(fd, buf, sizeof buf, 0);
    if (n <= 0) return;
    req.append(buf, (size_t)n);
  }
  size_t eol = req.find("\r\n");
  if (eol == std::string::npos) return refuse(fd, 400);
  auto parts = split(req.substr(0, eol), ' ');
  if (parts.size() != 3) return refuse(fd, 400);
  if (parts[0] != "GET") return refuse(fd, 405);
  auto seg = split(parts[1], '/');   // "", family, digest  or  "", chunks, aa, digest.zst
  std::string family, digest;
  bool dist_family = false;
  if (seg.size() == 3 && seg[0].empty()) {
    family = seg[1]; digest = seg[2];
  } else if (seg.size() == 4 && seg[0].empty() && seg[1] == "chunks" && ends_with(seg[3], ".zst") && seg[3].size() == 68 && seg[3].compare(0, 2, seg[2]) == 0) {
    family = "chunks"; digest = seg[3].substr(0, 64);   // the store name of a chunk
  } else {
    return refuse(fd, 404);
  }
  if (!o_.dist_store.empty() && (family == "paths" || family == "sets") && ends_with(digest, ".json") && digest.size() == 69) digest = digest.substr(0, 64);   // the store name of a manifest
  dist_family = !o_.dist_store.empty() && (family == "chunks" || family == "paths" || family == "sets");
  if (!std::regex_match(family, kFamily) || !std::regex_match(digest, kDigest)) return refuse(fd, 404);
  if (active_ > o_.max_clients) return refuse(fd, 503);
  std::string body;
  if (dist_family) {
    if (!dist_body(family, digest, &body)) return refuse(fd, 404);
  } else {
    auto allowed = o_.catalogue.find(family);
    if (allowed == o_.catalogue.end() || !allowed->second.count(digest)) return refuse(fd, 404);   // not in a verified catalogue: never served
    std::string path = store_real_ + "/" + family + "/" + digest;
    char rb[4096];
    struct stat st;
    if (!realpath(path.c_str(), rb) || path != rb || stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return refuse(fd, 404);   // a symlink or a missing file
    try {
      if (file_sha256(path) != digest) return refuse(fd, 404);   // the store file is damaged: do not pass it on
      body = read_file(path);
    } catch (const std::exception &) {
      return refuse(fd, 404);
    }
  }
  send_all(fd, "HTTP/1.1 200 OK\r\nServer: daemonarchy-cache\r\nContent-Type: application/octet-stream\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n");
  for (size_t i = 0; i < body.size(); i += kBlock) {
    size_t n = std::min(kBlock, body.size() - i);
    send_all(fd, body.substr(i, n));
    if (o_.rate > 0) std::this_thread::sleep_for(std::chrono::microseconds(1000000L * (long)n / o_.rate));
  }
}

int serve_main(const std::vector<std::string> &args) {
  Opts o = parse_opts(args, {"--dist", "--set", "--host", "--port", "--max-clients", "--rate"}, {});
  if (o.positional.empty() || o.positional.size() > 2) throw Fail("usage: disttool serve STORE [CATALOGUE.json] [--dist DIR --set DIGEST]... [--host H] [--port P]");
  ServeOptions s;
  s.store = o.positional[0];
  if (o.positional.size() > 1) {
    dnix::Json c = dnix::Json::parse(read_file(o.positional[1]));
    for (const auto &kv : c.o) for (const auto &d : kv.second.a) s.catalogue[kv.first].insert(d.s);
  }
  if (o.has("--dist") != o.has("--set")) throw Fail("--dist and --set go together");
  s.dist_store = o.get("--dist");
  s.dist_sets = o.all("--set");
  s.host = o.get("--host", "127.0.0.1");
  if (o.has("--port")) s.port = std::stoi(o.get("--port"));
  if (o.has("--max-clients")) s.max_clients = std::stoi(o.get("--max-clients"));
  if (o.has("--rate")) s.rate = std::stol(o.get("--rate"));
  PeerServer srv(s);
  std::cout << "serving on http://" << s.host << ":" << srv.port() << std::endl;
  srv.run();
  return 0;
}

// ---------------------------------------------------------------- discovery

namespace {

const char *kService = "_daemonarchy-cache._tcp";
const char *kVersion = "1";

std::string unescape_decimal(const std::string &f) {   // avahi's parsable output escapes bytes as \DDD (decimal)
  std::string out;
  for (size_t i = 0; i < f.size(); i++) {
    if (f[i] == '\\' && i + 3 < f.size() + 0 && isdigit((unsigned char)f[i + 1]) && isdigit((unsigned char)f[i + 2]) && isdigit((unsigned char)f[i + 3])) {
      out += (char)std::stoi(f.substr(i + 1, 3));
      i += 3;
    } else {
      out += f[i];
    }
  }
  return out;
}

std::map<std::string, std::string> parse_txt(const std::string &field) {   // a run of double-quoted strings, key=value; the first of a repeated key wins
  std::map<std::string, std::string> out;
  size_t i = 0;
  while ((i = field.find('"', i)) != std::string::npos) {
    std::string item;
    size_t j = i + 1;
    for (; j < field.size() && field[j] != '"'; j++) {
      if (field[j] == '\\' && j + 1 < field.size()) item += field[j++];
      item += field[j];
    }
    i = j + 1;
    std::string u = unescape_decimal(item);
    size_t eq = u.find('=');
    if (eq != std::string::npos && eq > 0) out.emplace(u.substr(0, eq), u.substr(eq + 1));
  }
  return out;
}

}  // namespace

std::vector<Peer> parse_browse(const std::string &text) {
  std::vector<Peer> peers;
  for (const auto &line : splitlines(text)) {
    std::vector<std::string> f;
    size_t b = 0;
    while (f.size() < 9) {   // line.split(";", 9)
      size_t e = line.find(';', b);
      if (e == std::string::npos) break;
      f.push_back(line.substr(b, e - b));
      b = e + 1;
    }
    f.push_back(line.substr(b));
    if (f.size() < 10 || f[0] != "=") continue;
    const std::string &proto = f[2], &stype = f[4], &address = f[7];
    if (stype != kService || (proto != "IPv4" && proto != "IPv6")) continue;
    Peer p;
    unsigned char a4[4], a6[16];
    int version;
    if (inet_pton(AF_INET, address.c_str(), a4) == 1) {
      version = 4;
      if ((a4[0] == 169 && a4[1] == 254) || (a4[0] | a4[1] | a4[2] | a4[3]) == 0 || (a4[0] & 0xf0) == 0xe0) continue;
    } else if (inet_pton(AF_INET6, address.c_str(), a6) == 1) {
      version = 6;
      bool zero = true;
      for (unsigned char c : a6) if (c) zero = false;
      if ((a6[0] == 0xfe && (a6[1] & 0xc0) == 0x80) || zero || a6[0] == 0xff) continue;
    } else {
      continue;
    }
    int port = 0;
    try { size_t used; port = std::stoi(f[8], &used); if (used != f[8].size()) continue; } catch (...) { continue; }
    if (port <= 0 || port >= 65536) continue;
    p.address = address; p.port = port; p.version = version; p.txt = parse_txt(f[9]);
    peers.push_back(p);
  }
  return peers;
}

std::vector<std::string> select_peers(const std::vector<Peer> &peers, const std::string &family) {
  if (!std::regex_match(family, kFamily)) throw Fail("bad family '" + family + "'");
  std::vector<Peer> sorted = peers;
  std::sort(sorted.begin(), sorted.end(), [](const Peer &a, const Peer &b) { return std::tie(a.version, a.address, a.port) < std::tie(b.version, b.address, b.port); });
  std::vector<std::string> urls;
  for (const auto &p : sorted) {
    auto v = p.txt.find("v");
    auto fam = p.txt.find("families");
    if (v == p.txt.end() || v->second != kVersion) continue;
    auto list = split(fam == p.txt.end() ? "" : fam->second, ',');
    if (std::find(list.begin(), list.end(), family) == list.end()) continue;
    std::string url = "http://" + (p.version == 6 ? "[" + p.address + "]" : p.address) + ":" + std::to_string(p.port);
    if (std::find(urls.begin(), urls.end(), url) == urls.end()) urls.push_back(url);
  }
  if (urls.size() > 16) urls.resize(16);
  return urls;
}

std::vector<std::string> discover_peers(const std::string &family, int timeout_ms) {
  if (!std::regex_match(family, kFamily)) throw Fail("bad family '" + family + "'");
  std::string out, err;
  int rc;
  try { rc = run_capture({"avahi-browse", "-rtpk", kService}, "", &out, &err, timeout_ms); } catch (const std::exception &) { return {}; }
  if (rc != 0) return {};
  return select_peers(parse_browse(out), family);
}

std::vector<std::string> advertise_command(int port, const std::vector<std::string> &families, const std::string &name) {
  if (families.empty()) throw Fail("families must be a non-empty list of valid family names");
  for (const auto &f : families) if (!std::regex_match(f, kFamily)) throw Fail("families must be a non-empty list of valid family names");
  if (port <= 0 || port >= 65536) throw Fail("bad port");
  return {"avahi-publish", "-s", name, kService, std::to_string(port), std::string("v=") + kVersion, "families=" + join_lines(families, ",")};
}

// disttool discover FAMILY: one base URL per line, none when there is no Avahi or no peer (the installer reads this; daemonarchy-peer-discover is the same program)
int discover_main(const std::vector<std::string> &args) {
  if (args.size() != 1) throw Fail("usage: discover FAMILY");
  for (const auto &u : discover_peers(args[0])) std::cout << u << "\n";
  return 0;
}

}  // namespace bt
