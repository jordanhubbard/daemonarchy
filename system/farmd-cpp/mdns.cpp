// SPDX-License-Identifier: BSD-2-Clause
#include "mdns.hpp"

#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <set>

namespace farmd {
namespace {

enum : int { kA = 1, kPTR = 12, kTXT = 16, kSRV = 33, kANY = 255 };

std::string lower(std::string s) { for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; }

void put16(std::string* o, unsigned v) { o->push_back(static_cast<char>(v >> 8)); o->push_back(static_cast<char>(v)); }
void put32(std::string* o, unsigned v) { put16(o, v >> 16); put16(o, v & 0xffff); }

void put_name(std::string* o, const std::string& name) {
  size_t i = 0;
  while (i < name.size()) {
    size_t e = name.find('.', i);
    if (e == std::string::npos) e = name.size();
    size_t n = std::min<size_t>(e - i, 63);
    o->push_back(static_cast<char>(n));
    o->append(name, i, n);
    i = e + 1;
  }
  o->push_back(0);
}

void put_rr(std::string* o, const std::string& name, int type, unsigned ttl, const std::string& rdata, bool flush = true) {
  put_name(o, name);
  put16(o, static_cast<unsigned>(type));
  put16(o, 1 | (flush ? 0x8000u : 0u));   // class IN, cache-flush
  put32(o, ttl);
  put16(o, static_cast<unsigned>(rdata.size()));
  o->append(rdata);
}

struct Reader {
  const std::string& p;
  size_t pos = 0;
  bool ok = true;
  explicit Reader(const std::string& s) : p(s) {}
  unsigned u8() { if (pos + 1 > p.size()) { ok = false; return 0; } return static_cast<unsigned char>(p[pos++]); }
  unsigned u16() { unsigned a = u8(); return (a << 8) | u8(); }
  unsigned u32() { unsigned a = u16(); return (a << 16) | u16(); }
  // Reads a name at `at` (following compression pointers); advances `pos` past the name's first encoding only when at == npos.
  std::string name(size_t* cursor) {
    std::string out;
    size_t at = *cursor;
    bool jumped = false;
    for (int hops = 0; hops < 64; ++hops) {
      if (at >= p.size()) { ok = false; return ""; }
      unsigned len = static_cast<unsigned char>(p[at]);
      if (len == 0) { if (!jumped) *cursor = at + 1; return out; }
      if ((len & 0xC0) == 0xC0) {
        if (at + 1 >= p.size()) { ok = false; return ""; }
        size_t target = ((len & 0x3F) << 8) | static_cast<unsigned char>(p[at + 1]);
        if (!jumped) *cursor = at + 2;
        jumped = true;
        at = target;
        continue;
      }
      if (len > 63 || at + 1 + len > p.size()) { ok = false; return ""; }
      if (!out.empty()) out.push_back('.');
      out.append(p, at + 1, len);
      at += 1 + len;
    }
    ok = false;
    return "";
  }
};

std::string a_rdata(const std::string& ip) {
  struct in_addr a;
  if (inet_pton(AF_INET, ip.c_str(), &a) != 1) return "";
  return std::string(reinterpret_cast<const char*>(&a), 4);
}

std::string txt_rdata(const std::map<std::string, std::string>& m) {
  std::string r;
  for (const auto& kv : m) {
    std::string e = kv.first + "=" + kv.second;
    if (e.size() > 255) e.resize(255);
    r.push_back(static_cast<char>(e.size()));
    r.append(e);
  }
  if (r.empty()) r.push_back(0);
  return r;
}

double now_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

bool is_multicast(const std::string& g) {
  struct in_addr a;
  return inet_pton(AF_INET, g.c_str(), &a) == 1 && (ntohl(a.s_addr) >> 28) == 0xE;
}

struct sockaddr_in addr_of(const std::string& ip, int port) {
  struct sockaddr_in a;
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_port = htons(static_cast<uint16_t>(port));
  inet_pton(AF_INET, ip.c_str(), &a.sin_addr);
  return a;
}

}  // namespace

std::string mdns_build_query(const std::string& service_type, bool unicast_response) {
  std::string o;
  put16(&o, 0); put16(&o, 0); put16(&o, 1); put16(&o, 0); put16(&o, 0); put16(&o, 0);
  put_name(&o, service_type);
  put16(&o, kPTR);
  put16(&o, 1 | (unicast_response ? 0x8000u : 0u));
  return o;
}

std::string mdns_build_response(const MdnsService& s, bool goodbye) {
  unsigned ttl = goodbye ? 0 : s.ttl;
  std::string inst = s.instance + "." + s.type;
  std::vector<std::string> ips;
  for (const auto& a : s.addresses) if (!a_rdata(a).empty()) ips.push_back(a);
  std::string o;
  put16(&o, 0); put16(&o, 0x8400);   // response, authoritative
  put16(&o, 0); put16(&o, static_cast<unsigned>(3 + ips.size())); put16(&o, 0); put16(&o, 0);
  std::string r;
  put_name(&r, inst);
  put_rr(&o, s.type, kPTR, ttl, r, false);
  r.clear();
  put16(&r, 0); put16(&r, 0); put16(&r, static_cast<unsigned>(s.port));
  put_name(&r, s.host);
  put_rr(&o, inst, kSRV, ttl, r);
  put_rr(&o, inst, kTXT, ttl, txt_rdata(s.txt));
  for (const auto& a : ips) put_rr(&o, s.host, kA, ttl, a_rdata(a));
  return o;
}

bool mdns_parse(const std::string& pkt, MdnsMessage* out, const std::string& stype) {
  if (pkt.size() < 12) return false;
  Reader r(pkt);
  r.u16();
  unsigned flags = r.u16(), qd = r.u16(), an = r.u16(), ns = r.u16(), ar = r.u16();
  out->response = (flags & 0x8000) != 0;
  out->questions.clear(); out->found.clear();
  for (unsigned i = 0; i < qd && r.ok; ++i) {
    std::string n = r.name(&r.pos);
    int t = static_cast<int>(r.u16());
    r.u16();
    if (r.ok) out->questions.push_back({lower(n), t});
  }
  std::set<std::string> instances;
  std::map<std::string, std::pair<std::string, int>> srv;   // instance -> host, port
  std::map<std::string, std::map<std::string, std::string>> txt;
  std::map<std::string, std::string> a_of;                  // host -> first address
  std::map<std::string, std::string> display;               // lower-case instance -> as written
  for (unsigned i = 0; i < an + ns + ar && r.ok; ++i) {
    std::string n = r.name(&r.pos);
    int t = static_cast<int>(r.u16());
    r.u16();
    r.u32();
    unsigned len = r.u16();
    size_t end = r.pos + len;
    if (!r.ok || end > pkt.size()) return false;
    std::string ln = lower(n);
    size_t cur = r.pos;
    if (t == kPTR) {
      std::string target = r.name(&cur);
      if (ln == lower(stype)) { instances.insert(lower(target)); display[lower(target)] = target; }
    } else if (t == kSRV && len >= 6) {
      cur += 4;
      int port = static_cast<int>((static_cast<unsigned char>(pkt[cur]) << 8) | static_cast<unsigned char>(pkt[cur + 1]));
      cur += 2;
      std::string host = r.name(&cur);
      srv[ln] = {host, port};
      display[ln] = n;
    } else if (t == kTXT) {
      std::map<std::string, std::string> m;
      size_t k = cur;
      while (k < end) {
        size_t l = static_cast<unsigned char>(pkt[k++]);
        if (k + l > end) break;
        std::string e = pkt.substr(k, l);
        k += l;
        size_t eq = e.find('=');
        if (!e.empty()) m[e.substr(0, eq)] = eq == std::string::npos ? "" : e.substr(eq + 1);
      }
      txt[ln] = m;
    } else if (t == kA && len == 4) {
      char b[INET_ADDRSTRLEN];
      if (inet_ntop(AF_INET, pkt.data() + cur, b, sizeof b) && !a_of.count(ln)) a_of[ln] = b;
    }
    r.pos = end;
  }
  if (!r.ok) return false;
  for (const auto& li : instances) {
    MdnsFound f;
    std::string full = display[li];
    f.instance = full.substr(0, full.size() > stype.size() + 1 ? full.size() - stype.size() - 1 : full.size());
    auto s = srv.find(li);
    if (s != srv.end()) { f.host = s->second.first; f.port = s->second.second; auto a = a_of.find(lower(f.host)); if (a != a_of.end()) f.address = a->second; }
    auto t = txt.find(li);
    if (t != txt.end()) f.txt = t->second;
    out->found.push_back(f);
  }
  return true;
}

std::vector<std::string> mdns_local_addresses() {
  std::vector<std::string> out;
  struct ifaddrs* ifa = nullptr;
  if (getifaddrs(&ifa) != 0) return out;
  for (struct ifaddrs* p = ifa; p; p = p->ifa_next) {
    if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET || !(p->ifa_flags & IFF_UP) || (p->ifa_flags & IFF_LOOPBACK)) continue;
    char b[INET_ADDRSTRLEN];
    if (inet_ntop(AF_INET, &reinterpret_cast<struct sockaddr_in*>(p->ifa_addr)->sin_addr, b, sizeof b)) out.push_back(b);
  }
  freeifaddrs(ifa);
  return out;
}

