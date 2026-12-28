// daemonarchy-net: dhclient.leases(5) files. The last lease record in the file is the current one.
#pragma once
#include <string>

namespace dnet {

struct Lease {
  std::string address;   // fixed-address
  std::string routers;   // comma separated
  std::string dns;       // comma separated
  std::string ntp;       // comma separated
  std::string domain;    // domain-name, first word only
  std::string search;    // domain-search when offered
  bool valid() const { return !address.empty(); }
  std::string gateway() const { return routers.substr(0, routers.find(',')); }
};
Lease parse_lease(const std::string &text);
bool read_lease(const std::string &path, Lease *out);

}  // namespace dnet
