// daemonarchy-net: what the kernel says about network interfaces. The parse_* functions are pure (tested on captured ifconfig, pciconf and usbconfig
// output); Ifaces asks a Host.
#pragma once
#include <string>
#include <vector>

#include "host.h"

namespace dnet {

// "up" (active/associated), "no-cable", "unknown" (no status line), or the status with dashes ("down" and the like).
std::string parse_link_state(const std::string &ifconfig_out);
std::vector<std::string> parse_inet_addresses(const std::string &ifconfig_inet_out);
// "inet ADDR" of every interface that is UP, not loopback, not without carrier or disassociated: the endpoints a remote agent can reach.
struct Endpoint { std::string ifname, address; };
std::vector<Endpoint> parse_endpoints(const std::string &ifconfig_a_inet_out);

bool pseudo_driver(const std::string &ifname, const std::string &cloners);
struct Unattached { std::string selector, cls, description; };  // cls: "ethernet" or "wireless"; selector like "pci0:3:0:0"
std::vector<Unattached> parse_unattached_pci(const std::string &pciconf_lv_out);

// "rtw880" -> ("rtw88", "0"), ("rtw8", "80"), ("rtw", "880"): the ways to read a device name, shortest unit first.
std::vector<std::pair<std::string, std::string>> split_devname(const std::string &dev);

class Ifaces {
 public:
  explicit Ifaces(Host &h) : h_(h) {}
  std::vector<std::string> ether();                        // ifconfig -l ether, minus pseudo interfaces and the Apple T2 link
  std::vector<std::string> t2_links();
  std::vector<std::string> radios();                       // net.wlan.devices
  std::string link_state(const std::string &ifc);
  std::string address(const std::string &ifc);
  std::string kind(const std::string &ifc);                // "usb" or "wired"
  std::string description(const std::string &ifc);
  bool is_t2(const std::string &ifc);                      // cdce(4) on USB 05ac:8233 behind a ueN
  std::string wlan_parent(const std::string &wlan = "wlan0");
  std::vector<Unattached> unattached();                    // network functions with no driver: PCI, then USB
  std::vector<Endpoint> endpoints();
  std::string default_interface();
  std::string sysctl(const std::string &name);
 private:
  Host &h_;
};

}  // namespace dnet