std::string local_address_toward(const std::string& host) {
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
  struct addrinfo* res = nullptr;
  if (getaddrinfo(host.c_str(), "9", &hints, &res) != 0 || !res) return "";
  std::string out;
  int fd = socket(AF_INET, SOCK_DGRAM, 0);   // connect() on UDP only selects the route; nothing is sent
  if (fd >= 0) {
    struct sockaddr_in me;
    socklen_t len = sizeof me;
    char b[INET_ADDRSTRLEN];
    if (connect(fd, res->ai_addr, res->ai_addrlen) == 0 && getsockname(fd, reinterpret_cast<struct sockaddr*>(&me), &len) == 0 &&
        inet_ntop(AF_INET, &me.sin_addr, b, sizeof b))
      out = b;
    close(fd);
  }
  freeaddrinfo(res);
  return out;
}

bool MdnsAnnouncer::start(const MdnsOptions& o, const MdnsService& s, std::string* err) {
  opt_ = o; svc_ = s;
  multicast_ = is_multicast(o.group);
  fd_ = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd_ < 0) { *err = std::string("mdns: socket: ") + strerror(errno); return false; }
  int one = 1;
  setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#ifdef SO_REUSEPORT
  setsockopt(fd_, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one);
#endif
  struct sockaddr_in a = addr_of(multicast_ ? "0.0.0.0" : o.group, o.port);
  if (bind(fd_, reinterpret_cast<struct sockaddr*>(&a), sizeof a) != 0) { *err = std::string("mdns: bind port ") + std::to_string(o.port) + ": " + strerror(errno); close(fd_); fd_ = -1; return false; }
  if (multicast_) {
    int joined = 0;
    std::vector<std::string> ifs = s.addresses;
    for (const auto& ip : ifs) {
      struct ip_mreq m;
      memset(&m, 0, sizeof m);
      inet_pton(AF_INET, o.group.c_str(), &m.imr_multiaddr);
      inet_pton(AF_INET, ip.c_str(), &m.imr_interface);
      if (setsockopt(fd_, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m) == 0) ++joined;
    }
    if (!joined) { *err = "mdns: could not join " + o.group + " on any interface"; close(fd_); fd_ = -1; return false; }
    unsigned char ttl = 255, loop = 1;
    setsockopt(fd_, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
    setsockopt(fd_, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof loop);
    struct in_addr ifc;
    if (!s.addresses.empty() && inet_pton(AF_INET, s.addresses[0].c_str(), &ifc) == 1) setsockopt(fd_, IPPROTO_IP, IP_MULTICAST_IF, &ifc, sizeof ifc);
  }
  stop_ = false;
  th_ = std::thread([this] { loop(); });
  return true;
}

