#include "dns.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <random>

#include "util.h"

namespace dnet {

std::vector<uint8_t> dns_build_query(const std::string &name, uint16_t id) {
  std::vector<uint8_t> p = {(uint8_t)(id >> 8), (uint8_t)id, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0};  // recursion desired, one question
  for (auto &label : split(name, '.')) {
    if (label.empty()) continue;
    p.push_back((uint8_t)label.size());
    p.insert(p.end(), label.begin(), label.end());
  }
  p.push_back(0);
  p.insert(p.end(), {0, 1, 0, 1});  // A, IN
  return p;
}

// Step over a (possibly compressed) name; returns the offset after it or 0 on error.
static size_t skip_name(const std::vector<uint8_t> &p, size_t off) {
  while (off < p.size()) {
    uint8_t l = p[off];
    if (l == 0) return off + 1;
    if ((l & 0xC0) == 0xC0) return off + 2 <= p.size() ? off + 2 : 0;
    if (l & 0xC0) return 0;
    off += 1 + (size_t)l;
  }
  return 0;
}

DnsReply dns_parse_reply(const std::vector<uint8_t> &p, uint16_t id) {
  DnsReply r;
  if (p.size() < 12 || (uint16_t)((p[0] << 8) | p[1]) != id || !(p[2] & 0x80)) return r;
  r.valid = true;
  r.rcode = p[3] & 0x0F;
  unsigned qd = (unsigned)((p[4] << 8) | p[5]), an = (unsigned)((p[6] << 8) | p[7]);
  size_t off = 12;
  for (unsigned i = 0; i < qd; i++) {
    off = skip_name(p, off);
    if (!off || off + 4 > p.size()) return r;
    off += 4;
  }
  for (unsigned i = 0; i < an; i++) {
    off = skip_name(p, off);
    if (!off || off + 10 > p.size()) return r;
    unsigned type = (unsigned)((p[off] << 8) | p[off + 1]), rdlen = (unsigned)((p[off + 8] << 8) | p[off + 9]);
    off += 10;
    if (off + rdlen > p.size()) return r;
    if (type == 1 && rdlen == 4) r.has_a = true;
    off += rdlen;
  }
  return r;
}

const char *dns_rcode_name(int rc) {
  static const char *n[] = {"NOERROR", "FORMERR", "SERVFAIL", "NXDOMAIN", "NOTIMP", "REFUSED"};
  return rc >= 0 && rc < 6 ? n[rc] : "UNKNOWN";
}

std::vector<DnsProbe> dns_query_many(const std::vector<std::string> &servers, const std::string &name, int timeout_ms, const std::string &bind_addr, int port) {
  size_t n = servers.size();
  std::vector<DnsProbe> out(n);
  std::vector<int> fds(n, -1);
  std::vector<uint16_t> ids(n);
  std::vector<sockaddr_in> to(n);
  static std::mt19937 rng{std::random_device{}()};
  for (size_t i = 0; i < n; i++) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) continue;
    to[i] = {};
    to[i].sin_family = AF_INET;
    to[i].sin_port = htons((uint16_t)port);
    bool ok = inet_pton(AF_INET, servers[i].c_str(), &to[i].sin_addr) == 1;
    if (ok && !bind_addr.empty()) {
      sockaddr_in me = {};
      me.sin_family = AF_INET;
      ok = inet_pton(AF_INET, bind_addr.c_str(), &me.sin_addr) == 1 && bind(fd, (sockaddr *)&me, sizeof me) == 0;
    }
    ids[i] = (uint16_t)rng();
    auto q = dns_build_query(name, ids[i]);
    if (!ok || sendto(fd, q.data(), q.size(), 0, (sockaddr *)&to[i], sizeof to[i]) < 0) { close(fd); continue; }
    fds[i] = fd;
  }
  auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  for (;;) {
    std::vector<pollfd> pfs;
    std::vector<size_t> who;
    for (size_t i = 0; i < n; i++) if (fds[i] >= 0 && !out[i].answered) { pfs.push_back({fds[i], POLLIN, 0}); who.push_back(i); }
    auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
    if (pfs.empty() || left <= 0) break;
    if (poll(pfs.data(), pfs.size(), (int)left) <= 0) break;
    for (size_t k = 0; k < pfs.size(); k++) {
      if (!(pfs[k].revents & POLLIN)) continue;
      size_t i = who[k];
      std::vector<uint8_t> buf(1500);
      sockaddr_in from;
      socklen_t fl = sizeof from;
      ssize_t got = recvfrom(fds[i], buf.data(), buf.size(), 0, (sockaddr *)&from, &fl);
      if (got <= 0 || from.sin_addr.s_addr != to[i].sin_addr.s_addr) continue;  // not from the server we asked
      buf.resize((size_t)got);
      DnsReply r = dns_parse_reply(buf, ids[i]);
      if (!r.valid) continue;
      out[i].answered = true;
      out[i].rcode = r.rcode;
      out[i].has_a = r.has_a;
    }
  }
  for (int fd : fds) if (fd >= 0) close(fd);
  return out;
}

DnsProbe dns_query(const std::string &server, const std::string &name, int timeout_ms, const std::string &bind_addr, int port) {
  return dns_query_many({server}, name, timeout_ms, bind_addr, port)[0];
}

}  // namespace dnet
