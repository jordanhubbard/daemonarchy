// daemonarchy-net: a direct DNS lookup (UDP, one A query) used as the test that a resolver works. ICMP is never used: some resolvers drop it.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace dnet {

std::vector<uint8_t> dns_build_query(const std::string &name, uint16_t id);
struct DnsReply {
  bool valid = false;   // a well-formed reply to our query
  int rcode = -1;
  bool has_a = false;   // at least one A record
};
DnsReply dns_parse_reply(const std::vector<uint8_t> &pkt, uint16_t id);
const char *dns_rcode_name(int rcode);

struct DnsProbe {
  bool answered = false;  // any well-formed reply, whatever the rcode: the server is reachable
  int rcode = -1;
  bool has_a = false;
  bool ok() const { return answered && rcode == 0 && has_a; }
};
// Ask server:port for the A record of name. bind_addr, when set, is the source address (so the query leaves through that interface's lease).
// The same for several servers at once (all asked together, one overall timeout); the result is in the order of servers.
std::vector<DnsProbe> dns_query_many(const std::vector<std::string> &servers, const std::string &name, int timeout_ms, const std::string &bind_addr = "", int port = 53);
DnsProbe dns_query(const std::string &server, const std::string &name, int timeout_ms, const std::string &bind_addr = "", int port = 53);

}  // namespace dnet
