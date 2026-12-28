// daemonarchy-net bring-up (NET-001): one pipeline for the live session's installer, the desktop installer's network page and unattended
// installs, so a network exists before and during an install.
//
//   discover      every wired, USB-tethering and wireless adapter, and network devices that have no driver yet; the Apple T2 link is set aside
//   dhcp          probe every wired candidate concurrently with bounded timeouts, record address, gateway, DNS and NTP per lease, pick the primary
//   dns           query pkg.FreeBSD.org directly at the DHCP-supplied servers, then public ones (never ping), write the answering servers to resolv.conf
//   clock         a time no earlier than the image build and inside the signing certificate's validity; sntp/ntpdate when it is wrong
//   firmware      blobs the kernel asked for and could not get: say what is missing, put media copies in place, make the driver try again
//   wifi-prepare  load drivers, attach radios, create wlan0
//   wifi-join     join the configured network (the screens do it interactively)
// Without a working wired lease, wifi-prepare and the join run first (generic firmware is local), then dns and clock over Wi-Fi.
//
// Every step is bounded and retryable and writes plain-language lines to state/report.STEP and details to the log; results are in state/result so
// another process can read them (`daemonarchy-net status`).
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "firmware.h"
#include "host.h"
#include "ifinfo.h"
#include "lease.h"
#include "netselect.h"
#include "util.h"
#include "wifi.h"

namespace dnet {

struct Answers {                // the answers an unattended install gives (install.conf net_* and wifi_*)
  std::string mode = "dhcp";    // dhcp | static | wifi
  std::string ifc;
  std::string addr, gw, dns;    // static: address/prefix, gateway, comma separated DNS servers; dns also adds a resolver to try first in any mode
  Profile wifi;
};

struct LeaseRec {
  std::string status = "no-lease";  // lease | no-lease | no-cable
  std::string address, gateway, dns, ntp, domain, source = "probe", link = "unknown";
  bool gateway_ok = false;
};

struct BringupConfig {
  std::string dns_name = "pkg.FreeBSD.org";
  std::vector<std::string> public_dns = {"1.1.1.1", "1.0.0.1", "8.8.8.8", "8.8.4.4", "9.9.9.9"};
  std::vector<std::string> ntp_servers = {"pool.ntp.org", "0.freebsd.pool.ntp.org"};
  int dhcp_timeout = 20, link_wait = 4, dns_timeout = 6, ntp_timeout = 8;
  long clock_floor_default = 1796083200;  // 2026-12-01 00:00 UTC, older than any 1.7 image
  long clock_max_age = 94608000;          // an image is not expected to install more than three years after its build
  std::function<std::vector<DnsProbe>(const std::vector<std::string> &, const std::string &, int, const std::string &)> dns_probe;  // tests
};

class Bringup {
 public:
  Bringup(Host &h, const Paths &p, BringupConfig c = {});
  Host &host() { return h_; }
  const Paths &paths() const { return p_; }

  // Called before each step starts (name, human label) and after it finishes with its report lines; the screens hook in here.
  std::function<void(const std::string &, const std::string &)> on_step;
  std::function<void(const std::string &, int, const std::vector<std::string> &)> on_done;

  void reset();
  int discover();
  int dhcp(const std::string &wanted = "");
  int use_primary(const std::string &ifc);
  int adopt(const std::string &ifc);                         // an interface configured outside the probe (Wi-Fi join, manual DHCP)
  int apply_static(const std::string &ifc, const std::string &cidr, const std::string &gw, const std::string &dns);
  int dns();
  int dns_with_fallback();
  int dns_user(const std::string &server);
  void dns_ensure();
  int clock();                                               // 0 usable, 1 wrong, 3 the image's certificate has expired
  int firmware();
  int wifi_prepare(const std::string &wanted = "");
  int wifi_join(const Profile &p);
  int pipeline(const Answers &a);                            // the unattended path; the screens call the same steps one by one
  int checks();                                              // dns-fallback, clock, firmware
  std::string report(const std::vector<std::string> &steps);
  std::string report_all();

  // What the steps found.
  std::string get(const std::string &key) const { return Kv(p_.state + "/result").get(key); }
  void set(const std::string &key, const std::string &v) { Kv(p_.state + "/result").set(key, v); }
  LeaseRec lease_of(const std::string &ifc) const;
  std::vector<std::string> wired() const;
  std::vector<std::string> ranked() const;
  std::string failure() const { return get("failure"); }
  Wifi &wifi() { return wifi_; }
  Ifaces &ifaces() { return net_; }
  std::vector<std::string> extra_dns;  // resolvers to try first (an answer's net_dns, or one the person typed)
  std::string country;                 // regulatory domain for the radio, or empty

 private:
  Host &h_;
  Paths p_;
  BringupConfig c_;
  Log log_;
  Ifaces net_;
  Wifi wifi_;
  std::string step_;
  std::vector<std::string> interfaces_;  // wired candidates in discovery order
  std::map<std::string, std::string> kinds_;
  void begin(const std::string &step);
  void say(const std::string &line);
  int run(const std::string &step, const std::string &label, const std::function<int()> &fn);
  NetSelect netselect();
  LeaseRec probe(const std::string &ifc);
  LeaseRec record(const std::string &ifc, const std::string &leasefile, const std::string &source, const std::string &link);
  int score(const std::string &ifc) const;
  void write_lease(const std::string &ifc, const LeaseRec &r);
  void write_resolv(const std::string &domain, const std::vector<std::string> &servers);
  int dns_try(const std::string &label, const std::vector<std::string> &servers);
  int clock_sync();
  std::string clock_status();
  long clock_floor();
  std::vector<std::string> read_report(const std::string &step) const;
};

}  // namespace dnet
