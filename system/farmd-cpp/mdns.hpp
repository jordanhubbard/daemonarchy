// SPDX-License-Identifier: BSD-2-Clause
// Multicast DNS (RFC 6762) service discovery for farmd: a node announces `_farmd._tcp.local`, farmctl browses it. Only what
// this needs: PTR, SRV, TXT and A records for one service type, IPv4, no name compression when writing.
#pragma once
#include <atomic>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace farmd {

constexpr const char* kMdnsService = "_farmd._tcp.local";
constexpr const char* kMdnsFleetService = "_farmd-fleet._tcp.local";   // the fleet web page of `farmctl fleet serve --mdns`

struct MdnsOptions {
  std::string group = "224.0.0.251";   // a multicast group; any other address makes this a unicast exchange (tests, odd networks)
  int port = 5353;
};

struct MdnsService {
  std::string type = kMdnsService;     // the service type announced
  std::string instance;                // the instance label, e.g. the node name
  std::string host;                    // e.g. "node.local"
  int port = 0;
  std::vector<std::string> addresses;  // IPv4 text
  std::map<std::string, std::string> txt;
  unsigned ttl = 120;
};

struct MdnsFound {
  std::string instance, host, address;
  int port = 0;
  std::map<std::string, std::string> txt;
};

// ---- wire format (pure functions) ----
std::string mdns_build_query(const std::string& service_type, bool unicast_response);
std::string mdns_build_response(const MdnsService& s, bool goodbye = false);
struct MdnsMessage {
  bool response = false;
  std::vector<std::pair<std::string, int>> questions;    // lower-case name, qtype
  std::vector<MdnsFound> found;                          // _farmd._tcp instances with the records that came with them
};
bool mdns_parse(const std::string& packet, MdnsMessage* out, const std::string& service_type = kMdnsService);   // false on a malformed packet

// Usable addresses of this host's up, non-loopback IPv4 interfaces.
std::vector<std::string> mdns_local_addresses();
// The IPv4 address of the local interface that routes to HOST (a name or an address): what a node should advertise to peers
// there, instead of the first address it finds (a VM's NAT address, a docker bridge). "" when there is no route.
std::string local_address_toward(const std::string& host);

// Answers queries for the service and announces it (at start, every ttl/2, and with ttl 0 at stop).
class MdnsAnnouncer {
 public:
  ~MdnsAnnouncer() { stop(); }
  bool start(const MdnsOptions& o, const MdnsService& s, std::string* err);
  void stop();

 private:
  void loop();
  MdnsOptions opt_;
  MdnsService svc_;
  int fd_ = -1;
  bool multicast_ = true;
  std::atomic<bool> stop_{false};
  std::thread th_;
};

// Sends the query, collects answers for `seconds`, returns each instance once.
std::vector<MdnsFound> mdns_browse(const MdnsOptions& o, double seconds, std::string* err, const std::string& service_type = kMdnsService);

}  // namespace farmd