void MdnsAnnouncer::stop() {
  if (stop_.exchange(true)) return;
  if (th_.joinable()) th_.join();
  if (fd_ >= 0) { close(fd_); fd_ = -1; }
}

void MdnsAnnouncer::loop() {
  const std::string own = lower(svc_.instance + "." + svc_.type), host = lower(svc_.host), stype = lower(svc_.type);
  auto announce = [&](bool goodbye) {
    if (!multicast_) return;
    struct sockaddr_in g = addr_of(opt_.group, opt_.port);
    std::string m = mdns_build_response(svc_, goodbye);
    sendto(fd_, m.data(), m.size(), 0, reinterpret_cast<struct sockaddr*>(&g), sizeof g);
  };
  announce(false);
  double next = now_s() + std::max(5u, svc_.ttl / 2);
  while (!stop_) {
    struct pollfd p = {fd_, POLLIN, 0};
    if (poll(&p, 1, 100) > 0) {
      char buf[9000];
      struct sockaddr_in from;
      socklen_t fl = sizeof from;
      ssize_t n = recvfrom(fd_, buf, sizeof buf, 0, reinterpret_cast<struct sockaddr*>(&from), &fl);
      MdnsMessage m;
      if (n > 0 && mdns_parse(std::string(buf, static_cast<size_t>(n)), &m) && !m.response) {
        bool ask = false;
        for (const auto& q : m.questions)
          if ((q.first == stype && (q.second == kPTR || q.second == kANY)) || (q.first == own && (q.second == kSRV || q.second == kTXT || q.second == kANY)) ||
              (q.first == host && (q.second == kA || q.second == kANY)))
            ask = true;
        if (ask) {
          std::string r = mdns_build_response(svc_);
          // a querier on a port other than 5353 (or one that set the unicast bit) gets a direct reply
          bool direct = !multicast_ || ntohs(from.sin_port) != opt_.port || (n >= 12 && m.questions.size() && (static_cast<unsigned char>(buf[n - 2]) & 0x80));
          struct sockaddr_in to = direct ? from : addr_of(opt_.group, opt_.port);
          sendto(fd_, r.data(), r.size(), 0, reinterpret_cast<struct sockaddr*>(&to), sizeof to);
        }
      }
    }
    if (now_s() >= next) { announce(false); next = now_s() + std::max(5u, svc_.ttl / 2); }
  }
  announce(true);
}

