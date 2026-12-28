#include "ifinfo.h"

#include <regex>
#include <set>
#include <sstream>

#include "util.h"

namespace dnet {

static std::vector<std::string> lines(const std::string &s) { return split(s, '\n'); }

std::string parse_link_state(const std::string &out) {
  for (auto &l : lines(out)) {
    size_t p = l.find("status:");
    if (p == std::string::npos) continue;
    std::string st = trim(l.substr(p + 7));
    if (st == "active" || st == "associated") return "up";
    if (st == "no carrier") return "no-cable";
    if (st.empty()) return "unknown";
    for (auto &c : st) if (c == ' ') c = '-';
    return st;
  }
  return "unknown";
}

std::vector<std::string> parse_inet_addresses(const std::string &out) {
  std::vector<std::string> v;
  for (auto &l : lines(out)) {
    auto w = split_ws(l);
    if (w.size() >= 2 && w[0] == "inet") v.push_back(w[1]);
  }
  return v;
}

std::vector<Endpoint> parse_endpoints(const std::string &out) {
  std::vector<Endpoint> res;
  std::string ifc;
  bool up = false, unavailable = false;
  std::vector<std::string> addrs;
  auto emit = [&] {
    if (!ifc.empty() && up && !unavailable) for (auto &a : addrs) res.push_back({ifc, a});
  };
  for (auto &l : lines(out)) {
    if (l.empty()) continue;
    if (!isspace((unsigned char)l[0])) {
      emit();
      size_t c = l.find(':');
      ifc = c == std::string::npos ? l : l.substr(0, c);
      up = l.find("<UP,") != std::string::npos || l.find(",UP,") != std::string::npos || l.find(",UP>") != std::string::npos || l.find("<UP>") != std::string::npos;
      unavailable = l.find("LOOPBACK") != std::string::npos;
      addrs.clear();
      continue;
    }
    auto w = split_ws(l);
    if (w.size() >= 2 && w[0] == "inet" && w[1].compare(0, 4, "127.") != 0 && w[1] != "0.0.0.0") addrs.push_back(w[1]);
    if (l.find("status: no carrier") != std::string::npos || l.find("status: disassociated") != std::string::npos) unavailable = true;
  }
  emit();
  return res;
}

bool pseudo_driver(const std::string &ifname, const std::string &cloners) {
  std::string drv = ifname.substr(0, ifname.find_first_of("0123456789"));
  static const std::set<std::string> fixed = {"lo", "tun", "tap", "gif", "gre", "stf", "pflog", "pfsync", "enc", "bridge", "epair", "vlan", "lagg", "wg", "ipsec", "ovpn",
                                              "me", "vxlan", "carp", "faith", "disc", "usbus", "ipfw", "ipfwlog", "edsc", "pflow", "wlan"};
  if (fixed.count(drv)) return true;
  return has_word(cloners, drv);
}

std::vector<Unattached> parse_unattached_pci(const std::string &out) {
  std::vector<Unattached> res;
  std::string sel, cls, vendor, desc;
  auto flush = [&] { if (!sel.empty()) res.push_back({sel, cls, desc.empty() ? vendor : desc}); sel.clear(); };
  static const std::regex head("^(none[0-9]+@pci[^:]*:[^:]*:[^:]*:[^:]*):\\s.*class=0x02(00|80)[0-9a-f]*");
  auto unq = [](std::string v) {
    size_t eq = v.find('=');
    v = trim(eq == std::string::npos ? v : v.substr(eq + 1));
    if (!v.empty() && v.front() == '\'') v.erase(0, 1);
    if (!v.empty() && v.back() == '\'') v.pop_back();
    return v;
  };
  for (auto &l : lines(out)) {
    if (l.empty()) continue;
    if (!isspace((unsigned char)l[0])) {
      flush();
      std::smatch m;
      if (!std::regex_search(l, m, head)) continue;
      sel = m[1].str();
      sel = sel.substr(sel.find('@') + 1);
      cls = m[2].str() == "80" ? "wireless" : "ethernet";
      vendor.clear();
      desc.clear();
      continue;
    }
    if (sel.empty()) continue;
    std::string t = trim(l);
    if (starts_with(t, "vendor")) vendor = unq(t);
    else if (starts_with(t, "device")) desc = vendor + " " + unq(t);
  }
  flush();
  return res;
}

std::string Ifaces::sysctl(const std::string &name) {
  auto r = h_.run({"sysctl", "-n", name}, 5);
  return r.ok() ? trim(r.out) : "";
}

bool Ifaces::is_t2(const std::string &ifc) {
  static const std::regex ue("^ue([0-9]+)$");
  std::smatch m;
  if (!std::regex_match(ifc, m, ue)) return false;
  std::string parent = sysctl("net.ue." + m[1].str() + ".%parent");
  static const std::regex cdce("^cdce([0-9]+)$");
  std::smatch c;
  if (!std::regex_match(parent, c, cdce)) return false;
  std::string pnp = " " + sysctl("dev.cdce." + c[1].str() + ".%pnpinfo") + " ";
  return pnp.find(" vendor=0x05ac ") != std::string::npos && pnp.find(" product=0x8233 ") != std::string::npos;
}

std::vector<std::string> Ifaces::t2_links() {
  std::vector<std::string> v;
  auto r = h_.run({"ifconfig", "-l", "ether"}, 10);
  for (auto &i : split_ws(r.out)) if (is_t2(i)) v.push_back(i);
  return v;
}

std::vector<std::string> Ifaces::ether() {
  std::vector<std::string> v;
  std::string cloners = h_.run({"ifconfig", "-C"}, 10).out;
  cloners = " " + join(split_ws(cloners), " ") + " ";
  for (auto &i : split_ws(h_.run({"ifconfig", "-l", "ether"}, 10).out)) {
    if (pseudo_driver(i, cloners) || is_t2(i)) continue;
    v.push_back(i);
  }
  return v;
}

std::vector<std::string> Ifaces::radios() { return split_ws(sysctl("net.wlan.devices")); }
std::string Ifaces::link_state(const std::string &ifc) { return parse_link_state(h_.run({"ifconfig", ifc}, 5).out); }
std::string Ifaces::address(const std::string &ifc) {
  auto a = parse_inet_addresses(h_.run({"ifconfig", ifc, "inet"}, 5).out);
  return a.empty() ? "" : a[0];
}
std::string Ifaces::kind(const std::string &ifc) {
  if (starts_with(ifc, "ue")) return "usb";
  std::string path = " " + join(split_ws(h_.run({"devinfo", "-p", ifc}, 5).out), " ") + " ";
  return path.find(" uhub") != std::string::npos || path.find(" usbus") != std::string::npos ? "usb" : "wired";
}
// A device name is its driver name and a unit number, but driver names may end in digits (rtw88, rtw89, brcmfmac...): "rtw880" is rtw88 unit 0. The
// kernel's sysctl tree decides, so every split is tried, shortest unit first.
std::vector<std::pair<std::string, std::string>> split_devname(const std::string &dev) {
  std::vector<std::pair<std::string, std::string>> v;
  size_t end = dev.size(), first_digit = dev.size();
  while (first_digit > 0 && isdigit((unsigned char)dev[first_digit - 1])) first_digit--;
  for (size_t cut = end - 1; cut >= first_digit && cut > 0; cut--) v.push_back({dev.substr(0, cut), dev.substr(cut)});
  return v;
}

std::string Ifaces::description(const std::string &ifc) {
  std::string d;
  // A USB Ethernet or tethering interface ueN is made by a USB driver (axe0, cdce1, urndis0...): its parent carries the hardware description.
  if (starts_with(ifc, "ue") && ifc.size() > 2) {
    std::string parent = sysctl("net.ue." + ifc.substr(2) + ".%parent");
    if (!parent.empty() && parent != ifc) {
      d = description(parent);
      if (d != "hardware description unavailable") return d;
      d.clear();
    }
  }
  for (auto &du : split_devname(ifc)) {
    d = sysctl("dev." + du.first + "." + du.second + ".%desc");
    if (!d.empty()) break;
  }
  if (d.empty()) {
    for (auto &l : lines(h_.run({"ifconfig", ifc}, 5).out)) {
      size_t p = l.find("description:");
      if (p != std::string::npos) { d = trim(l.substr(p + 12)); break; }
    }
  }
  return d.empty() ? "hardware description unavailable" : d;
}
std::string Ifaces::wlan_parent(const std::string &wlan) { return sysctl("net.wlan." + wlan.substr(4) + ".%parent"); }

std::vector<Unattached> Ifaces::unattached() {
  std::vector<Unattached> v = parse_unattached_pci(h_.run({"pciconf", "-lv"}, 20).out);
  if (h_.have("usbconfig")) {
    static const std::regex dev("^(ugen[0-9]+\\.[0-9]+): <(.*)>");
    static const std::regex like("802\\.11|wireless|wlan|wi-?fi|ethernet|(^|[^a-z])lan([^a-z]|$)|rndis|tether|network", std::regex::icase);
    static const std::regex driver("(^|\n)ugen[0-9.]+: [a-z_]+[0-9]+: ");
    for (auto &l : lines(h_.run({"usbconfig"}, 20).out)) {
      std::smatch m;
      if (!std::regex_search(l, m, dev) || !std::regex_search(m[2].str(), like)) continue;
      std::string out = h_.run({"usbconfig", "-d", m[1].str(), "show_ifdrv"}, 10).out;
      if (!std::regex_search(out, driver)) v.push_back({m[1].str(), "usb", m[2].str()});
    }
  }
  return v;
}

std::vector<Endpoint> Ifaces::endpoints() { return parse_endpoints(h_.run({"ifconfig", "-a", "inet"}, 10).out); }

std::string Ifaces::default_interface() {
  for (auto &l : lines(h_.run({"route", "-n", "get", "default"}, 5).out)) {
    auto w = split_ws(l);
    if (w.size() >= 2 && w[0] == "interface:") return w[1];
  }
  return "";
}

}  // namespace dnet
