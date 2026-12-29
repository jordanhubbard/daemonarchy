#include "t2link.h"

#include <signal.h>

#include "ifinfo.h"

namespace dnet {

static const char *kMac = "ac:de:48:00:11:22";

bool stop_dhclient_for(Host &h, const std::string &piddir, const std::string &ifc, const Log &log) {
  std::string t;
  if (!read_file(piddir + "/dhclient." + ifc + ".pid", &t)) return false;  // dhclient writes no trailing newline
  t = trim(t);
  if (t.empty() || t.find_first_not_of("0123456789") != std::string::npos || t == "0") return false;
  std::string cmd = trim(h.run({"ps", "-p", t, "-o", "command="}, 5).out);
  bool ours = cmd == "dhclient: " + ifc || starts_with(cmd, "dhclient: " + ifc + " ") || (starts_with(cmd, "dhclient") && ends_with(cmd, " " + ifc));
  if (!ours) return false;
  h.run({"kill", t}, 5);
  log.line("stopped dhclient " + t + " for " + ifc);
  return true;
}

std::string T2Link::parent(const std::string &ifc) { return Ifaces(h_).sysctl("net.ue." + ifc.substr(2) + ".%parent"); }

bool T2Link::is_cdce(const std::string &dev) {
  if (!starts_with(dev, "cdce") || !valid_ifname(dev)) return false;
  std::string pnp = " " + Ifaces(h_).sysctl("dev.cdce." + dev.substr(4) + ".%pnpinfo") + " ";
  return pnp.find(" vendor=0x05ac ") != std::string::npos && pnp.find(" product=0x8233 ") != std::string::npos;
}
bool T2Link::is(const std::string &ifc) { return starts_with(ifc, "ue") && valid_ifname(ifc) && is_cdce(parent(ifc)); }

std::vector<std::string> T2Link::list() {
  std::vector<std::string> v;
  for (auto &i : split_ws(h_.run({"ifconfig", "-l"}, 10).out)) if (is(i)) v.push_back(i);
  return v;
}

std::string T2Link::rc_vars() {
  std::string o;
  for (auto &i : list()) o += "ifconfig_" + i + "=\"up\"\nifconfig_" + i + "_ipv6=\"" + inet6_args() + "\"\n";
  return o;
}

bool T2Link::configure(const std::string &ifc) {
  if (!is(ifc)) { log_.line(ifc + " is not the Apple T2 internal link; left alone"); return false; }
  stop_dhclient_for(h_, p_.dhclient_piddir, ifc, log_);
  Ifaces net(h_);
  for (auto &a : parse_inet_addresses(h_.run({"ifconfig", ifc, "inet"}, 5).out))
    if (h_.run({"ifconfig", ifc, "inet", a, "-alias"}, 5).ok()) log_.line(ifc + ": removed IPv4 address " + a);
  h_.run({"ifconfig", ifc, "up"}, 5);
  h_.run({"ifconfig", ifc, "inet6", "-ifdisabled", "auto_linklocal"}, 5);
  std::string mac;
  for (auto &l : split(h_.run({"ifconfig", ifc, "ether"}, 5).out, '\n')) { auto w = split_ws(l); if (w.size() >= 2 && w[0] == "ether") { mac = w[1]; break; } }
  if (mac != kMac) log_.line(ifc + ": MAC " + (mac.empty() ? "unknown" : mac) + " differs from the usual " + kMac + "; the USB ids decide");
  log_.line(ifc + ": Apple T2 internal link (" + parent(ifc) + ", USB 05ac:8233), IPv6 link-local only, no DHCP");
  return true;
}

bool T2Link::attach(const std::string &dev, int wait_steps) {
  if (!is_cdce(dev)) return true;
  for (int i = 0; i < wait_steps; i++) {
    for (auto &ifc : list()) if (parent(ifc) == dev) return configure(ifc);
    h_.sleep_s(0.5);
  }
  log_.line(dev + ": Apple T2 internal link attached, but no ue interface appeared");
  return false;
}

std::string T2Link::status() {
  std::string o;
  for (auto &ifc : list()) {
    std::string ll, mac, dh = "none";
    for (auto &l : split(h_.run({"ifconfig", ifc, "inet6"}, 5).out, '\n')) { auto w = split_ws(l); if (w.size() >= 2 && w[0] == "inet6" && starts_with(w[1], "fe80:")) { ll = w[1]; break; } }
    for (auto &l : split(h_.run({"ifconfig", ifc, "ether"}, 5).out, '\n')) { auto w = split_ws(l); if (w.size() >= 2 && w[0] == "ether") { mac = w[1]; break; } }
    auto v4 = parse_inet_addresses(h_.run({"ifconfig", ifc, "inet"}, 5).out);
    if (h_.run({"pgrep", "-qf", "dhclient: " + ifc + "( |$)"}, 5).ok()) dh = "running";
    o += ifc + ": Apple T2 internal link (" + parent(ifc) + ", USB 05ac:8233, MAC " + mac + "): IPv6 link-local " + (ll.empty() ? "missing" : ll) + ", IPv4 " +
         (v4.empty() ? "none" : join(v4, " ")) + ", dhclient " + dh + "; never a route or DNS candidate\n";
  }
  return o.empty() ? "no Apple T2 internal link\n" : o;
}

}  // namespace dnet
