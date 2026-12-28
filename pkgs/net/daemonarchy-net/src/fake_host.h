// Test double: a small simulated FreeBSD network stack behind Host::run. It answers the commands daemonarchy-net issues (ifconfig, sysctl, route, arp,
// ping, dhclient, wpa_cli, pciconf, devctl, dmesg, ...) from a table of interfaces, and records every command so tests can assert on what was run.
#pragma once
#include <algorithm>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <sstream>

#include "host.h"
#include "util.h"

namespace dnet {

struct FakeIf {
  std::string name, desc = "Test adapter", link = "active", addr, mac = "00:11:22:33:44:55";
  bool up = false;
  // what a DHCP server would hand this interface (empty offer_addr: no server answers)
  std::string offer_addr, offer_gw, offer_dns, offer_ntp, offer_domain;
  std::string parent;           // for wlan0
  std::string usb;              // "yes" when behind a USB hub
};

class FakeHost : public Host {
 public:
  std::map<std::string, FakeIf> ifs;
  std::vector<std::string> ether_order;
  std::map<std::string, std::string> sysctls;
  std::map<std::string, std::string> files_out;       // not used by Host; tests read the real temp dir
  std::string route_gw, route_if;                      // the default route
  std::set<std::string> arp_ok;                        // gateways that answer ARP, "GW on IF"
  std::set<std::string> programs = {"sntp", "ntpdate", "devmatch", "openssl", "usbconfig"};
  std::string dmesg_text, pciconf_lv, pciconf_l_dev, devmatch_out;
  std::string wlan_ap_psk, wlan_ap_ssid;               // the virtual access point: joins succeed only with this password (empty: open)
  bool wpa_running = false;
  std::string wpa_state = "DISCONNECTED";
  std::string wpa_conf_text;
  long clock = 1798000000;
  std::vector<std::string> calls;
  std::map<std::string, std::function<RunResult(const std::vector<std::string> &)>> hooks;  // by argv[0] + " " + argv[1] prefix; first match wins
  std::string scan_output;
  bool sntp_ok = true;
  std::mutex mu;

  RunResult run(const std::vector<std::string> &a, int = 0) override {
    std::lock_guard<std::mutex> g(mu);
    calls.push_back(join(a, " "));
    RunResult r;
    r.status = 0;
    std::string c = join(a, " ");
    for (auto &h : hooks) if (starts_with(c, h.first)) return h.second(a);
    if (a.empty()) return r;
    const std::string &p = a[0];
    if (p == "ifconfig") return ifconfig(a);
    if (p == "sysctl" && a.size() >= 3) {
      auto it = sysctls.find(a[2]);
      if (it == sysctls.end()) { r.status = 1; return r; }
      r.out = it->second + "\n";
      return r;
    }
    if (p == "devinfo") { r.out = ifs.count(a.back()) && ifs[a.back()].usb == "yes" ? "nexus0 pci0 uhub0 ue0\n" : "nexus0 pci0 pcib0\n"; return r; }
    if (p == "route") return route(a);
    if (p == "ping") return r;
    if (p == "arp" && a.size() >= 3) {
      for (auto &e : arp_ok) {
        size_t on = e.find(" on ");
        if (e.substr(0, on) == a[2]) r.out = "? (" + a[2] + ") at 02:00:00:00:00:01 on " + e.substr(on + 4) + " [ethernet]\n";
      }
      if (r.out.empty()) r.out = a[2] + " (" + a[2] + ") -- no entry\n";
      return r;
    }
    if (p == "dhclient") return dhclient(a);
    if (p == "dmesg") { r.out = dmesg_text; return r; }
    if (p == "pciconf" && a.size() >= 2 && a[1] == "-lv") { r.out = pciconf_lv; return r; }
    if (p == "pciconf" && a.size() >= 3 && a[1] == "-l") { r.out = pciconf_l_dev; return r; }
    if (p == "usbconfig") return r;
    if (p == "devmatch") { r.out = devmatch_out; return r; }
    if (p == "wpa_supplicant") { wpa_running = true; read_file(a.back(), &wpa_conf_text); evaluate_wpa(); return r; }
    if (p == "wpa_cli") { r.out = std::string("bssid=02:00:00:00:00:02\nwpa_state=") + (wpa_running ? wpa_state : "DISCONNECTED") + "\n"; return r; }
    if (p == "sntp" || p == "ntpdate") { if (sntp_ok) clock = 1798100000; r.status = sntp_ok ? 0 : 1; return r; }
    if (p == "openssl" || p == "pkill" || p == "kill" || p == "devctl" || p == "kldload") return r;
    if (p == "pgrep" || p == "ps") { r.status = 1; return r; }
    r.status = 127;
    return r;
  }
  bool have(const std::string &p) override { return programs.count(p) > 0; }
  void sleep_s(double) override {}
  long now() override { return clock; }

