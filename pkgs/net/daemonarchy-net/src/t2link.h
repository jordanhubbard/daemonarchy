// daemonarchy-net: the Apple T2 controller's internal USB link (cdce(4) on USB 05ac:8233, an ueN interface that always has a link and never a DHCP
// server). It is bridgeOS, not a network: IPv6 link-local only (the Touch ID bridge uses it), no IPv4, no dhclient, never a route or DNS candidate.
// The USB vendor/product decide; the fixed MAC ac:de:48:00:11:22 is a cross-check that is logged, not acted on.
#pragma once
#include <string>
#include <vector>

#include "host.h"
#include "util.h"

namespace dnet {

class T2Link {
 public:
  T2Link(Host &h, const Paths &p, const Log &log) : h_(h), p_(p), log_(log) {}
  bool is(const std::string &ifc);
  bool is_cdce(const std::string &dev);  // cdceN on the T2's USB ids
  std::vector<std::string> list();
  std::string rc_vars();                 // ifconfig_ueN="up" and ifconfig_ueN_ipv6="inet6 -ifdisabled auto_linklocal" for each; sourced by rc.conf.d
  bool configure(const std::string &ifc);
  bool attach(const std::string &cdce, int wait_steps = 40);  // devd: the ue interface appears just after the device
  std::string status();
  static const char *inet6_args() { return "inet6 -ifdisabled auto_linklocal"; }
 private:
  Host &h_;
  const Paths &p_;
  const Log &log_;
  void stop_dhclient(const std::string &ifc);
  std::string parent(const std::string &ifc);
};

// Stop the background dhclient of one interface, only after checking that its pid file still names that client.
bool stop_dhclient_for(Host &h, const std::string &piddir, const std::string &ifc, const Log &log);

}  // namespace dnet