std::vector<MdnsFound> mdns_browse(const MdnsOptions& o, double seconds, std::string* err, const std::string& stype) {
  std::vector<MdnsFound> out;
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) { *err = std::string("mdns: socket: ") + strerror(errno); return out; }
  struct sockaddr_in me = addr_of("0.0.0.0", 0);
  if (bind(fd, reinterpret_cast<struct sockaddr*>(&me), sizeof me) != 0) { *err = std::string("mdns: bind: ") + strerror(errno); close(fd); return out; }
  unsigned char ttl = 255;
  setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
  struct sockaddr_in to = addr_of(o.group, o.port);
  std::string q = mdns_build_query(stype, true);
  std::set<std::string> seen;
  double end = now_s() + seconds, next_send = 0;
  while (now_s() < end) {
    if (now_s() >= next_send) {   // a second query a moment later catches a node that was busy with the first
      if (is_multicast(o.group)) {   // out of every interface: the default route alone may not reach the farm
        for (const auto& ip : mdns_local_addresses()) {
          struct in_addr ifc;
          if (inet_pton(AF_INET, ip.c_str(), &ifc) == 1) setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &ifc, sizeof ifc);
          sendto(fd, q.data(), q.size(), 0, reinterpret_cast<struct sockaddr*>(&to), sizeof to);
        }
      } else {
        sendto(fd, q.data(), q.size(), 0, reinterpret_cast<struct sockaddr*>(&to), sizeof to);
      }
      next_send = now_s() + 1.0;
    }
    struct pollfd p = {fd, POLLIN, 0};
    if (poll(&p, 1, 100) <= 0) continue;
    char buf[9000];
    ssize_t n = recv(fd, buf, sizeof buf, 0);
    MdnsMessage m;
    if (n <= 0 || !mdns_parse(std::string(buf, static_cast<size_t>(n)), &m, stype) || !m.response) continue;
    for (auto& f : m.found) if (!f.address.empty() && f.port > 0 && seen.insert(lower(f.instance)).second) out.push_back(f);
  }
  close(fd);
  std::sort(out.begin(), out.end(), [](const MdnsFound& a, const MdnsFound& b) { return a.instance < b.instance; });
  return out;
}

}  // namespace farmd