  FakeIf &add(const std::string &name, const std::string &desc = "Test adapter") {
    FakeIf f;
    f.name = name;
    f.desc = desc;
    ifs[name] = f;
    ether_order.push_back(name);
    sysctls["dev." + name.substr(0, name.find_first_of("0123456789")) + "." + name.substr(name.find_first_of("0123456789")) + ".%desc"] = desc;
    return ifs[name];
  }

 private:
  std::string status_line(const FakeIf &f) {
    if (starts_with(f.name, "wlan")) return f.link == "active" ? "associated" : "no carrier";
    return f.link == "no carrier" ? "no carrier" : f.link;
  }
  RunResult ifconfig(const std::vector<std::string> &a) {
    RunResult r;
    r.status = 0;
    if (a.size() >= 2 && a[1] == "-l") { r.out = join(ether_order, " ") + "\n"; return r; }
    if (a.size() >= 2 && a[1] == "-C") { r.out = "bridge epair gif lo tap tun vlan wlan\n"; return r; }
    if (a.size() >= 3 && a[1] == "-a" && a[2] == "inet") {
      for (auto &n : ether_order) {
        auto &f = ifs[n];
        r.out += n + ": flags=8843<" + (f.up ? "UP," : "") + "BROADCAST,RUNNING> metric 0 mtu 1500\n\tether " + f.mac + "\n" + (f.addr.empty() ? "" : "\tinet " + f.addr + " netmask 0xffffff00 broadcast x\n") +
                 "\tstatus: " + status_line(f) + "\n";
      }
      r.out += "lo0: flags=8049<UP,LOOPBACK,RUNNING,MULTICAST> metric 0 mtu 16384\n\tinet 127.0.0.1 netmask 0xff000000\n";
      return r;
    }
    if (a.size() >= 2 && a[1] == "-v") { r.out = scan_output; return r; }
    if (a.size() < 2) return r;
    const std::string &n = a[1];
    if (a.size() >= 3 && a[2] == "create") {
      std::string dev;
      for (size_t i = 3; i + 1 < a.size(); i++) if (a[i] == "wlandev") dev = a[i + 1];
      FakeIf f; f.name = n; f.parent = dev; f.up = false; f.link = "no carrier";
      ifs[n] = f;
      ether_order.push_back(n);
      sysctls["net.wlan.0.%parent"] = dev;
      return r;
    }
    if (a.size() >= 3 && a[2] == "destroy") {
      ifs.erase(n);
      ether_order.erase(std::remove(ether_order.begin(), ether_order.end(), n), ether_order.end());
      sysctls.erase("net.wlan.0.%parent");
      return r;
    }
    auto it = ifs.find(n);
    if (it == ifs.end()) { r.status = 1; r.out = "ifconfig: interface " + n + " does not exist\n"; return r; }
    FakeIf &f = it->second;
    if (a.size() == 2) {
      r.out = n + ": flags=" + std::string(f.up ? "8843<UP,BROADCAST,RUNNING>" : "8802<BROADCAST>") + " metric 0 mtu 1500\n\tether " + f.mac + "\n" +
              (f.addr.empty() ? "" : "\tinet " + f.addr + " netmask 0xffffff00 broadcast x\n") + "\tstatus: " + status_line(f) + "\n";
      return r;
    }
    if (a[2] == "inet" && a.size() == 3) { if (!f.addr.empty()) r.out = "\tinet " + f.addr + " netmask 0xffffff00\n"; return r; }
    if (a[2] == "ether") { r.out = "\tether " + f.mac + "\n"; return r; }
    if (a[2] == "inet6") { r.out = "\tinet6 fe80::1%" + n + " prefixlen 64 scopeid 0x2\n"; return r; }
    if (a[2] == "up") { f.up = true; return r; }
    if (a[2] == "inet" && a.size() >= 5 && a[4] == "-alias") { f.addr.clear(); return r; }
    if (a[2] == "inet" && a.size() >= 5) { f.addr = a[3].substr(0, a[3].find('/')); f.up = true; return r; }
    return r;
  }
  RunResult route(const std::vector<std::string> &a) {
    RunResult r;
    r.status = 0;
    if (a.size() >= 3 && a[1] == "-n" && a[2] == "get") {
      if (route_if.empty()) { r.status = 1; r.out = "route: writing to routing socket: not in table\n"; return r; }
      r.out = "   route to: default\n    gateway: " + route_gw + "\n  interface: " + route_if + "\n";
      return r;
    }
    std::string verb;
    for (auto &x : a) if (x == "delete" || x == "add" || x == "change") verb = x;
    if (verb == "delete") { route_gw.clear(); route_if.clear(); }
    else if (verb == "add" || verb == "change") {
      route_gw = a.back();
      route_if.clear();
      for (auto &kv : ifs) if (!kv.second.addr.empty() && starts_with(route_gw, kv.second.addr.substr(0, kv.second.addr.rfind('.') + 1))) route_if = kv.first;
    }
    return r;
  }
  RunResult dhclient(const std::vector<std::string> &a) {
    RunResult r;
    r.status = 0;
    std::string ifc = a.back(), leasefile;
    for (size_t i = 1; i + 1 < a.size(); i++) if (a[i] == "-l") leasefile = a[i + 1];
    auto it = ifs.find(ifc);
    if (it == ifs.end()) { r.status = 1; return r; }
    FakeIf &f = it->second;
    if (f.offer_addr.empty()) { r.status = 1; r.out = "No DHCPOFFERS received.\n"; return r; }
    f.addr = f.offer_addr;
    f.up = true;
    std::string lease = "lease {\n  interface \"" + ifc + "\";\n  fixed-address " + f.offer_addr + ";\n  option subnet-mask 255.255.255.0;\n";
    if (!f.offer_gw.empty()) lease += "  option routers " + f.offer_gw + ";\n";
    if (!f.offer_dns.empty()) lease += "  option domain-name-servers " + f.offer_dns + ";\n";
    if (!f.offer_ntp.empty()) lease += "  option ntp-servers " + f.offer_ntp + ";\n";
    if (!f.offer_domain.empty()) lease += "  option domain-name \"" + f.offer_domain + "\";\n";
    lease += "}\n";
    if (leasefile.empty()) leasefile = boot_lease_dir + "/dhclient.leases." + ifc;
    write_atomic(leasefile, lease);
    r.out = "bound to " + f.offer_addr + "\n";
    return r;
  }
  void evaluate_wpa() {
    // The virtual access point: the supplicant reaches COMPLETED when the configured network is ours and the password is right.
    bool ssid_ok = wpa_conf_text.find("ssid=" + hex_encode(wlan_ap_ssid) + "\n") != std::string::npos;
    bool open = wlan_ap_psk.empty();
    bool psk_ok = open ? wpa_conf_text.find("key_mgmt=NONE") != std::string::npos : wpa_conf_text.find("psk=\"" + wlan_ap_psk + "\"") != std::string::npos;
    wpa_state = ssid_ok ? (psk_ok ? "COMPLETED" : "4WAY_HANDSHAKE") : "SCANNING";
    if (wpa_state == "COMPLETED" && ifs.count("wlan0")) { ifs["wlan0"].link = "active"; ifs["wlan0"].up = true; }
  }
 public:
  std::string boot_lease_dir = "/var/db";
};

}  // namespace dnet
