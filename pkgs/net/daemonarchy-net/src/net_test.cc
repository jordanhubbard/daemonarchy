// net_test: daemonarchy-net on a simulated FreeBSD network stack (fake_host.h) and a temporary directory. No hardware, no root, no real network.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <thread>

#include "bringup.h"
#include "cli.h"
#include "dns.h"
#include "fake_host.h"
#include "firmware.h"
#include "ifinfo.h"
#include "lease.h"
#include "netselect.h"
#include "screens.h"
#include "t2link.h"
#include "ui.h"
#include "wifi.h"

using namespace dnet;

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { g_checks++; auto _a = (a); auto _b = (b); if (!(_a == _b)) { g_fail++; std::cerr << __FILE__ << ":" << __LINE__ << ": " #a " == " #b " failed: [" << _a << "] vs [" << _b << "]\n"; } } while (0)

static std::string tmpdir() {
  const char *base = getenv("TEST_TMPDIR");
  std::string t = std::string(base && *base ? base : "/tmp") + "/dnet_test_XXXXXX";
  std::vector<char> b(t.begin(), t.end());
  b.push_back(0);
  if (!mkdtemp(b.data())) abort();
  return b.data();
}
static Paths paths_in(const std::string &root) {
  Paths p;
  p.state = root + "/state";
  p.log = root + "/net.log";
  p.run = root + "/run";
  p.resolv = root + "/etc/resolv.conf";
  p.boot_leases = root + "/var/db";
  p.dhclient_piddir = root + "/piddir";
  p.wpa_conf = root + "/tmp/wpa_supplicant.conf";
  p.wpa_ctrl = "/var/run/wpa_supplicant";
  p.debug_state = root + "/debug";
  p.firmware_dirs = root + "/boot/firmware";
  p.extra_firmware_dirs = root + "/media/firmware";
  p.share = root + "/share";
  mkdirs(root + "/etc");
  mkdirs(p.boot_leases);
  return p;
}
static std::string slurp(const std::string &p) { std::string s; read_file(p, &s); return s; }

// ---------------------------------------------------------------- util, parsers

static void test_util() {
  CHECK(valid_ipv4("192.168.1.1") && !valid_ipv4("127.0.0.1") && !valid_ipv4("0.1.2.3") && !valid_ipv4("224.0.0.1") && !valid_ipv4("1.2.3") && !valid_ipv4("1.2.3.256") && !valid_ipv4("1..2.3"));
  CHECK(valid_cidr("10.0.0.5/24") && !valid_cidr("10.0.0.5") && !valid_cidr("10.0.0.5/33"));
  CHECK(valid_ifname("em0") && valid_ifname("rtw880") && valid_ifname("wlan0") && !valid_ifname("em") && !valid_ifname("0em0") && !valid_ifname("em0;rm") && !valid_ifname("EM0"));
  CHECK(valid_bssid("00:11:22:aa:BB:cc") && !valid_bssid("00:11:22:aa:bb") && !valid_bssid("00-11-22-aa-bb-cc"));
  CHECK(valid_country("US") && !valid_country("us") && !valid_country("USA"));
  CHECK_EQ(hex_encode("Ab"), "4162");
  std::string d = tmpdir();
  Kv k(d + "/a/kv");
  CHECK(k.set("x", "1") && k.set("y", "two\nlines") && k.set("x", "3"));
  CHECK_EQ(k.get("x"), "3");
  CHECK_EQ(k.get("y"), "two lines");
  CHECK_EQ(k.get("zz"), "");
  CHECK(symlink("target", (d + "/link").c_str()) == 0);
  CHECK_EQ(resolve_link(d + "/link"), d + "/target");
  CHECK_EQ(resolve_link(d + "/plain"), d + "/plain");
}

static void test_ifinfo_parsers() {
  CHECK_EQ(parse_link_state("em0: flags=8843<UP>\n\tstatus: active\n"), "up");
  CHECK_EQ(parse_link_state("wlan0: x\n\tstatus: associated\n"), "up");
  CHECK_EQ(parse_link_state("em0: x\n\tstatus: no carrier\n"), "no-cable");
  CHECK_EQ(parse_link_state("em0: x\n"), "unknown");
  CHECK_EQ(parse_link_state("wlan0: x\n\tstatus: running\n"), "running");
  std::string a =
      "em0: flags=8843<UP,BROADCAST,RUNNING,SIMPLEX,MULTICAST> metric 0 mtu 1500\n\tether 00:11:22:33:44:55\n\tinet 192.168.1.10 netmask 0xffffff00 broadcast 192.168.1.255\n\tstatus: active\n"
      "em1: flags=8802<BROADCAST,SIMPLEX,MULTICAST> metric 0 mtu 1500\n\tinet 10.0.0.2 netmask 0xff000000\n\tstatus: no carrier\n"
      "ue0: flags=8843<UP,BROADCAST,RUNNING,SIMPLEX,MULTICAST> metric 0 mtu 1500\n\tinet 172.20.10.4 netmask 0xfffffff0\n\tstatus: active\n"
      "wlan0: flags=8843<UP,BROADCAST,RUNNING,SIMPLEX,MULTICAST> metric 0 mtu 1500\n\tinet 192.168.50.7 netmask 0xffffff00\n\tstatus: no carrier\n"
      "lo0: flags=8049<UP,LOOPBACK,RUNNING,MULTICAST> metric 0 mtu 16384\n\tinet 127.0.0.1 netmask 0xff000000\n";
  auto eps = parse_endpoints(a);
  CHECK_EQ(eps.size(), (size_t)2);  // em0 and ue0: em1 is down, wlan0 has no carrier, lo0 is loopback
  CHECK(eps[0].ifname == "em0" && eps[0].address == "192.168.1.10" && eps[1].ifname == "ue0" && eps[1].address == "172.20.10.4");
  CHECK(pseudo_driver("lo0", "") && pseudo_driver("bridge0", "") && pseudo_driver("wlan0", "") && pseudo_driver("foo0", " foo ") && !pseudo_driver("em0", " foo "));
  std::string pci =
      "none0@pci0:3:0:0:\tclass=0x028000 rev=0x00 hdr=0x00 vendor=0x10ec device=0xc821 subvendor=0x103c subdevice=0x8845\n    vendor     = 'Realtek Semiconductor Co., Ltd.'\n    device     = 'RTL8821CE 802.11ac PCIe Wireless Network Adapter'\n    class      = network\n"
      "em0@pci0:0:25:0:\tclass=0x020000 rev=0x04 hdr=0x00 vendor=0x8086 device=0x153a\n    vendor     = 'Intel Corporation'\n    device     = 'Ethernet Connection I217-LM'\n"
      "none1@pci0:4:0:0:\tclass=0x020000 rev=0x04 hdr=0x00 vendor=0x10ec device=0x8168\n    vendor     = 'Realtek'\n    device     = 'RTL8111'\n"
      "none2@pci0:5:0:0:\tclass=0x030000 rev=0x04\n    vendor = 'GPU'\n";
  auto un = parse_unattached_pci(pci);
  CHECK_EQ(un.size(), (size_t)2);
  CHECK(un[0].selector == "pci0:3:0:0" && un[0].cls == "wireless" && un[0].description == "Realtek Semiconductor Co., Ltd. RTL8821CE 802.11ac PCIe Wireless Network Adapter");
  CHECK(un[1].selector == "pci0:4:0:0" && un[1].cls == "ethernet");
}

static void test_lease() {
  std::string text =
      "lease {\n  interface \"em0\";\n  fixed-address 10.0.0.9;\n  option routers 10.0.0.1;\n  option domain-name-servers 9.9.9.9;\n}\n"
      "lease {\n  interface \"em0\";\n  fixed-address 192.168.1.20;\n  option subnet-mask 255.255.255.0;\n  option routers 192.168.1.1, 192.168.1.2;\n"
      "  option domain-name-servers 192.168.1.1, 1.1.1.1;\n  option ntp-servers 192.168.1.1;\n  option domain-name \"lan.example\";\n  expire 1 2026/12/27 12:00:00;\n}\n";
  Lease l = parse_lease(text);
  CHECK_EQ(l.address, "192.168.1.20");
  CHECK_EQ(l.gateway(), "192.168.1.1");
  CHECK_EQ(l.dns, "192.168.1.1,1.1.1.1");
  CHECK_EQ(l.ntp, "192.168.1.1");
  CHECK_EQ(l.domain, "lan.example");
  CHECK(!parse_lease("").valid());
}

// ---------------------------------------------------------------- DNS

static void test_dns() {
  auto q = dns_build_query("pkg.FreeBSD.org", 0x1234);
  CHECK_EQ(q.size(), (size_t)(12 + 1 + 3 + 1 + 7 + 1 + 3 + 1 + 4));
  CHECK(q[0] == 0x12 && q[1] == 0x34 && q[4] == 0 && q[5] == 1);
  // A real UDP exchange with a responder on loopback: NOERROR with an A record, then NXDOMAIN, then silence.
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  CHECK(bind(s, (sockaddr *)&a, sizeof a) == 0);
  socklen_t al = sizeof a;
  getsockname(s, (sockaddr *)&a, &al);
  int port = ntohs(a.sin_port);
  std::thread server([&] {
    for (int mode = 0; mode < 2; mode++) {
      uint8_t buf[512];
      sockaddr_in from;
      socklen_t fl = sizeof from;
      ssize_t n = recvfrom(s, buf, sizeof buf, 0, (sockaddr *)&from, &fl);
      if (n < 12) return;
      std::vector<uint8_t> r(buf, buf + n);
      r[2] = 0x81; r[3] = mode == 0 ? 0x80 : 0x83;
      if (mode == 0) {
        r[7] = 1;
        r.insert(r.end(), {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 1, 2, 3, 4});
      }
      sendto(s, r.data(), r.size(), 0, (sockaddr *)&from, fl);
    }
  });
  DnsProbe p1 = dns_query("127.0.0.1", "pkg.FreeBSD.org", 2000, "", port);
  CHECK(p1.ok() && p1.rcode == 0);
  DnsProbe p2 = dns_query("127.0.0.1", "nope.invalid", 2000, "", port);
  CHECK(p2.answered && p2.rcode == 3 && !p2.has_a && !p2.ok());
  server.join();
  DnsProbe p3 = dns_query("127.0.0.1", "x.example", 200, "", port);  // nobody answers
  CHECK(!p3.answered);
  close(s);
  CHECK(!dns_parse_reply({1, 2, 3}, 1).valid);
}

// ---------------------------------------------------------------- bring-up: DHCP, ranking, DNS, clock

static std::vector<DnsProbe> dns_all_but(const std::vector<std::string> &bad, const std::vector<std::string> &s) {
  std::vector<DnsProbe> v;
  for (auto &x : s) {
    DnsProbe p;
    bool b = std::find(bad.begin(), bad.end(), x) != bad.end();
    p.answered = !b; p.rcode = 0; p.has_a = !b;
    v.push_back(p);
  }
  return v;
}

static BringupConfig fast_config(std::vector<std::string> bad_dns = {}) {
  BringupConfig c;
  c.link_wait = 0;
  c.dns_probe = [bad_dns](const std::vector<std::string> &s, const std::string &, int, const std::string &) { return dns_all_but(bad_dns, s); };
  return c;
}

static void test_dhcp_primary_and_dns() {
  std::string root = tmpdir();
  Paths p = paths_in(root);
  FakeHost h;
  h.boot_lease_dir = p.boot_leases;
  auto &e0 = h.add("em0", "Intel I217");
  e0.up = true; e0.offer_addr = "192.168.1.20"; e0.offer_gw = "192.168.1.1"; e0.offer_dns = "192.168.1.1,8.8.8.8"; e0.offer_domain = "lan.example";
  h.arp_ok.insert("192.168.1.1 on em0");
  auto &u0 = h.add("ue1", "Phone tether");
  u0.usb = "yes"; u0.up = true; u0.offer_addr = "172.20.10.4"; u0.offer_gw = "172.20.10.1"; u0.offer_dns = "172.20.10.1";
  h.arp_ok.insert("172.20.10.1 on ue1");
  auto &e2 = h.add("em2");
  e2.link = "no carrier";
  h.add("lo0");  // lo0 is skipped as a pseudo interface
  Bringup b(h, p, fast_config());
  Answers a;
  int rc = b.pipeline(a);
  CHECK_EQ(rc, 0);
  CHECK_EQ(b.get("primary"), "em0");  // wired with an answering gateway outranks USB tethering
  CHECK_EQ(b.get("primary_gateway"), "192.168.1.1");
  CHECK_EQ(b.get("dns_source"), "dhcp");
  CHECK_EQ(b.get("dns"), "192.168.1.1,8.8.8.8,1.1.1.1");  // up to three that answered, in order
  CHECK_EQ(h.route_if, "em0");
  CHECK_EQ(h.route_gw, "192.168.1.1");
  std::string rv = slurp(p.resolv);
  CHECK(rv.find("search lan.example\n") != std::string::npos && rv.find("nameserver 192.168.1.1\n") != std::string::npos && rv.find("nameserver 8.8.8.8\n") != std::string::npos);
  CHECK(b.report({"discover"}).find("Found 3 network adapter(s): em0 (wired, cable connected; Intel I217), ue1 (USB network or tethering, cable connected; Phone tether), em2 (wired, no cable; Test adapter).") != std::string::npos);
  CHECK(b.report({"dhcp"}).find("em2: no cable connected.") != std::string::npos);
  CHECK(b.report({"dhcp"}).find("ue1: address 172.20.10.4, gateway 172.20.10.1") != std::string::npos);
  CHECK_EQ(b.get("clock"), "usable");
  CHECK_EQ(Kv(p.run + "/pin").get("primary"), "em0");
  auto r = b.ranked();
  CHECK(r.size() == 2 && r[0] == "em0" && r[1] == "ue1");
}

static void test_dns_fallback_and_user_dns() {
  std::string root = tmpdir();
  Paths p = paths_in(root);
  FakeHost h;
  h.boot_lease_dir = p.boot_leases;
  auto &e0 = h.add("em0");
  e0.up = true; e0.offer_addr = "10.1.0.5"; e0.offer_gw = "10.1.0.1"; e0.offer_dns = "10.1.0.1";
  h.arp_ok.insert("10.1.0.1 on em0");
  // Nothing answers except 9.9.9.9: the network's own server is reported as not answering and a public one is used.
  Bringup b(h, p, fast_config({"10.1.0.1", "1.1.1.1", "1.0.0.1", "8.8.8.8", "8.8.4.4"}));
  CHECK_EQ(b.pipeline(Answers()), 0);
  CHECK_EQ(b.get("dns_source"), "public");
  CHECK_EQ(b.get("dns"), "9.9.9.9");
  CHECK(b.report({"dns"}).find("The network's DNS server 10.1.0.1 did not answer") != std::string::npos);
  CHECK(slurp(p.resolv).find("nameserver 9.9.9.9\n") != std::string::npos);
  // Public DNS blocked and the network's silent: the pipeline fails with a plain explanation.
  Bringup c(h, paths_in(tmpdir()), fast_config({"10.1.0.1", "1.1.1.1", "1.0.0.1", "8.8.8.8", "8.8.4.4", "9.9.9.9"}));
  CHECK_EQ(c.pipeline(Answers()), 1);
  CHECK(c.failure().find("No DNS server answered") != std::string::npos);
  // A server the person gives is accepted only after it answers.
  CHECK_EQ(c.dns_user("not-an-ip"), 2);
  Bringup d(h, paths_in(tmpdir()), fast_config({"10.1.0.1", "1.1.1.1", "1.0.0.1", "8.8.8.8", "8.8.4.4", "9.9.9.9", "5.5.5.5"}));
  d.discover();
  d.dhcp();
  CHECK_EQ(d.dns_user("6.6.6.6"), 0);
  CHECK_EQ(d.get("dns_source"), "user");
  CHECK_EQ(d.dns_user("5.5.5.5"), 1);
}

static void test_no_dhcp_no_wifi() {
  Paths p = paths_in(tmpdir());
  FakeHost h;
  h.add("em0").up = true;  // no offer
  Bringup b(h, p, fast_config());
  CHECK_EQ(b.pipeline(Answers()), 1);
  CHECK_EQ(b.failure(), "No wired interface received a DHCP lease and no Wi-Fi radio is available.");
  CHECK(b.report({"dhcp"}).find("em0: no DHCP answer within 20 seconds.") != std::string::npos);
  CHECK(b.report({"dhcp"}).find("No wired interface received a usable DHCP lease.") != std::string::npos);
}

static void test_static_and_clock() {
  Paths p = paths_in(tmpdir());
  FakeHost h;
  h.boot_lease_dir = p.boot_leases;
  h.add("em0").up = true;
  Bringup b(h, p, fast_config({"1.1.1.1"}));
  Answers a;
  a.mode = "static"; a.ifc = "em0"; a.addr = "192.168.7.50/24"; a.gw = "192.168.7.1"; a.dns = "192.168.7.1";
  h.clock = 1700000000;  // before the image was built; sntp fixes it
  CHECK_EQ(b.pipeline(a), 0);
  CHECK_EQ(h.ifs["em0"].addr, "192.168.7.50");
  CHECK_EQ(h.route_gw, "192.168.7.1");
  CHECK_EQ(b.get("dns_source"), "static");  // the static connection's own server
  CHECK_EQ(b.get("clock"), "synchronized");
  CHECK(b.report({"clock"}).find("before this image was built") != std::string::npos);
  Answers bad;
  bad.mode = "static"; bad.ifc = "em0"; bad.addr = "nonsense"; bad.gw = "x";
  Bringup c(h, paths_in(tmpdir()), fast_config());
  CHECK_EQ(c.pipeline(bad), 1);
  CHECK(c.failure().find("Static addressing needs") != std::string::npos);
  // Clock wrong and no time server answers: a plain failure.
  FakeHost h2;
  h2.boot_lease_dir = p.boot_leases;
  h2.add("em0").up = true;
  h2.ifs["em0"].offer_addr = "10.0.0.2"; h2.ifs["em0"].offer_gw = "10.0.0.1";
  h2.arp_ok.insert("10.0.0.1 on em0");
  h2.clock = 1700000000;
  h2.sntp_ok = false;
  Bringup d(h2, paths_in(tmpdir()), fast_config());
  CHECK_EQ(d.pipeline(Answers()), 1);
  CHECK(d.failure().find("system clock is wrong") != std::string::npos);
}

// ---------------------------------------------------------------- netselect (NET-002)

struct NsEnv {
  std::string root = tmpdir();
  Paths p = paths_in(root);
  FakeHost h;
  Log log{p.log};
  NetSelectConfig cfg;
  NsEnv() {
    cfg.dns_probe = [](const std::vector<std::string> &s, const std::string &, int, const std::string &) {
      std::vector<DnsProbe> v;
      for (auto &x : s) { DnsProbe d; d.answered = x != "10.9.9.9"; d.rcode = 0; d.has_a = d.answered; v.push_back(d); }
      return v;
    };
  }
  FakeIf &iface(const std::string &n, const std::string &addr, const std::string &gw, bool arp = true) {
    auto &f = h.add(n);
    f.up = true; f.addr = addr;
    if (arp) h.arp_ok.insert(gw + " on " + n);
    return f;
  }
  NetSelect ns() { return NetSelect(h, p, log, cfg); }
};

static void test_netselect_election() {
  NsEnv e;
  e.iface("em0", "192.168.1.20", "192.168.1.1");
  e.iface("em1", "10.0.0.5", "10.0.0.1");
  auto ns = e.ns();
  // em1 is first: it becomes owner and publishes the route and DNS.
  CHECK_EQ(ns.lease("em1", "BOUND", "0", "10.0.0.5", "10.0.0.1", "10.0.0.1 8.8.8.8", "lan1"), 0);
  CHECK_EQ(ns.owner(), "em1");
  CHECK_EQ(e.h.route_gw, "10.0.0.1");
  CHECK(slurp(e.p.resolv).find("nameserver 10.0.0.1\n") != std::string::npos && slurp(e.p.resolv).find("search lan1\n") != std::string::npos);
  CHECK_EQ(ns.candidate("em1", "class"), "3");
  // em0 arrives later with an equal class: no takeover (no flapping).
  CHECK_EQ(ns.lease("em0", "BOUND", "0", "192.168.1.20", "192.168.1.1", "192.168.1.1", "lan0"), 0);
  CHECK_EQ(ns.owner(), "em1");
  CHECK_EQ(e.h.route_gw, "10.0.0.1");
  // em1 renews: still the owner.
  ns.lease("em1", "RENEW", "0", "10.0.0.5", "10.0.0.1", "10.0.0.1 8.8.8.8", "lan1");
  CHECK_EQ(ns.owner(), "em1");
  // em1's link drops: em0 takes over at once, route and DNS follow.
  e.h.ifs["em1"].link = "no carrier";
  ns.link_down("em1");
  CHECK_EQ(ns.owner(), "em0");
  CHECK_EQ(e.h.route_gw, "192.168.1.1");
  CHECK(slurp(e.p.resolv).find("nameserver 192.168.1.1\n") != std::string::npos);
  // em0's lease expires: nothing usable, the DHCP-managed default route goes away.
  ns.lease("em0", "EXPIRE", "0", "", "", "", "");
  CHECK_EQ(ns.owner(), "");
  CHECK(e.h.route_if.empty());
  // em1 returns: usable again.
  e.h.ifs["em1"].link = "active";
  ns.lease("em1", "BOUND", "0", "10.0.0.5", "10.0.0.1", "10.0.0.1", "");
  CHECK_EQ(ns.owner(), "em1");
  CHECK(ns.status().find("owner: em1") != std::string::npos);
}

static void test_netselect_link_flap_revives() {
  // The sequence from the medium: em1 is recorded link-down by LINK_DOWN, comes back and renews silently (no hook); then em0 fails.
  NsEnv e;
  e.iface("em0", "10.0.2.15", "10.0.2.2");
  e.iface("em1", "10.0.3.15", "10.0.3.2");
  auto ns = e.ns();
  ns.lease("em0", "BOUND", "0", "10.0.2.15", "10.0.2.2", "10.0.2.3", "");
  ns.lease("em1", "BOUND", "0", "10.0.3.15", "10.0.3.2", "10.0.3.3", "");
  CHECK_EQ(ns.owner(), "em0");
  e.h.ifs["em1"].link = "no carrier";
  ns.link_down("em1");
  CHECK_EQ(ns.candidate("em1", "status"), "link-down");
  e.h.ifs["em1"].link = "active";     // the link returns; dhclient renews without calling a hook
  ns.lease("em0", "FAIL", "1", "", "", "", "");   // em0 taken down: its lease ends
  e.h.ifs["em0"].up = false;
  CHECK_EQ(ns.owner(), "em1");        // elect re-read em1's real state
  CHECK_EQ(ns.candidate("em1", "status"), "lease");
  CHECK_EQ(e.h.route_gw, "10.0.3.2");
  // LINK_UP handler: clears the stale state at once, without any election trigger
  NsEnv f;
  f.iface("em0", "10.0.2.15", "10.0.2.2");
  auto n2 = f.ns();
  n2.lease("em0", "BOUND", "0", "10.0.2.15", "10.0.2.2", "10.0.2.3", "");
  f.h.ifs["em0"].link = "no carrier";
  n2.link_down("em0");
  CHECK_EQ(n2.owner(), "");
  f.h.ifs["em0"].link = "active";
  CHECK_EQ(n2.link_up("em0"), 0);
  CHECK_EQ(n2.candidate("em0", "status"), "lease");
  CHECK_EQ(n2.owner(), "em0");
  // a link that is up but whose address or gateway is gone is not revived
  NsEnv g;
  g.iface("em0", "10.0.2.15", "10.0.2.2");
  auto n3 = g.ns();
  n3.lease("em0", "BOUND", "0", "10.0.2.15", "10.0.2.2", "10.0.2.3", "");
  g.h.ifs["em0"].link = "no carrier";
  n3.link_down("em0");
  g.h.ifs["em0"].link = "active";
  g.h.arp_ok.clear();
  n3.link_up("em0");
  CHECK_EQ(n3.candidate("em0", "status"), "link-down");
  CHECK_EQ(n3.owner(), "");
}

static void test_netselect_classes() {
  NsEnv e;
  e.iface("em0", "10.9.0.5", "10.9.0.1", false);   // gateway that does not answer ARP: class 1
  e.iface("em1", "10.8.0.5", "10.8.0.1");
  auto ns = e.ns();
  ns.lease("em0", "BOUND", "0", "10.9.0.5", "10.9.0.1", "10.9.9.9", "");
  CHECK_EQ(ns.candidate("em0", "class"), "1");
  CHECK_EQ(ns.owner(), "em0");  // the only usable one, even at class 1
  // em1 is class 3 (gateway answers and a DNS server answers): a strictly better class takes over.
  ns.lease("em1", "BOUND", "0", "10.8.0.5", "10.8.0.1", "10.8.0.1", "");
  CHECK_EQ(ns.candidate("em1", "class"), "3");
  CHECK_EQ(ns.owner(), "em1");
  // A lease whose DNS never answers is class 2 and a class 3 owner keeps its place.
  e.iface("em2", "10.7.0.5", "10.7.0.1");
  ns.lease("em2", "BOUND", "0", "10.7.0.5", "10.7.0.1", "10.9.9.9", "");
  CHECK_EQ(ns.candidate("em2", "class"), "2");
  CHECK_EQ(ns.owner(), "em1");
  // A DHCP TIMEOUT with a failure status ends the lease; invalid input is ignored.
  ns.lease("em2", "TIMEOUT", "1", "", "", "", "");
  CHECK_EQ(ns.candidate("em2", "status"), "gone");
  CHECK_EQ(ns.lease("em0;rm", "BOUND", "0", "1.2.3.4", "", "", ""), 1);
  CHECK_EQ(ns.lease("em2", "BOUND", "0", "not-an-address", "", "", ""), 0);
}

static void test_netselect_pin_and_foreign_route() {
  NsEnv e;
  e.iface("em0", "192.168.1.20", "192.168.1.1");
  e.iface("em1", "10.0.0.5", "10.0.0.1");
  auto ns = e.ns();
  ns.lease("em0", "BOUND", "0", "192.168.1.20", "192.168.1.1", "192.168.1.1", "");
  CHECK_EQ(ns.owner(), "em0");
  // The person's choice (bring-up) pins em1 with its own verified DNS servers; the election follows it.
  ns.lease("em1", "BOUND", "0", "10.0.0.5", "10.0.0.1", "10.0.0.1", "");
  CHECK(ns.pin("em1", {"9.9.9.9"}, "pinned.example"));
  ns.elect();
  CHECK_EQ(ns.owner(), "em1");
  CHECK_EQ(e.h.route_gw, "10.0.0.1");
  CHECK(slurp(e.p.resolv).find("nameserver 9.9.9.9\n") != std::string::npos && slurp(e.p.resolv).find("search pinned.example\n") != std::string::npos);
  // A pin on something that is not a DHCP candidate (a static address) leaves the route and resolv.conf alone.
  std::string before = slurp(e.p.resolv);
  ns.pin("em5", {"1.1.1.1"}, "");
  ns.elect();
  CHECK_EQ(slurp(e.p.resolv), before);
  ns.unpin();
  ns.elect();
  CHECK_EQ(ns.owner(), "em1");  // the owner stays while valid
  // A pinned interface whose link drops yields to the election: em0 takes over, and its own DNS servers are written, not the pin's.
  CHECK(ns.pin("em1", {"9.9.9.9"}, "pinned.example"));
  e.h.ifs["em1"].link = "no carrier";
  ns.link_down("em1");
  CHECK_EQ(ns.owner(), "em0");
  CHECK_EQ(e.h.route_gw, "192.168.1.1");
  CHECK(slurp(e.p.resolv).find("nameserver 192.168.1.1\n") != std::string::npos && slurp(e.p.resolv).find("9.9.9.9") == std::string::npos);
  // A default route nobody here manages is left alone.
  NsEnv f;
  f.iface("em0", "192.168.1.20", "192.168.1.1");
  f.h.route_gw = "203.0.113.1"; f.h.route_if = "tun9";
  auto n2 = f.ns();
  n2.lease("em0", "BOUND", "0", "192.168.1.20", "192.168.1.1", "", "");
  CHECK_EQ(f.h.route_if, "tun9");
}

static void test_netselect_t2_never_candidate() {
  NsEnv e;
  e.h.add("ue0", "Apple T2");
  e.h.ifs["ue0"].up = true; e.h.ifs["ue0"].addr = "169.254.1.1";
  e.h.sysctls["net.ue.0.%parent"] = "cdce0";
  e.h.sysctls["dev.cdce.0.%pnpinfo"] = "vendor=0x05ac product=0x8233 devclass=0xef";
  auto ns = e.ns();
  CHECK_EQ(ns.lease("ue0", "BOUND", "0", "192.0.2.5", "192.0.2.1", "192.0.2.1", ""), 0);
  CHECK(!file_exists(e.p.run + "/cand.ue0"));
  CHECK_EQ(ns.owner(), "");
}

// ---------------------------------------------------------------- T2 link

static void test_t2link() {
  std::string root = tmpdir();
  Paths p = paths_in(root);
  FakeHost h;
  auto &t = h.add("ue0", "Apple Inc. T2 bridge");
  t.up = true; t.addr = "169.254.9.9"; t.mac = "ac:de:48:00:11:22";
  h.sysctls["net.ue.0.%parent"] = "cdce0";
  h.sysctls["dev.cdce.0.%pnpinfo"] = "vendor=0x05ac product=0x8233";
  auto &o = h.add("ue1", "Some tether");
  o.up = true;
  h.sysctls["net.ue.1.%parent"] = "cdce1";
  h.sysctls["dev.cdce.1.%pnpinfo"] = "vendor=0x0bb4 product=0x0ffe";
  h.add("em0");
  Log log(p.log);
  T2Link t2(h, p, log);
  CHECK(t2.is("ue0") && !t2.is("ue1") && !t2.is("em0") && t2.is_cdce("cdce0") && !t2.is_cdce("cdce1"));
  auto l = t2.list();
  CHECK(l.size() == 1 && l[0] == "ue0");
  CHECK_EQ(t2.rc_vars(), "ifconfig_ue0=\"up\"\nifconfig_ue0_ipv6=\"inet6 -ifdisabled auto_linklocal\"\n");
  // configure: IPv4 removed, IPv6 link-local on, and any dhclient of that interface stopped.
  mkdirs(p.dhclient_piddir);
  write_atomic(p.dhclient_piddir + "/dhclient.ue0.pid", "4242");
  h.hooks["ps -p 4242"] = [](const std::vector<std::string> &) { RunResult r; r.out = "dhclient: ue0\n"; return r; };
  CHECK(t2.configure("ue0"));
  CHECK(h.ifs["ue0"].addr.empty());
  bool killed = false, v6 = false;
  for (auto &c : h.calls) { if (c == "kill 4242") killed = true; if (c == "ifconfig ue0 inet6 -ifdisabled auto_linklocal") v6 = true; }
  CHECK(killed && v6);
  CHECK(!t2.configure("ue1"));
  CHECK(t2.attach("cdce0", 2));
  CHECK(t2.status().find("IPv6 link-local fe80::1%ue0") != std::string::npos);
  // discovery sets it aside: it is not a wired candidate
  Ifaces net(h);
  auto e = net.ether();
  CHECK(e.size() == 2 && e[0] == "ue1" && e[1] == "em0");
}

// ---------------------------------------------------------------- Wi-Fi

static const char *kScan =
    "SSID/MESH ID                    BSSID              CHAN RATE      S:N     INT CAPS\n"
    "HomeNet                         aa:bb:cc:00:00:01    6   54M   -52:-95  100 EPS  RSN WME\n"
    "HomeNet                         aa:bb:cc:00:00:02   36  300M   -61:-95  100 EPS  RSN SAE WME\n"
    "Cafe Guest                      11:22:33:44:55:66    1   54M   -70:-95  100 ES   WME\n"
    "Corp                            de:ad:be:ef:00:01   11   54M   -58:-95  100 EPS  RSN<mc CCMP uc CCMP keymgmt 8021X>\n"
    "OldWep                          01:02:03:04:05:06    3   54M   -75:-95  100 EP   WME\n"
    "AB                              ff:ee:dd:cc:bb:aa    1   54M   -80:-95  100 EPS  WPA\n";

static void test_wifi_pure() {
  auto aps = parse_scan(kScan);
  CHECK_EQ(aps.size(), (size_t)6);
  CHECK(aps[0].ssid == "HomeNet" && aps[0].channel == 6 && aps[0].signal == -52 && aps[0].security == Security::Personal && !aps[0].sae);
  CHECK(aps[1].sae && aps[1].channel == 36);
  CHECK(aps[2].ssid == "Cafe Guest" && aps[2].security == Security::Open);
  CHECK(aps[3].security == Security::Enterprise);
  CHECK(aps[4].security == Security::Unsupported);
  CHECK(aps[5].security == Security::Personal);
  auto top = strongest_per_ssid(aps);
  CHECK_EQ(top.size(), (size_t)5);
  CHECK(top[0].ssid == "HomeNet" && top[0].bssid == "aa:bb:cc:00:00:01");
  auto pts = points_of(aps, "HomeNet");
  CHECK(pts.size() == 2 && pts[0].bssid == "aa:bb:cc:00:00:01" && pts[1].bssid == "aa:bb:cc:00:00:02");
  // profiles
  Profile p;
  p.ssid = "Home Net"; p.psk = "correct horse"; p.country = "DE";
  CHECK_EQ(check_profile(p), "");
  std::string c = wpa_config(p, "/var/run/wpa_supplicant");
  CHECK_EQ(c,
           "ctrl_interface=/var/run/wpa_supplicant\nupdate_config=0\ncountry=DE\nnetwork={\n\tssid=486f6d65204e6574\n\tkey_mgmt=WPA-PSK WPA-PSK-SHA256 SAE\n\tieee80211w=1\n\tpsk=\"correct horse\"\n}\n");
  Profile o;
  o.ssid = "Cafe"; o.hidden = true; o.bssid = "AA:BB:CC:DD:EE:FF";
  CHECK_EQ(wpa_config(o, "/x"), "ctrl_interface=/x\nupdate_config=0\nnetwork={\n\tssid=43616665\n\tscan_ssid=1\n\tbssid=aa:bb:cc:dd:ee:ff\n\tkey_mgmt=NONE\n}\n");
  Profile h64;
  h64.ssid = "x"; h64.psk = std::string(64, 'a');
  CHECK(wpa_config(h64, "/x").find("psk=" + std::string(64, 'a') + "\n") != std::string::npos);
  Profile bad = p;
  bad.psk = "short";
  CHECK(!check_profile(bad).empty());
  bad = p; bad.psk = "has\nnewline123"; CHECK(!check_profile(bad).empty());
  bad = p; bad.ssid = ""; CHECK(!check_profile(bad).empty());
  bad = p; bad.ssid = std::string(33, 'x'); CHECK(!check_profile(bad).empty());
  bad = p; bad.bssid = "zz"; CHECK(!check_profile(bad).empty());
  bad = p; bad.country = "de"; CHECK(!check_profile(bad).empty());
}

static void wifi_env(FakeHost &h, const Paths &p) {
  h.boot_lease_dir = p.boot_leases;
  h.add("rtw880", "Realtek RTL8821CE");
  h.ifs.erase("rtw880");   // a radio is not an ether interface
  h.ether_order.clear();
  h.sysctls["net.wlan.devices"] = "rtw880";
  h.sysctls["dev.rtw88.0.%desc"] = "Realtek RTL8821CE";
  h.scan_output = kScan;
  h.wlan_ap_ssid = "HomeNet";
  h.wlan_ap_psk = "hunter2hunter2";
  // dhclient on wlan0 works once the supplicant reached COMPLETED
  h.hooks["dhclient wlan0"] = [&h, p](const std::vector<std::string> &) {
    RunResult r;
    if (!h.ifs.count("wlan0") || h.wpa_state != "COMPLETED") { r.status = 1; return r; }
    h.ifs["wlan0"].addr = "192.168.1.77";
    write_atomic(p.boot_leases + "/dhclient.leases.wlan0", "lease {\n  fixed-address 192.168.1.77;\n  option routers 192.168.1.1;\n  option domain-name-servers 192.168.1.1;\n}\n");
    r.status = 0;
    return r;
  };
}

static void test_wifi_create_tolerates_regdomain_complaint() {
  // ifconfig creates wlan0 but exits non-zero when /etc/regdomain.xml is missing ("missing or corrupted regdomain database"): the radio is usable.
  Paths p = paths_in(tmpdir());
  FakeHost h;
  wifi_env(h, p);
  h.hooks["ifconfig wlan0 create"] = [&h](const std::vector<std::string> &a) {
    FakeIf f; f.name = "wlan0"; f.parent = a[4]; f.link = "no carrier";
    h.ifs["wlan0"] = f;
    h.sysctls["net.wlan.0.%parent"] = a[4];
    RunResult r; r.status = 1; r.out = "wlan0: Ethernet address: 00:98:9a:98:96:97\nifconfig: missing or corrupted regdomain database\n";
    return r;
  };
  Log log(p.log);
  Wifi w(h, p, log);
  CHECK_EQ(w.create("rtw880", "US"), "");
  CHECK_EQ(w.create("rtw880", ""), "");
  // a real failure (no interface appears) is still reported
  FakeHost h2;
  wifi_env(h2, p);
  h2.hooks["ifconfig wlan0 create"] = [](const std::vector<std::string> &) { RunResult r; r.status = 1; r.out = "ifconfig: SIOCIFCREATE2 (wlan0): Device not configured\n"; return r; };
  Wifi w2(h2, p, log);
  CHECK_EQ(w2.create("rtw880", ""), "Could not create the Wi-Fi interface on rtw880.");
}

static void test_wifi_join_and_profile() {
  std::string root = tmpdir();
  Paths p = paths_in(root);
  FakeHost h;
  wifi_env(h, p);
  Log log(p.log);
  Wifi w(h, p, log);
  w.auth_timeout_s = 3;
  CHECK_EQ(w.create("rtw880", "US"), "");
  CHECK_EQ(h.sysctls["net.wlan.0.%parent"], "rtw880");
  bool country_used = false;
  for (auto &c : h.calls) if (c == "ifconfig wlan0 create wlandev rtw880 country US") country_used = true;
  CHECK(country_used);
  Profile pr;
  pr.ssid = "HomeNet"; pr.psk = "wrongpassword1"; pr.country = "US";
  std::string e = w.connect(pr);
  CHECK(e.find("did not complete") != std::string::npos && e.find("password may be wrong") != std::string::npos);
  pr.psk = "hunter2hunter2";
  CHECK_EQ(w.connect(pr), "");
  CHECK_EQ(slurp(p.wpa_conf).find("psk=\"hunter2hunter2\"") != std::string::npos, true);
  struct stat st;
  CHECK(stat(p.wpa_conf.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
  Profile miss;
  miss.ssid = "NotThere"; miss.psk = "hunter2hunter2";
  CHECK(w.connect(miss).find("network was not found") != std::string::npos);
  // retained profile: needs the supplicant's profile to be a root-owned file named on its command line
  h.hooks["pgrep -x wpa_supplicant"] = [](const std::vector<std::string> &) { RunResult r; r.out = "321\n"; return r; };
  h.hooks["ps -p 321"] = [&p](const std::vector<std::string> &) { RunResult r; r.out = "wpa_supplicant -B -i wlan0 -c " + p.wpa_conf + "\n"; return r; };
  pr.psk = "hunter2hunter2";
  w.connect(pr);
  CHECK_EQ(w.save(), "");
  CHECK_EQ(slurp(p.debug_state + "/wifi-parent"), "rtw880\n");
  CHECK_EQ(slurp(p.debug_state + "/wifi.conf"), slurp(p.wpa_conf));
  CHECK(stat((p.debug_state + "/wifi.conf").c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
  // a profile with certificates on volatile storage is refused
  write_atomic(p.wpa_conf, "network={\n ca_cert=\"/tmp/ca.pem\"\n}\n", 0600);
  CHECK(w.save().find("volatile storage") != std::string::npos);
  write_atomic(p.wpa_conf, slurp(p.debug_state + "/wifi.conf"), 0600);
  // restore on a clean machine: radio, wlan0, supplicant and dhclient come back
  FakeHost h2;
  wifi_env(h2, p);
  Wifi w2(h2, p, log);
  CHECK_EQ(w2.restore(), "");
  bool created = false, sup = false, dh = false;
  for (auto &c : h2.calls) {
    if (c == "ifconfig wlan0 create wlandev rtw880") created = true;
    if (c.find("wpa_supplicant -B -i wlan0 -c " + p.debug_state + "/wifi.conf") == 0) sup = true;
    if (c == "dhclient -b wlan0") dh = true;
  }
  CHECK(created && sup && dh);
  // and with no grant there is nothing to restore
  Paths none = p;
  none.debug_state = root + "/none";
  Wifi w3(h2, none, log);
  CHECK_EQ(w3.restore(), "No retained Wi-Fi profile.");
}

// ---------------------------------------------------------------- firmware (the laptop's rtw88 case)

static const char *kRtwDmesg =
    "rtw880: <Realtek RTL8821CE> mem 0xb1100000-0xb11fffff at device 0.0 on pci3\n"
    "rtw880: could not load firmware image 'rtw88/rtw8821c_fw.bin'\n"
    "rtw880: failed to request firmware\n"
    "rtw880: failed to load firmware\n";

static void test_firmware() {
  auto reqs = parse_firmware_requests(kRtwDmesg);
  CHECK_EQ(reqs.size(), (size_t)1);
  CHECK(reqs[0].device == "rtw880" && reqs[0].image == "rtw88/rtw8821c_fw.bin" && !reqs[0].loaded);
  CHECK_EQ(firmware_package("rtw88/rtw8821c_fw.bin"), "wifi-firmware-rtw88-kmod-rtw8821c");
  CHECK_EQ(firmware_package("iwlwifi-cc-a0-77.ucode"), "");
  auto native = parse_firmware_requests("iwm0: could not read firmware iwm-3168-29 (error 2)\nrtw880: successfully loaded firmware image 'rtw88/x_fw.bin'\n");
  CHECK(native.size() == 2 && native[0].image == "iwm-3168-29" && !native[0].loaded && native[1].loaded);
  // a later success cancels an earlier failure
  CHECK(parse_firmware_requests(std::string(kRtwDmesg) + "rtw880: successfully loaded firmware image 'rtw88/rtw8821c_fw.bin'\n")[0].loaded);

  std::string root = tmpdir();
  Paths p = paths_in(root);
  Log log(p.log);
  FakeHost h;
  h.dmesg_text = kRtwDmesg;
  h.sysctls["dev.rtw88.0.%desc"] = "Realtek RTL8821CE";
  // 1. the blob is nowhere: a clear message, and no attempt to attach
  Firmware fw(h, p, log);
  bool ok = true;
  auto msgs = fw.load(&ok);
  CHECK(!ok && msgs.size() == 1);
  CHECK_EQ(msgs[0],
           "The Wi-Fi chip rtw880 (Realtek RTL8821CE) needs the firmware file rtw88/rtw8821c_fw.bin, which is not on this system (looked in " + p.firmware_dirs + " and " + p.extra_firmware_dirs +
               "). It is part of the package wifi-firmware-rtw88-kmod-rtw8821c. Until it is installed this chip cannot be used: use Ethernet or USB tethering to install, then the system's own Wi-Fi works.");
  for (auto &c : h.calls) CHECK(c.find("devctl") == std::string::npos);
  // 2. the blob is on the media: copied into place, the device is detached and attached again
  mkdirs(root + "/media/firmware/rtw88");
  write_atomic(root + "/media/firmware/rtw88/rtw8821c_fw.bin", "FIRMWAREBLOB");
  h.pciconf_l_dev = "rtw880@pci0:3:0:0:\tclass=0x028000 rev=0x00 hdr=0x00 vendor=0x10ec device=0xc821\n";
  h.calls.clear();
  msgs = fw.load(&ok);
  CHECK(ok);
  CHECK_EQ(slurp(p.firmware_dirs + "/rtw88/rtw8821c_fw.bin"), "FIRMWAREBLOB");
  bool det = false, att = false;
  for (auto &c : h.calls) { if (c == "devctl detach rtw880") det = true; if (c == "devctl attach pci0:3:0:0") att = true; }
  CHECK(det && att);
  CHECK(msgs.size() == 1 && msgs[0].find("is in place; rtw880") != std::string::npos);
  // 3. the blob is already in /boot/firmware (the packaging fix): only the retry happens
  h.calls.clear();
  unlink((root + "/media/firmware/rtw88/rtw8821c_fw.bin").c_str());
  msgs = fw.load(&ok);
  CHECK(ok);
  // 4. the CLI step reports the same through bring-up
  Bringup b(h, p, fast_config());
  CHECK_EQ(b.firmware(), 0);
  FakeHost h2;
  h2.dmesg_text = kRtwDmesg;
  unlink((p.firmware_dirs + "/rtw88/rtw8821c_fw.bin").c_str());
  Bringup b2(h2, p, fast_config());
  CHECK_EQ(b2.firmware(), 1);
  CHECK(b2.report({"firmware"}).find("needs the firmware file rtw88/rtw8821c_fw.bin") != std::string::npos);
  CHECK_EQ(b2.get("firmware"), "incomplete");
  FakeHost quiet;
  Bringup b3(quiet, paths_in(tmpdir()), fast_config());
  CHECK_EQ(b3.firmware(), 0);
  CHECK(b3.report({"firmware"}).find("No attached device needs firmware") != std::string::npos);
}

static void test_wifi_prepare_without_radio_names_the_chip() {
  Paths p = paths_in(tmpdir());
  FakeHost h;
  h.dmesg_text = kRtwDmesg;
  h.pciconf_lv = "none0@pci0:3:0:0:\tclass=0x028000 rev=0x00 hdr=0x00 vendor=0x10ec device=0xc821\n    vendor = 'Realtek'\n    device = 'RTL8821CE'\n";
  Bringup b(h, p, fast_config());
  b.discover();
  CHECK(b.report({"discover"}).find("Realtek RTL8821CE (pci0:3:0:0) has no driver attached yet") != std::string::npos);
  CHECK_EQ(b.wifi_prepare(), 0);
  CHECK(b.report({"wifi-prepare"}).find("No Wi-Fi radio is available.") != std::string::npos);
  CHECK(b.report({"wifi-prepare"}).find("rtw88/rtw8821c_fw.bin") != std::string::npos);
  bool attached = false;
  for (auto &c : h.calls) if (c == "devctl attach pci0:3:0:0") attached = true;
  CHECK(attached);
}

// ---------------------------------------------------------------- screens

struct ScriptedUi : Ui {
  std::vector<std::string> menu_picks, inputs, passwords;
  std::vector<bool> yesnos;
  std::vector<std::string> log;
  size_t mi = 0, ii = 0, pi = 0, yi = 0;
  void progress(const std::string &t) override { log.push_back("progress: " + t); }
  void notice(const std::string &t) override { log.push_back("notice: " + t); }
  std::string menu(const std::string &title, const std::string &prompt, const Items &items) override {
    std::string tags;
    for (auto &i : items) tags += i.first + "|";
    log.push_back("menu " + title + ": " + tags);
    if (mi >= menu_picks.size()) throw Cancelled();
    (void)prompt;
    return menu_picks[mi++];
  }
  std::string input(const std::string &prompt, const std::string &def) override { log.push_back("input: " + prompt); return ii < inputs.size() ? inputs[ii++] : def; }
  std::string password(const std::string &prompt) override { log.push_back("password: " + prompt); return pi < passwords.size() ? passwords[pi++] : ""; }
  bool yesno(const std::string &, bool def) override { return yi < yesnos.size() ? yesnos[yi++] : def; }
  bool saw(const std::string &needle) const { for (auto &l : log) if (l.find(needle) != std::string::npos) return true; return false; }
};

static void test_screens_wifi() {
  std::string root = tmpdir();
  Paths p = paths_in(root);
  FakeHost h;
  wifi_env(h, p);
  Bringup b(h, p, fast_config());
  b.wifi().auth_timeout_s = 3;
  ScriptedUi ui;
  ui.inputs = {"us"};                     // country (invalid case), then valid
  ui.inputs = {"xx1", "US"};
  ui.menu_picks = {"wifi rtw880", "n0", "auto", "continue"};   // Wi-Fi, the first network (HomeNet), automatic access point
  ui.passwords = {"hunter2hunter2"};
  Screens s(b, ui);
  int rc = s.run(Answers());
  CHECK_EQ(rc, 0);
  CHECK(ui.saw("notice: A country is two letters"));
  CHECK_EQ(b.country, "US");
  CHECK(ui.saw("menu Wi-Fi network on rtw880: n0|n1|n2|n3|n4|other|"));   // five networks, one per SSID
  CHECK(ui.saw("menu Access point for HomeNet: auto|aa:bb:cc:00:00:01|aa:bb:cc:00:00:02|"));
  CHECK(ui.saw("notice: Wi-Fi connected; address on wlan0: 192.168.1.77."));
  CHECK_EQ(b.get("primary"), "wlan0");
  CHECK(slurp(p.wpa_conf).find("country=US") != std::string::npos);
  // enterprise, WEP and a wrong password are explained, and the person is returned to the menu
  FakeHost h2;
  wifi_env(h2, p);
  Bringup b2(h2, paths_in(tmpdir()), fast_config());
  b2.wifi().auth_timeout_s = 2;
  ScriptedUi ui2;
  ui2.inputs = {""};
  ui2.menu_picks = {"wifi rtw880", "n1", "wifi rtw880", "n3", "wifi rtw880", "n0", "auto", "leave"};
  ui2.passwords = {"wrongpassword1"};
  Screens s2(b2, ui2);
  CHECK_EQ(s2.run(Answers()), 1);
  CHECK(ui2.saw("enterprise (802.1X) network") && ui2.saw("uses WEP") && ui2.saw("The password may be wrong."));
}

static void test_screens_wired_and_static() {
  Paths p = paths_in(tmpdir());
  FakeHost h;
  h.boot_lease_dir = p.boot_leases;
  h.add("em0").up = true;       // no DHCP offer: the person sets an address by hand
  Bringup b(h, p, fast_config());
  ScriptedUi ui;
  ui.menu_picks = {"static em0", "continue"};
  ui.inputs = {"bad", "192.168.9.9/24", "nogw", "192.168.9.1", "192.168.9.1"};
  Screens s(b, ui);
  CHECK_EQ(s.run(Answers()), 0);
  CHECK(ui.saw("notice: That is not an address with a prefix length"));
  CHECK(ui.saw("notice: That is not a gateway address."));
  CHECK_EQ(h.ifs["em0"].addr, "192.168.9.9");
  CHECK_EQ(b.get("primary"), "em0");
  CHECK(s.summary().find("em0  Network  connected  192.168.9.9") != std::string::npos);
  // the plain UI reads numbers; dialog builds bsddialog arguments
  std::istringstream in("x\n9\n2\n");
  std::ostringstream out;
  PlainUi plain(&in, &out);
  CHECK_EQ(plain.menu("T", "Pick", {{"a", "A"}, {"b", "B"}}), "b");
  std::vector<std::vector<std::string>> calls;
  DialogUi d("bsddialog", [&](const std::vector<std::string> &argv, std::string *o) { calls.push_back(argv); *o = "ans\n"; return 0; });
  CHECK_EQ(d.menu("Net", "Pick", {{"x", "X"}}), "ans");
  CHECK((calls.back() == std::vector<std::string>{"bsddialog", "--stdout", "--title", "Net", "--menu", "Pick", "0", "0", "1", "x", "X"}));
  CHECK_EQ(d.password("Pw"), "ans");
  CHECK((calls.back() == std::vector<std::string>{"bsddialog", "--stdout", "--insecure", "--passwordbox", "Pw", "0", "0"}));
  DialogUi cancelled("bsddialog", [](const std::vector<std::string> &, std::string *) { return 1; });
  bool threw = false;
  try { cancelled.input("x", ""); } catch (const Cancelled &) { threw = true; }
  CHECK(threw);
}

// ---------------------------------------------------------------- command line

static void test_cli() {
  Paths p = paths_in(tmpdir());
  FakeHost h;
  h.boot_lease_dir = p.boot_leases;
  auto &e0 = h.add("em0");
  e0.up = true; e0.addr = "192.168.1.20";
  auto &e1 = h.add("em1");
  e1.up = true; e1.addr = "10.0.0.2"; e1.link = "no carrier";
  std::ostringstream out, err;
  CHECK_EQ(cli_main({"addresses"}, h, p, out, err), 0);
  CHECK_EQ(out.str(), "192.168.1.20 em0\n");
  CHECK_EQ(cli_main({"bogus"}, h, p, out, err), (int)kUsage);
  CHECK_EQ(cli_main({"up", "--mode", "nonsense"}, h, p, out, err), (int)kUsage);
  CHECK_EQ(cli_main({"up", "--country", "de"}, h, p, out, err), (int)kUsage);
  CHECK_EQ(cli_main({"t2link", "rc-vars"}, h, p, out, err), 0);
  CHECK_EQ(cli_main({"t2link", "is", "em0"}, h, p, out, err), (int)kFailed);
  {
    std::ostringstream o3, e3;
    mkdirs(p.state);
    write_atomic(p.state + "/psk", "hunter2hunter2\nignored\n");
    CHECK_EQ(cli_main({"wifi", "config", "Home Net", "--psk-file", p.state + "/psk", "--country", "DE"}, h, p, o3, e3), 0);
    CHECK_EQ(o3.str(), "ctrl_interface=DIR=/var/run/wpa_supplicant GROUP=wheel\nupdate_config=0\ncountry=DE\nnetwork={\n\tssid=486f6d65204e6574\n\tkey_mgmt=WPA-PSK WPA-PSK-SHA256 SAE\n\tieee80211w=1\n\tpsk=\"hunter2hunter2\"\n}\n");
    std::ostringstream o4, e4;
    CHECK_EQ(cli_main({"wifi", "rcconf", "rtw880", "--country", "DE"}, h, p, o4, e4), 0);
    CHECK_EQ(o4.str(), "wlans_rtw880=\"wlan0\"\nifconfig_wlan0=\"WPA DHCP\"\ncreate_args_wlan0=\"country DE\"\n");
    std::ostringstream o5, e5;
    CHECK_EQ(cli_main({"wifi", "config", "Home Net", "--psk-file", p.state + "/missing"}, h, p, o5, e5), 0);  // open network: no password
    CHECK(o5.str().find("key_mgmt=NONE") != std::string::npos);
  }
  Answers a;
  CHECK(parse_answers("net_mode=wifi\nnet_if=rtw880\nwifi_ssid=Home\\ Net\nwifi_psk=hunter2hunter2\nwifi_hidden=true\nnet_dns=1.1.1.1,9.9.9.9\nwifi_country=DE\n", &a));
  CHECK(a.mode == "wifi" && a.ifc == "rtw880" && a.wifi.ssid == "Home Net" && a.wifi.psk == "hunter2hunter2" && a.wifi.hidden && a.dns == "1.1.1.1,9.9.9.9" && a.wifi.country == "DE");
  Answers none;
  CHECK(!parse_answers("net_mode=carrier-pigeon\n", &none));
  // unattended failure: exit 1 with the plain explanation on stderr
  std::ostringstream o2, e2;
  FakeHost lone;
  lone.add("em0").up = true;
  CHECK_EQ(cli_main({"up"}, lone, paths_in(tmpdir()), o2, e2), (int)kFailed);
  CHECK(e2.str().find("Network setup failed: No wired interface received a DHCP lease and no Wi-Fi radio is available.") != std::string::npos);
}

static void run_test(const char *name, void (*fn)()) {
  auto t0 = std::chrono::steady_clock::now();
  fn();
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  if (ms > 500) fprintf(stderr, "note: %s took %lld ms\n", name, (long long)ms);
}

int main() {
  run_test("test_util", test_util);
  run_test("test_ifinfo_parsers", test_ifinfo_parsers);
  run_test("test_lease", test_lease);
  run_test("test_dns", test_dns);
  run_test("test_dhcp_primary_and_dns", test_dhcp_primary_and_dns);
  run_test("test_dns_fallback_and_user_dns", test_dns_fallback_and_user_dns);
  run_test("test_no_dhcp_no_wifi", test_no_dhcp_no_wifi);
  run_test("test_static_and_clock", test_static_and_clock);
  run_test("test_netselect_election", test_netselect_election);
  run_test("test_netselect_link_flap_revives", test_netselect_link_flap_revives);
  run_test("test_netselect_classes", test_netselect_classes);
  run_test("test_netselect_pin_and_foreign_route", test_netselect_pin_and_foreign_route);
  run_test("test_netselect_t2_never_candidate", test_netselect_t2_never_candidate);
  run_test("test_t2link", test_t2link);
  run_test("test_wifi_pure", test_wifi_pure);
  run_test("test_wifi_create_tolerates_regdomain_complaint", test_wifi_create_tolerates_regdomain_complaint);
  run_test("test_wifi_join_and_profile", test_wifi_join_and_profile);
  run_test("test_firmware", test_firmware);
  run_test("test_wifi_prepare_without_radio_names_the_chip", test_wifi_prepare_without_radio_names_the_chip);
  run_test("test_screens_wifi", test_screens_wifi);
  run_test("test_screens_wired_and_static", test_screens_wired_and_static);
  run_test("test_cli", test_cli);
  printf("%d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
