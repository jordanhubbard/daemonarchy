// daemonarchy-net Wi-Fi: scan, choose, join (open, WPA2-Personal, WPA3-Personal/SAE, hidden networks, a chosen access point), the regulatory
// domain, and the saved profile that rides with the remote-debug grant. Enterprise (802.1X) networks are not joined here: they are reported as such.
#pragma once
#include <string>
#include <vector>

#include "host.h"
#include "ifinfo.h"
#include "util.h"

namespace dnet {

enum class Security { Open, Personal, Enterprise, Unsupported };  // Unsupported: WEP or a secured network with no usable key management
struct AccessPoint {
  std::string ssid, bssid;
  int channel = 0;
  int signal = -127;   // dBm, signal of the S:N column
  Security security = Security::Open;
  bool sae = false;    // the scan shows SAE (WPA3) offered
};
// Output of `ifconfig -v wlan0 list scan`. The SSID column is padded to the widest name, so it is cut at the BSSID column, not at whitespace.
std::vector<AccessPoint> parse_scan(const std::string &out);
// One entry per SSID, strongest first; a network is listed once however many access points carry it.
std::vector<AccessPoint> strongest_per_ssid(const std::vector<AccessPoint> &aps);
std::vector<AccessPoint> points_of(const std::vector<AccessPoint> &aps, const std::string &ssid);  // strongest first

struct Profile {
  std::string ssid;
  std::string psk;      // empty for an open network; 8..63 printable characters, or 64 hex digits
  bool hidden = false;
  std::string bssid;    // pin one access point, or empty
  std::string country;  // two capital letters, or empty (kernel default)
};
// Empty string when the profile is acceptable, otherwise the reason in plain words.
std::string check_profile(const Profile &p);
// A wpa_supplicant.conf for one network: the SSID in hex (any bytes are safe), WPA-PSK, WPA-PSK-SHA256 and SAE offered together with optional
// protected management frames, so WPA2, WPA3 and transition-mode networks all join; key_mgmt NONE for an open network.
std::string wpa_config(const Profile &p, const std::string &ctrl_dir);

class Wifi {
 public:
  Wifi(Host &h, const Paths &p, const Log &log) : h_(h), p_(p), log_(log) {}
  int auth_timeout_s = 45;
  int dhcp_timeout_s = 60;
  // Make wlan0 on the radio (moving it from another when needed). Returns "" or a message.
  std::string create(const std::string &radio, const std::string &country);
  std::vector<AccessPoint> scan(int rounds = 4);        // keeps the results of several scans: a new radio may answer with one BSSID at a time
  std::string connect(const Profile &p);                // "" on success, otherwise what to tell the person
  std::string state();                                  // wpa_state of wlan0
  // The retained profile: kept in the debug grant's state directory next to the radio that carries it.
  std::string save();
  std::string restore();
 private:
  Host &h_;
  const Paths &p_;
  const Log &log_;
  std::string active_profile_path();
};

}  // namespace dnet
