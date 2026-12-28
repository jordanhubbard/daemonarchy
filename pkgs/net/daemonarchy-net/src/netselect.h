// daemonarchy-net netselect (NET-002): the one owner of the IPv4 default route and /etc/resolv.conf when interfaces use DHCP.
//
// FreeBSD starts one dhclient per interface when its link comes up, so several leases can arrive in any order. Unmodified, each dhclient-script adds a
// default route if none exists and rewrites resolv.conf, so whichever lease lands first or last wins. Here the dhclient hooks (dhclient-enter-hooks,
// dhclient-exit-hooks) hand every lease event to `daemonarchy-net netselect lease ...`, which checks the candidate outside any lock and then, under one
// lock, records it and decides which interface owns the route and DNS:
//   usable   a lease with a gateway that answers ARP on that interface (ICMP is never required). Class 3 when one of the lease's DNS servers answers
//            a direct query (any rcode: the server is reachable), class 2 when none answers, class 1 when the gateway did not answer ARP.
//   owner    the first interface to reach the best class keeps ownership while it stays valid; an equal class never takes over (no flapping between
//            competing valid leases), a strictly better class does. When the owner's link drops or its lease ends the next best candidate takes over.
//   losers   keep their address and their background dhclient (late-link recovery) but never publish a route or DNS servers.
//   T2 link  never a candidate.
//   pin      `up` (the bring-up pipeline run from the live session or the installer) may pin the primary connection it chose and the DNS servers it
//            verified; while a pin exists the pinned interface is the owner and its servers are the ones written. A pin lives in the run directory
//            (a tmpfs), so it ends with the boot.
// Budgets: a candidate check takes at most gateway_timeout + dns_timeout seconds (1 + 2).
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "dns.h"
#include "host.h"
#include "t2link.h"
#include "util.h"

namespace dnet {

struct NetSelectConfig {
  int gateway_timeout = 1;
  int dns_timeout = 2;
  int lock_timeout = 15;
  std::string dns_name = "pkg.FreeBSD.org";
  // Replaceable for tests; the default asks the servers over UDP from the lease's address.
  std::function<std::vector<DnsProbe>(const std::vector<std::string> &, const std::string &, int, const std::string &)> dns_probe;
};

// A gateway that blocks ICMP still answers ARP: one probe, then the ARP entry on that interface is the proof.
bool gateway_answers(Host &h, const std::string &ifc, const std::string &addr, const std::string &gw, int timeout_s);

// Run until killed: elect again whenever the kernel's routing socket reports a change (an interface taken down or up by hand, an address or route
// removed), because those raise neither a devd event nor, reliably, a dhclient exit hook. FreeBSD only; elsewhere it returns 1 at once.
int netselect_watch(Host &h, const Paths &p, const Log &log, const NetSelectConfig &c = {}, const std::string &pidfile = "");

class NetSelect {
 public:
  NetSelect(Host &h, const Paths &p, const Log &log, NetSelectConfig c = {}) : h_(h), p_(p), log_(log), c_(std::move(c)) {}
  int lease(const std::string &ifc, std::string reason, const std::string &status, const std::string &addr, std::string gw, const std::string &dns,
            const std::string &search);
  int link_down(const std::string &ifc);
  int elect();
  std::string status();
  bool pin(const std::string &primary, const std::vector<std::string> &dns, const std::string &domain);
  void unpin();
  std::string owner() const;
  std::string candidate(const std::string &ifc, const std::string &key) const { return Kv(p_.run + "/cand." + ifc).get(key); }
 private:
  Host &h_;
  const Paths &p_;
  const Log &log_;
  NetSelectConfig c_;
  struct Lock;
  int locked_commit(const std::string &ifc, const std::map<std::string, std::string> &pending);
  int locked_drop(const std::string &ifc);
  void do_elect();
  bool valid_candidate(const std::string &ifc);
  bool gateway_ok(const std::string &ifc, const std::string &addr, const std::string &gw);
  std::pair<std::string, std::string> default_route();  // gateway, interface
  void publish_route(const std::string &ifc);
  void write_resolv(const std::string &ifc);
  std::string link(const std::string &ifc);
};

}  // namespace dnet
