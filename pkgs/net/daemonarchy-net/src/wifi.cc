#include "wifi.h"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <map>
#include <regex>

#include "t2link.h"

namespace dnet {

std::vector<AccessPoint> parse_scan(const std::string &out) {
  std::vector<AccessPoint> v;
  size_t width = 0;
  static const std::regex macre("^([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}$");
  static const std::regex sae("(^|[^A-Za-z])SAE([^A-Za-z]|$)");
  static const std::regex x1("8021X|802\\.1X|EAP|key-?mgmt[ =]*1X", std::regex::icase);
  for (auto &l : split(out, '\n')) {
    size_t b = l.find("BSSID");
    if (l.find("SSID") != std::string::npos && b != std::string::npos) { width = b; continue; }
    if (width == 0 || l.size() <= width) continue;
    std::string ssid = l.substr(0, width);
    while (!ssid.empty() && isspace((unsigned char)ssid.back())) ssid.pop_back();
    auto f = split_ws(l.substr(width));
    if (ssid.empty() || f.size() < 5 || !std::regex_match(f[0], macre)) continue;
    AccessPoint ap;
    ap.ssid = ssid;
    ap.bssid = lower(f[0]);
    ap.channel = atoi(f[1].c_str());
    auto sn = split(f[3], ':');
    if (!sn.empty() && !sn[0].empty()) ap.signal = atoi(sn[0].c_str());
    std::string rest = l.substr(width);
    // After BSSID, CHAN, RATE, S:N, INT comes CAPS (letters such as E, P, S) and then information element names (RSN, WPA, WME, ...).
    std::string caps = f.size() > 5 ? f[5] : "";
    bool privacy = caps.find('P') != std::string::npos;
    bool rsn = has_word(rest, "RSN") || rest.find("RSN<") != std::string::npos;
    bool wpa = has_word(rest, "WPA") || rest.find("WPA<") != std::string::npos;
    ap.sae = std::regex_search(rest, sae);
    if (std::regex_search(rest, x1)) ap.security = Security::Enterprise;
    else if (rsn || wpa) ap.security = Security::Personal;
    else if (privacy) ap.security = Security::Unsupported;  // privacy with no WPA/RSN element is WEP
    v.push_back(ap);
  }
  return v;
}

std::vector<AccessPoint> points_of(const std::vector<AccessPoint> &aps, const std::string &ssid) {
  std::vector<AccessPoint> v;
  for (auto &a : aps) if (a.ssid == ssid) v.push_back(a);
  std::stable_sort(v.begin(), v.end(), [](const AccessPoint &a, const AccessPoint &b) { return a.signal > b.signal; });
  // The same BSSID seen in several scans is one access point.
  std::vector<AccessPoint> u;
  for (auto &a : v) if (std::none_of(u.begin(), u.end(), [&](const AccessPoint &x) { return x.bssid == a.bssid; })) u.push_back(a);
  return u;
}

std::vector<AccessPoint> strongest_per_ssid(const std::vector<AccessPoint> &aps) {
  std::vector<AccessPoint> v = aps;
  std::stable_sort(v.begin(), v.end(), [](const AccessPoint &a, const AccessPoint &b) { return a.signal > b.signal; });
  std::vector<AccessPoint> u;
  for (auto &a : v) if (std::none_of(u.begin(), u.end(), [&](const AccessPoint &x) { return x.ssid == a.ssid; })) u.push_back(a);
  return u;
}

std::string check_profile(const Profile &p) {
  if (p.ssid.empty() || p.ssid.size() > 32) return "The network name must be 1 to 32 characters.";
  for (unsigned char c : p.ssid) if (c == 0 || c == '\n' || c == '\r') return "The network name has a character that cannot be used.";
  if (!p.bssid.empty() && !valid_bssid(p.bssid)) return "Invalid access-point address.";
  if (!p.country.empty() && !valid_country(p.country)) return "The country is two capital letters, like US or DE.";
  if (!p.psk.empty()) {
    bool hex64 = p.psk.size() == 64 && std::all_of(p.psk.begin(), p.psk.end(), [](unsigned char c) { return isxdigit(c); });
    if (!hex64 && (p.psk.size() < 8 || p.psk.size() > 63)) return "A Wi-Fi password is 8 to 63 characters (or 64 hexadecimal digits).";
    for (unsigned char c : p.psk) if (c < 0x20 || c == 0x7f) return "The password has a control character, which Wi-Fi does not accept.";
  }
  return "";
}

std::string wpa_config(const Profile &p, const std::string &ctrl_dir) {
  std::string o = "ctrl_interface=" + ctrl_dir + "\nupdate_config=0\n";
  if (!p.country.empty()) o += "country=" + p.country + "\n";
  o += "network={\n\tssid=" + hex_encode(p.ssid) + "\n";
  if (p.hidden) o += "\tscan_ssid=1\n";
  if (!p.bssid.empty()) o += "\tbssid=" + lower(p.bssid) + "\n";
  if (p.psk.empty()) {
    o += "\tkey_mgmt=NONE\n";
  } else {
    o += "\tkey_mgmt=WPA-PSK WPA-PSK-SHA256 SAE\n\tieee80211w=1\n";
    bool hex64 = p.psk.size() == 64 && std::all_of(p.psk.begin(), p.psk.end(), [](unsigned char c) { return isxdigit(c); });
    o += hex64 ? "\tpsk=" + p.psk + "\n" : "\tpsk=\"" + p.psk + "\"\n";
  }
  o += "}\n";
  return o;
}

std::string Wifi::state() {
  for (auto &l : split(h_.run({"wpa_cli", "-i", "wlan0", "status"}, 10).out, '\n')) {
    size_t eq = l.find('=');
    if (eq != std::string::npos && l.substr(0, eq) == "wpa_state") return trim(l.substr(eq + 1));
  }
  return "";
}

std::string Wifi::create(const std::string &radio, const std::string &country) {
  Ifaces net(h_);
  if (net.wlan_parent("wlan0") != radio) {
    h_.run({"ifconfig", "wlan0", "destroy"}, 10);
    RunResult r;
    if (!country.empty()) r = h_.run({"ifconfig", "wlan0", "create", "wlandev", radio, "country", country}, 20);
    if (country.empty() || !r.ok()) {
      if (!country.empty()) {
        log_.line("create wlan0 with country " + country + " failed (" + trim(r.out) + "); trying without");
        // the interface may exist although ifconfig complained (a missing /etc/regdomain.xml makes it exit non-zero after creating it)
        if (net.wlan_parent("wlan0") == radio) r.status = 0;
        else { h_.run({"ifconfig", "wlan0", "destroy"}, 10); r = RunResult(); }
      }
      if (!r.ok()) r = h_.run({"ifconfig", "wlan0", "create", "wlandev", radio}, 20);
    }
    if (!r.ok() && net.wlan_parent("wlan0") == radio) {
      log_.line("ifconfig wlan0 create reported \"" + trim(r.out) + "\" but wlan0 exists on " + radio + "; continuing");
      r.status = 0;
    }
    if (!r.ok()) { log_.line("create wlan0 on " + radio + ": " + trim(r.out)); return "Could not create the Wi-Fi interface on " + radio + "."; }
  } else if (!country.empty()) {
    h_.run({"ifconfig", "wlan0", "country", country}, 10);
  }
  h_.run({"ifconfig", "wlan0", "up"}, 10);
  return "";
}

std::vector<AccessPoint> Wifi::scan(int rounds) {
  std::vector<AccessPoint> all;
  for (int i = 0; i < rounds; i++) {
    h_.run({"ifconfig", "wlan0", "up", "scan"}, 30);
    auto got = parse_scan(h_.run({"ifconfig", "-v", "wlan0", "list", "scan"}, 20).out);
    all.insert(all.end(), got.begin(), got.end());
    if (i + 1 < rounds) h_.sleep_s(3);
  }
  return all;
}

std::string Wifi::connect(const Profile &p) {
  std::string why = check_profile(p);
  if (!why.empty()) return why;
  // A client started by ifconfig_DEFAULT=DHCP before this radio had an authenticated link would compete for the lease: take over wlan0's DHCP after WPA.
  stop_dhclient_for(h_, p_.dhclient_piddir, "wlan0", log_);
  mkdirs(p_.wpa_conf.substr(0, p_.wpa_conf.find_last_of('/')), 0755);
  if (!write_atomic(p_.wpa_conf, wpa_config(p, p_.wpa_ctrl), 0600)) return "Could not write the Wi-Fi configuration.";
  h_.run({"pkill", "-f", "wpa_supplicant.*wlan0"}, 5);
  if (!h_.run({"wpa_supplicant", "-B", "-i", "wlan0", "-c", p_.wpa_conf}, 20).ok()) return "Could not start the Wi-Fi authenticator.";
  // Wait for the completed key exchange, not just 802.11 association.
  std::string st;
  int tries = 0;
  for (; tries < auth_timeout_s; tries++) {
    st = state();
    if (st == "COMPLETED") break;
    h_.sleep_s(1);
  }
  if (st != "COMPLETED") {
    std::string m = "Wi-Fi authentication did not complete in " + std::to_string(auth_timeout_s) + " seconds (last state: " + (st.empty() ? "unknown" : st) + ").";
    if (!p.psk.empty() && (st == "4WAY_HANDSHAKE" || st == "DISCONNECTED" || st == "ASSOCIATED" || st == "ASSOCIATING")) m += " The password may be wrong.";
    else if (st == "SCANNING" || st == "INACTIVE") m += " The network was not found; check the name, or choose hidden network.";
    return m;
  }
  if (!h_.run({"dhclient", "wlan0"}, dhcp_timeout_s).ok()) return "Wi-Fi authenticated, but DHCP did not assign an address within " + std::to_string(dhcp_timeout_s) + " seconds.";
  if (Ifaces(h_).address("wlan0").empty()) return "Wi-Fi authenticated, but no IP address is available.";
  return "";
}

// ---- the retained profile

static bool owned_regular(const std::string &path) {
  struct stat st;
  return lstat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == geteuid();
}

std::string Wifi::active_profile_path() {
  for (auto &pid : split_ws(h_.run({"pgrep", "-x", "wpa_supplicant"}, 5).out)) {
    if (pid.find_first_not_of("0123456789") != std::string::npos) continue;
    std::string cmd = " " + join(split_ws(h_.run({"ps", "-p", pid, "-o", "command="}, 5).out), " ") + " ";
    if (cmd.find(" -i wlan0 ") == std::string::npos && cmd.find(" -iwlan0 ") == std::string::npos) continue;
    size_t c = cmd.find(" -c ");
    if (c == std::string::npos) continue;
    size_t e = cmd.find(' ', c + 4);
    std::string path = cmd.substr(c + 4, e - c - 4);
    if (!path.empty() && path[0] == '/' && owned_regular(path)) return path;
  }
  return "";
}

static bool volatile_files(const std::string &conf) {
  static const std::regex re("^[ \t]*(ca_cert|ca_path|client_cert|private_key|pac_file|dh_file)[ \t]*=[ \t]*\"?/(tmp|var/run|var/tmp)/");
  for (auto &l : split(conf, '\n')) if (std::regex_search(l, re)) return true;
  return false;
}

std::string Wifi::save() {
  Ifaces net(h_);
  if (net.address("wlan0").empty()) return "Wi-Fi needs an IPv4 address before its profile can be retained.";
  if (state() != "COMPLETED") return "Wi-Fi authentication is not complete.";
  std::string path = active_profile_path();
  if (path.empty()) return "The active Wi-Fi profile is not a readable root-owned file.";
  std::string conf;
  if (!read_file(path, &conf)) return "The active Wi-Fi profile could not be read.";
  if (volatile_files(conf)) return "A Wi-Fi certificate or key is on volatile storage. Move it to persistent root-only storage before saving this profile.";
  if (conf.size() > 65536) return "The Wi-Fi profile is larger than 64 KiB.";
  std::string parent = net.wlan_parent("wlan0");
  if (!valid_ifname(parent)) return "The radio behind wlan0 is unknown.";
  const std::string &d = p_.debug_state;
  struct stat st;
  if (lstat(d.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != geteuid()) {
    // Without a debug grant there is nothing to ride with: the directory is created private to root so a later grant adopts it.
    if (!mkdirs(d, 0700)) return "The debug state directory could not be created.";
  }
  if (!write_atomic(d + "/wifi.conf", conf, 0600, true) || !write_atomic(d + "/wifi-parent", parent + "\n", 0600, true)) return "Could not retain the Wi-Fi profile.";
  log_.line("saved the Wi-Fi profile (" + parent + ") with the debug grant");
  return "";
}

std::string Wifi::restore() {
  const std::string &d = p_.debug_state;
  struct stat st;
  if (lstat(d.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() || !owned_regular(d + "/wifi.conf") || !owned_regular(d + "/wifi-parent"))
    return "No retained Wi-Fi profile.";
  Ifaces net(h_);
  if (!net.address("wlan0").empty()) return "";  // already connected
  std::string parent;
  read_file(d + "/wifi-parent", &parent);
  parent = trim(parent);
  if (!valid_ifname(parent)) return "The retained Wi-Fi profile names no usable radio.";
  if (net.link_state(parent) == "unknown" && h_.run({"ifconfig", parent}, 5).status != 0) {
    // The radio's driver may be unloaded since the profile was saved.
    if (starts_with(parent, "brcmfmac")) h_.run({"kldload", "if_brcmfmac"}, 20);
  }
  std::string conf;
  read_file(d + "/wifi.conf", &conf);
  if (h_.run({"ifconfig", "wlan0"}, 5).ok()) {
    if (net.wlan_parent("wlan0") != parent) return "wlan0 is on another radio than the retained profile.";
  } else if (!h_.run({"ifconfig", "wlan0", "create", "wlandev", parent}, 20).ok()) {
    return "Could not create wlan0 on " + parent + ".";
  }
  h_.run({"ifconfig", "wlan0", "up"}, 10);
  if (active_profile_path().empty() && !h_.run({"wpa_supplicant", "-B", "-i", "wlan0", "-c", d + "/wifi.conf"}, 20).ok()) return "Could not start the Wi-Fi authenticator.";
  std::string pid;
  if (read_file(p_.dhclient_piddir + "/dhclient.wlan0.pid", &pid)) {
    pid = trim(pid);
    if (!pid.empty() && pid.find_first_not_of("0123456789") == std::string::npos) {
      std::string cmd = trim(h_.run({"ps", "-p", pid, "-o", "command="}, 5).out);
      if (cmd.find("dhclient: wlan0") != std::string::npos || cmd.find("dhclient wlan0") != std::string::npos) return "";
    }
  }
  h_.run({"dhclient", "-b", "wlan0"}, 20);
  return "";
}

}  // namespace dnet
