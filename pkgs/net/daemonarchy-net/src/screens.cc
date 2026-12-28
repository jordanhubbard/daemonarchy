#include "screens.h"

#include <algorithm>

namespace dnet {

static std::string security_word(const AccessPoint &ap) {
  switch (ap.security) {
    case Security::Open: return "open";
    case Security::Personal: return ap.sae ? "WPA3/WPA2" : "WPA2";
    case Security::Enterprise: return "enterprise";
    case Security::Unsupported: return "WEP";
  }
  return "";
}

std::string Screens::summary() {
  std::string o;
  auto &net = b_.ifaces();
  auto line = [&](const std::string &ifc, const std::string &what, const std::string &state, const std::string &addr) {
    o += (addr.empty() ? "  - " : "  * ") + ifc + "  " + what + "  " + state + "  " + addr + "\n    " + net.description(ifc) + "\n";
  };
  for (auto &ifc : b_.wired()) {
    std::string st = net.link_state(ifc);
    line(ifc, net.kind(ifc) == "usb" ? "USB network" : "Network", st == "up" ? "connected" : st == "no-cable" ? "no cable" : st, net.address(ifc));
  }
  for (auto &r : net.radios()) {
    bool mine = net.wlan_parent("wlan0") == r;
    line(r, "Wi-Fi", mine ? (net.link_state("wlan0") == "up" ? "connected" : "down") : "", mine ? net.address("wlan0") : "");
  }
  if (b_.wired().empty() && net.radios().empty()) o += "  No network adapter detected. A USB Ethernet adapter or phone tethering is enough to install.\n";
  std::string p = b_.get("primary");
  if (!p.empty()) o += "\nUsing " + p + " (" + net.address(p) + ") via " + b_.get("primary_gateway") + "\n";
  if (!b_.get("dns").empty()) o += "DNS: " + b_.get("dns") + " (" + b_.get("dns_source") + ")\n";
  if (!b_.get("clock").empty()) o += "Clock: " + b_.get("clock") + "\n";
  return o;
}

bool Screens::ask_country() {
  if (!b_.country.empty()) return true;
  for (;;) {
    std::string c = ui_.input("Country for Wi-Fi regulations: two capital letters such as US or DE (empty keeps the default)", "");
    if (c.empty()) return true;
    for (auto &ch : c) ch = (char)toupper((unsigned char)ch);
    if (valid_country(c)) { b_.country = c; return true; }
    ui_.notice("A country is two letters, like US or DE.");
  }
}

bool Screens::join_wifi(const std::string &radio) {
  ask_country();
  ui_.progress("Preparing Wi-Fi on " + radio + "...");
  if (b_.wifi_prepare(radio) != 0 || b_.get("wifi_radio").empty()) {
    std::string r = b_.report({"wifi-prepare"});
    ui_.notice(r.empty() ? "Could not use " + radio + "." : r);
    return false;
  }
  ui_.progress("Scanning for networks...");
  auto aps = b_.wifi().scan();
  auto nets = strongest_per_ssid(aps);
  if (nets.size() > 24) nets.resize(24);
  Ui::Items items;
  for (size_t i = 0; i < nets.size(); i++) items.push_back({"n" + std::to_string(i), nets[i].ssid + "   (" + std::to_string(nets[i].signal) + " dBm, " + security_word(nets[i]) + ")"});
  items.push_back({"other", "Other network (hidden or not listed)..."});
  std::string pick = ui_.menu("Wi-Fi network on " + radio, "Choose a network", items);
  Profile p;
  p.country = b_.country;
  AccessPoint chosen;
  bool listed = pick != "other";
  if (listed) {
    chosen = nets[std::stoul(pick.substr(1))];
    p.ssid = chosen.ssid;
  } else {
    p.ssid = ui_.input("Network name", "");
    if (p.ssid.empty()) return false;
    p.hidden = true;
  }
  if (listed && chosen.security == Security::Enterprise) {
    ui_.notice(p.ssid + " is an enterprise (802.1X) network. The installer joins open and password (WPA2/WPA3 personal) networks; use Ethernet or phone tethering to install, and set up the enterprise network on the installed system.");
    return false;
  }
  if (listed && chosen.security == Security::Unsupported) {
    ui_.notice(p.ssid + " uses WEP, which is not supported. Choose another network, or Ethernet.");
    return false;
  }
  if (listed) {
    auto points = points_of(aps, p.ssid);
    if (points.size() > 1) {
      Ui::Items ap = {{"auto", "Automatic (allow access point selection)"}};
      for (size_t i = 0; i < points.size() && i < 16; i++) ap.push_back({points[i].bssid, points[i].bssid + "  (signal " + std::to_string(points[i].signal) + " dBm, channel " + std::to_string(points[i].channel) + ")"});
      std::string a = ui_.menu("Access point for " + p.ssid, "Choose an access point", ap);
      if (a != "auto") p.bssid = a;
    }
  }
  if (!listed || chosen.security != Security::Open) p.psk = ui_.password(listed ? "Password for " + p.ssid : "Password (empty for an open network)");
  std::string why = check_profile(p);
  if (!why.empty()) { ui_.notice(why); return false; }
  ui_.progress("Connecting to " + p.ssid + "...");
  if (b_.wifi_join(p) != 0) {
    std::string e = b_.get("wifi_error");
    ui_.notice(e.empty() ? "Could not connect to " + p.ssid + "." : e);
    return false;
  }
  ui_.notice("Wi-Fi connected; address on wlan0: " + b_.ifaces().address("wlan0") + ".");
  return true;
}

bool Screens::set_static(const std::string &ifc) {
  std::string addr, gw, dns;
  for (;;) {
    addr = ui_.input("Address with prefix length, like 192.168.1.50/24", addr);
    if (valid_cidr(addr)) break;
    ui_.notice("That is not an address with a prefix length (like 192.168.1.50/24).");
  }
  for (;;) {
    gw = ui_.input("Gateway, like 192.168.1.1", gw);
    if (valid_ipv4(gw)) break;
    ui_.notice("That is not a gateway address.");
  }
  dns = ui_.input("DNS servers (comma separated)", "1.1.1.1");
  if (b_.apply_static(ifc, addr, gw, dns) != 0) { ui_.notice("Could not apply the static address to " + ifc + "."); return false; }
  for (auto &s : split(dns, ',')) { std::string t = trim(s); if (valid_ipv4(t) && std::find(b_.extra_dns.begin(), b_.extra_dns.end(), t) == b_.extra_dns.end()) b_.extra_dns.push_back(t); }
  return true;
}

void Screens::checks_with_prompts() {
  while (b_.dns_with_fallback() != 0) {
    ui_.notice(b_.report({"dns"}));
    if (!ui_.yesno("Enter a DNS server by hand?", true)) break;
    std::string s = ui_.input("DNS server address", "");
    if (b_.dns_user(s) == 0) break;
    ui_.notice(b_.report({"dns"}));
  }
  int c = b_.clock();
  if (c != 0) ui_.notice(b_.report({"clock"}));
  if (b_.firmware() != 0) ui_.notice(b_.report({"firmware"}));
}

int Screens::run(const Answers &a) {
  b_.on_step = [&](const std::string &, const std::string &label) { ui_.progress(label + "..."); };
  b_.reset();
  b_.discover();
  for (auto &s : split(a.dns, ',')) { std::string t = trim(s); if (!t.empty()) b_.extra_dns.push_back(t); }
  if (!a.wifi.country.empty()) b_.country = a.wifi.country;
  b_.dhcp(a.ifc);
  try {
    bool checked = false;
    for (;;) {
      std::string primary = b_.get("primary");
      if (!primary.empty() && !checked) { checks_with_prompts(); checked = true; }
      Ui::Items items;
      if (!primary.empty()) items.push_back({"continue", "Continue with " + primary});
      items.push_back({"retry", "Look again (ask for addresses on every wired adapter)"});
      for (auto &i : b_.wired()) items.push_back({"dhcp " + i, "Ask for an address on " + i});
      for (auto &i : b_.wired()) items.push_back({"static " + i, "Set up " + i + " by hand"});
      for (auto &r : b_.ifaces().radios()) items.push_back({"wifi " + r, "Join Wi-Fi with " + r});
      if (!primary.empty()) items.push_back({"dns", "Use a DNS server of my own"});
      items.push_back({"leave", "Continue without a network"});
      std::string pick = ui_.menu("Network", summary(), items);
      if (pick == "continue") return 0;
      if (pick == "leave") return primary.empty() ? 1 : 0;
      if (pick == "retry") { b_.discover(); b_.dhcp(""); checked = false; }
      else if (starts_with(pick, "dhcp ")) { b_.dhcp(pick.substr(5)); checked = false; }
      else if (starts_with(pick, "static ")) { if (set_static(pick.substr(7))) checked = false; }
      else if (starts_with(pick, "wifi ")) { if (join_wifi(pick.substr(5))) checked = false; }
      else if (pick == "dns") {
        std::string s = ui_.input("DNS server address", "");
        if (b_.dns_user(s) != 0) ui_.notice(b_.report({"dns"}));
      }
    }
  } catch (const Cancelled &) {
    return b_.get("primary").empty() ? 1 : 0;
  }
}

}  // namespace dnet
