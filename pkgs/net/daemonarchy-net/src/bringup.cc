#include "bringup.h"

#include <dirent.h>
#include <unistd.h>

#include <algorithm>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

#include "dns.h"
#include "t2link.h"

namespace dnet {

Bringup::Bringup(Host &h, const Paths &p, BringupConfig c) : h_(h), p_(p), c_(std::move(c)), log_(p.log), net_(h), wifi_(h, p_, log_) {}

// ---------------------------------------------------------------- state and reports

void Bringup::begin(const std::string &step) {
  step_ = step;
  mkdirs(p_.state, 0700);
  mkdirs(p_.state + "/dhcp", 0700);
  write_atomic(p_.state + "/report." + step, "", 0600);
  log_.line("== " + step + " begins");
}

void Bringup::say(const std::string &line) {
  std::string cur;
  read_file(p_.state + "/report." + step_, &cur);
  write_atomic(p_.state + "/report." + step_, cur + line + "\n", 0600);
  log_.line("[" + step_ + "] " + line);
}

std::vector<std::string> Bringup::read_report(const std::string &step) const {
  std::string t;
  std::vector<std::string> v;
  if (!read_file(p_.state + "/report." + step, &t)) return v;
  for (auto &l : split(t, '\n')) if (!l.empty()) v.push_back(l);
  return v;
}

std::string Bringup::report(const std::vector<std::string> &steps) {
  std::string o;
  for (auto &s : steps) for (auto &l : read_report(s)) o += l + "\n";
  return o;
}
std::string Bringup::report_all() { return report({"discover", "dhcp", "wifi-prepare", "wifi-join", "dns", "clock", "firmware"}); }

int Bringup::run(const std::string &step, const std::string &label, const std::function<int()> &fn) {
  if (on_step) on_step(step, label);
  int st = fn();
  if (on_done) on_done(step, st, read_report(step));
  return st;
}

void Bringup::reset() {
  mkdirs(p_.state, 0700);
  mkdirs(p_.state + "/dhcp", 0700);
  // Keep lease files so a retry reuses a lease the probe already holds.
  if (DIR *d = opendir((p_.state + "/dhcp").c_str())) {
    while (dirent *e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != ".." && !ends_with(n, ".leases")) unlink((p_.state + "/dhcp/" + n).c_str()); }
    closedir(d);
  }
  if (DIR *d = opendir(p_.state.c_str())) {
    while (dirent *e = readdir(d)) { std::string n = e->d_name; if (starts_with(n, "report.")) unlink((p_.state + "/" + n).c_str()); }
    closedir(d);
  }
  unlink((p_.state + "/result").c_str());
  log_.line("== network bring-up reset");
}

LeaseRec Bringup::lease_of(const std::string &ifc) const {
  Kv k(p_.state + "/dhcp/" + ifc);
  LeaseRec r;
  r.status = k.get("status");
  r.address = k.get("address");
  r.gateway = k.get("gateway");
  r.gateway_ok = k.get("gateway_ok") == "yes";
  r.dns = k.get("dns");
  r.ntp = k.get("ntp");
  r.domain = k.get("domain");
  r.source = k.get("source");
  r.link = k.get("link");
  return r;
}

void Bringup::write_lease(const std::string &ifc, const LeaseRec &r) {
  Kv k(p_.state + "/dhcp/" + ifc);
  std::string out = "status=" + r.status + "\naddress=" + r.address + "\ngateway=" + r.gateway + "\ngateway_ok=" + (r.gateway_ok ? "yes" : "no") + "\ndns=" + r.dns +
                    "\nntp=" + r.ntp + "\ndomain=" + r.domain + "\nsource=" + r.source + "\nlink=" + r.link + "\n";
  mkdirs(p_.state + "/dhcp", 0700);
  write_atomic(p_.state + "/dhcp/" + ifc, out, 0600);
}

std::vector<std::string> Bringup::wired() const { return split_ws(get("wired")); }

// ---------------------------------------------------------------- 1. discovery

int Bringup::discover() {
  begin("discover");
  T2Link t2(h_, p_, log_);
  std::vector<std::string> t2s;
  for (auto &i : net_.t2_links()) { t2.configure(i); t2s.push_back(i); }
  set("t2_links", join(t2s, " "));
  std::vector<std::string> summary;
  std::string table;
  interfaces_.clear();
  for (auto &ifc : net_.ether()) {
    std::string kind = net_.kind(ifc), link = net_.link_state(ifc), desc = net_.description(ifc);
    interfaces_.push_back(ifc);
    kinds_[ifc] = kind;
    table += ifc + "\t" + kind + "\t" + link + "\t" + desc + "\n";
    std::string label = kind == "usb" ? "USB network or tethering" : "wired";
    if (link == "up") label += ", cable connected";
    else if (link == "no-cable") label += ", no cable";
    if (desc != "hardware description unavailable") label += "; " + desc;
    summary.push_back(ifc + " (" + label + ")");
  }
  write_atomic(p_.state + "/interfaces", table, 0600);
  auto radios = net_.radios();
  std::string rt;
  for (auto &r : radios) {
    std::string d = net_.description(r);
    rt += r + "\t" + d + "\n";
    summary.push_back(r + " (Wi-Fi" + (d != "hardware description unavailable" ? "; " + d : "") + ")");
  }
  write_atomic(p_.state + "/radios", rt, 0600);
  std::string ut;
  auto un = net_.unattached();
  for (auto &u : un) ut += u.selector + "\t" + u.cls + "\t" + u.description + "\n";
  write_atomic(p_.state + "/unattached", ut, 0600);
  if (!summary.empty()) say("Found " + std::to_string(summary.size()) + " network adapter(s): " + join(summary, ", ") + ".");
  else say("No network adapter is attached yet. A USB Ethernet adapter or phone tethering is enough to install.");
  for (auto &i : t2s) say(i + " is the Apple T2 controller's internal link, not a network connection; it is left out (IPv6 link-local only, for Touch ID).");
  for (auto &u : un) say(u.description + " (" + u.selector + ") has no driver attached yet; it may need firmware. The installer will try to load it.");
  set("wired", join(interfaces_, " "));
  set("radios", join(radios, " "));
  return 0;
}

// ---------------------------------------------------------------- 2. DHCP

LeaseRec Bringup::record(const std::string &ifc, const std::string &leasefile, const std::string &source, const std::string &link) {
  LeaseRec r;
  r.source = source;
  r.link = link.empty() ? "unknown" : link;
  Lease l;
  read_lease(leasefile, &l);
  r.address = net_.address(ifc);
  r.gateway = l.gateway();
  r.dns = l.dns;
  r.ntp = l.ntp;
  r.domain = l.domain;
  if (r.address.empty()) r.status = "no-lease";
  else {
    r.status = "lease";
    if (!r.gateway.empty() && gateway_answers(h_, ifc, r.address, r.gateway, 2)) r.gateway_ok = true;
  }
  return r;
}

LeaseRec Bringup::probe(const std::string &ifc) {
  h_.run({"ifconfig", ifc, "up"}, 10);
  std::string link = net_.link_state(ifc);
  for (int i = 0; i < c_.link_wait && link != "up" && link != "unknown"; i++) { h_.sleep_s(1); link = net_.link_state(ifc); }
  if (link == "no-cable") { LeaseRec r; r.status = "no-cable"; r.source = "none"; r.link = "no-cable"; return r; }
  std::string addr = net_.address(ifc);
  for (auto &f : {p_.state + "/dhcp/" + ifc + ".leases", p_.boot_leases + "/dhclient.leases." + ifc}) {
    Lease l;
    if (!addr.empty() && read_lease(f, &l) && l.address == addr) { log_.line(ifc + " already holds lease " + addr + " (" + f + ")"); return record(ifc, f, "existing", link); }
  }
  // The boot-time client may still be retrying; this probe owns the interface.
  stop_dhclient_for(h_, p_.dhclient_piddir, ifc, log_);
  std::string lease = p_.state + "/dhcp/" + ifc + ".leases";
  unlink(lease.c_str());
  log_.line("dhclient " + ifc + " (bounded to " + std::to_string(c_.dhcp_timeout) + "s)");
  auto r = h_.run({"dhclient", "-c", p_.state + "/dhclient.conf", "-l", lease, ifc}, c_.dhcp_timeout);
  log_.line("dhclient " + ifc + ": " + trim(r.out));
  if (net_.address(ifc).empty()) {
    // A client that found no offer keeps retrying in the background; stop it so it cannot claim the default route later.
    stop_dhclient_for(h_, p_.dhclient_piddir, ifc, log_);
    LeaseRec n;
    n.link = link;
    return n;
  }
  return record(ifc, lease, "probe", link);
}

int Bringup::score(const std::string &ifc) const {
  LeaseRec r = lease_of(ifc);
  if (r.status != "lease") return 0;
  if (!r.gateway_ok) return 1;
  std::string tab;
  read_file(p_.state + "/interfaces", &tab);  // ifc, kind, link, description
  for (auto &l : split(tab, '\n')) { auto f = split(l, '\t'); if (f.size() >= 2 && f[0] == ifc) return f[1] == "usb" ? 2 : 3; }
  return 3;
}

std::vector<std::string> Bringup::ranked() const {
  std::string def = const_cast<Bringup *>(this)->net_.default_interface();
  struct R { int score, owner; size_t order; std::string ifc; };
  std::vector<R> v;
  size_t n = 0;
  for (auto &ifc : wired()) {
    n++;
    if (!file_exists(p_.state + "/dhcp/" + ifc)) continue;
    int s = score(ifc);
    if (s > 0) v.push_back({s, ifc == def ? 1 : 0, n, ifc});
  }
  std::sort(v.begin(), v.end(), [](const R &a, const R &b) { return a.score != b.score ? a.score > b.score : a.owner != b.owner ? a.owner > b.owner : a.order < b.order; });
  std::vector<std::string> o;
  for (auto &r : v) o.push_back(r.ifc);
  return o;
}

int Bringup::use_primary(const std::string &ifc) {
  LeaseRec r = lease_of(ifc);
  if (r.status != "lease") return 1;
  if (valid_ipv4(r.gateway)) {
    h_.run({"route", "-q", "delete", "default"}, 5);
    if (!h_.run({"route", "-q", "add", "default", r.gateway}, 5).ok()) log_.line("could not add default route via " + r.gateway);
  }
  set("primary", ifc);
  set("primary_gateway", r.gateway);
  netselect().pin(ifc, {}, "");
  log_.line("primary connection: " + ifc + " via " + (r.gateway.empty() ? "no gateway" : r.gateway));
  return 0;
}

NetSelect Bringup::netselect() {
  NetSelectConfig nc;
  nc.dns_name = c_.dns_name;
  nc.dns_probe = c_.dns_probe;
  return NetSelect(h_, p_, log_, nc);
}

int Bringup::dhcp(const std::string &wanted) {
  begin("dhcp");
  write_atomic(p_.state + "/dhclient.conf",
               "timeout 15;\nretry 10;\nrequest subnet-mask, broadcast-address, time-offset, routers,\n        domain-name, domain-name-servers, host-name, ntp-servers, interface-mtu;\n", 0600);
  if (DIR *d = opendir((p_.state + "/dhcp").c_str())) {
    while (dirent *e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != ".." && !ends_with(n, ".leases")) unlink((p_.state + "/dhcp/" + n).c_str()); }
    closedir(d);
  }
  set("primary", "");
  auto ifs = wired();
  std::mutex mu;
  std::vector<std::thread> th;
  for (auto &ifc : ifs) {
    th.emplace_back([&, ifc] {
      LeaseRec r = probe(ifc);
      std::lock_guard<std::mutex> g(mu);
      write_lease(ifc, r);
    });
  }
  for (auto &t : th) t.join();
  for (auto &ifc : ifs) {
    LeaseRec r = lease_of(ifc);
    std::string label;
    if (r.status == "lease") {
      label = ifc + ": address " + r.address;
      if (!r.gateway.empty()) { label += ", gateway " + r.gateway; if (!r.gateway_ok) label += " (gateway did not answer)"; }
      else label += ", no gateway offered";
      if (!r.dns.empty()) label += ", DNS " + r.dns;
    } else if (r.status == "no-cable") label = ifc + ": no cable connected";
    else label = ifc + ": no DHCP answer within " + std::to_string(c_.dhcp_timeout) + " seconds";
    say(label + ".");
  }
  // Leases that arrived before the dhclient hooks could record them (the hooks write to /var/run, and an interface may have been configured by an
  // earlier client or before the hooks existed) are handed to netselect now, so that it knows every usable link and can move the route when one fails.
  for (auto &ifc : ifs) {
    LeaseRec r = lease_of(ifc);
    if (r.status != "lease") continue;
    std::string search;
    Lease l;
    for (auto &f : {p_.state + "/dhcp/" + ifc + ".leases", p_.boot_leases + "/dhclient.leases." + ifc}) if (read_lease(f, &l) && l.address == r.address) { search = l.search.empty() ? l.domain : l.search; break; }
    std::string dnslist = r.dns;
    for (auto &c : dnslist) if (c == ',') c = ' ';
    std::string gw = r.gateway;
    netselect().lease(ifc, "REBOOT", "0", r.address, gw, dnslist, search);
  }
  std::string primary;
  if (!wanted.empty()) {
    if (lease_of(wanted).status != "lease") { say("The requested interface " + wanted + " has no DHCP lease."); return 1; }
    primary = wanted;
  } else {
    auto r = ranked();
    if (!r.empty()) primary = r[0];
  }
  if (primary.empty()) {
    if (!ifs.empty()) say("No wired interface received a usable DHCP lease.");
    return 1;
  }
  use_primary(primary);
  say("Primary connection: " + primary + ".");
  return 0;
}

int Bringup::adopt(const std::string &ifc) {
  if (!valid_ifname(ifc)) return 1;
  std::string lease = p_.boot_leases + "/dhclient.leases." + ifc;
  if (file_exists(p_.state + "/dhcp/" + ifc + ".leases")) lease = p_.state + "/dhcp/" + ifc + ".leases";
  mkdirs(p_.state + "/dhcp", 0700);
  LeaseRec r = record(ifc, lease, "adopted", net_.link_state(ifc));
  write_lease(ifc, r);
  if (r.status != "lease") return 1;
  return use_primary(ifc);
}

int Bringup::apply_static(const std::string &ifc, const std::string &cidr, const std::string &gw, const std::string &dnslist) {
  if (!valid_ifname(ifc) || !valid_cidr(cidr) || !valid_ipv4(gw)) return 1;
  std::vector<std::string> servers;
  for (auto &s : split(dnslist, ',')) { std::string t = trim(s); if (valid_ipv4(t)) servers.push_back(t); }
  mkdirs(p_.state + "/dhcp", 0700);
  stop_dhclient_for(h_, p_.dhclient_piddir, ifc, log_);
  if (!h_.run({"ifconfig", ifc, "inet", cidr, "up"}, 10).ok()) return 1;
  h_.run({"route", "-q", "delete", "default"}, 5);
  if (!h_.run({"route", "-q", "add", "default", gw}, 5).ok()) return 1;
  LeaseRec r;
  r.status = "lease";
  r.address = cidr.substr(0, cidr.find('/'));
  r.gateway = gw;
  r.gateway_ok = true;
  r.dns = join(servers, ",");
  r.source = "static";
  r.link = net_.link_state(ifc);
  write_lease(ifc, r);
  set("primary", ifc);
  set("primary_gateway", gw);
  netselect().pin(ifc, {}, "");
  return 0;
}

// ---------------------------------------------------------------- 3. DNS

void Bringup::write_resolv(const std::string &domain, const std::vector<std::string> &servers) {
  std::string body = "# Daemonarchy installer: servers that answered a direct lookup of " + c_.dns_name + "\n";
  if (!domain.empty()) body += "search " + domain + "\n";
  for (auto &s : servers) body += "nameserver " + s + "\n";
  std::string target = resolve_link(p_.resolv);
  mkdirs(target.substr(0, target.find_last_of('/')), 0755);
  write_atomic(target, body, 0644);
}

int Bringup::dns_try(const std::string &label_in, const std::vector<std::string> &servers) {
  std::string label = label_in, primary = get("primary");
  auto probes = c_.dns_probe ? c_.dns_probe(servers, c_.dns_name, c_.dns_timeout * 1000, "") : dns_query_many(servers, c_.dns_name, c_.dns_timeout * 1000);
  LeaseRec pl = lease_of(primary);
  std::string dhcp_servers = "," + pl.dns + ",";
  std::vector<std::string> chosen;
  for (size_t i = 0; i < servers.size(); i++) {
    if (probes[i].ok()) { chosen.push_back(servers[i]); log_.line("DNS " + servers[i] + " answered"); }
    else if (label == "auto" && dhcp_servers.find("," + servers[i] + ",") != std::string::npos) say("The network's DNS server " + servers[i] + " did not answer a lookup of " + c_.dns_name + ".");
    else log_.line("DNS " + servers[i] + " did not answer");
  }
  if (chosen.empty()) return 1;
  if (chosen.size() > 3) chosen.resize(3);
  if (label == "auto") {
    bool configured = std::find(extra_dns.begin(), extra_dns.end(), chosen[0]) != extra_dns.end();
    if (configured) label = "configured";
    else if (dhcp_servers.find("," + chosen[0] + ",") != std::string::npos) label = "dhcp";
    else label = "public";
    if (label != "public" && pl.source == "static") label = "static";
  }
  std::string domain = pl.domain;
  write_resolv(domain, chosen);
  set("dns", join(chosen, ","));
  set("dns_source", label);
  set("dns_domain", domain);
  if (!primary.empty()) netselect().pin(primary, chosen, domain);
  std::string list = join(chosen, " ");
  if (label == "dhcp") say("DNS works through the network's own server: " + list + ".");
  else if (label == "static" || label == "configured") say("DNS works through the configured server: " + list + ".");
  else if (label == "public") say("Using public DNS that answered directly: " + list + ".");
  else say("Using your DNS server " + list + "; it answered a lookup of " + c_.dns_name + ".");
  return 0;
}

int Bringup::dns() {
  begin("dns");
  set("dns", "");
  std::string primary = get("primary");
  if (primary.empty()) { say("DNS cannot be checked before a network connection exists."); return 1; }
  std::vector<std::string> cands;
  std::set<std::string> seen;
  std::vector<std::string> all = extra_dns;
  for (auto &s : split(lease_of(primary).dns, ',')) all.push_back(s);
  for (auto &s : c_.public_dns) all.push_back(s);
  for (auto &s : all) if (valid_ipv4(s) && seen.insert(s).second) cands.push_back(s);
  if (dns_try("auto", cands) == 0) return 0;
  say("None of " + std::to_string(cands.size()) + " DNS servers answered a lookup of " + c_.dns_name + " through " + primary + " (public DNS may be blocked on this network).");
  return 1;
}

int Bringup::dns_with_fallback() {
  if (dns() == 0) return 0;
  std::string tried = get("primary");
  for (auto &ifc : ranked()) {
    if (ifc == tried) continue;
    if (use_primary(ifc) != 0) continue;
    if (dns() == 0) { say("Primary connection changed to " + ifc + " because DNS works there."); return 0; }
  }
  if (!tried.empty()) use_primary(tried);
  return 1;
}

int Bringup::dns_user(const std::string &server) {
  begin("dns");
  if (!valid_ipv4(server)) { say(server + " is not a valid IPv4 server address."); return 2; }
  if (dns_try("user", {server}) == 0) return 0;
  say(server + " did not answer a lookup of " + c_.dns_name + "; it was not used.");
  return 1;
}

void Bringup::dns_ensure() {
  std::string dns = get("dns");
  if (dns.empty()) return;
  std::string first = split(dns, ',')[0], cur;
  read_file(resolve_link(p_.resolv), &cur);
  if (cur.find("nameserver " + first + "\n") != std::string::npos) return;
  log_.line("resolv.conf no longer lists " + first + "; restoring the checked servers");
  write_resolv(get("dns_domain"), split(dns, ','));
}

// ---------------------------------------------------------------- 4. clock

long Bringup::clock_floor() {
  std::string v;
  if (read_file(p_.share + "/build-epoch", &v)) { v = trim(v); if (!v.empty() && v.find_first_not_of("0123456789") == std::string::npos) return atol(v.c_str()); }
  long m = file_mtime(p_.share + "/version");
  return m > 0 ? m : c_.clock_floor_default;
}

std::string Bringup::clock_status() {
  long now = h_.now(), floor = clock_floor();
  if (now < floor) return "before-build";
  std::string cert = p_.share + "/secureboot/certificate.pem";
  if (file_exists(cert) && h_.have("openssl") && !h_.run({"openssl", "x509", "-checkend", "0", "-noout", "-in", cert}, 10).ok()) return "certificate-expired";
  if (now > floor + c_.clock_max_age) return "implausible";
  return "usable";
}

int Bringup::clock_sync() {
  std::vector<std::string> servers = split(lease_of(get("primary")).ntp, ',');
  servers.insert(servers.end(), c_.ntp_servers.begin(), c_.ntp_servers.end());
  std::string to = std::to_string(c_.ntp_timeout);
  for (auto &s : servers) {
    if (s.empty()) continue;
    if (h_.have("sntp") && h_.run({"sntp", "-S", "-t", to, s}, c_.ntp_timeout + 2).ok()) { say("Clock set from network time server " + s + "."); return 0; }
    // ntpd may own UDP 123 on the live system; -u uses an unprivileged port.
    if (h_.have("ntpdate") && h_.run({"ntpdate", "-u", "-b", "-t", to, s}, c_.ntp_timeout + 2).ok()) { say("Clock set from network time server " + s + "."); return 0; }
    log_.line("no time from " + s);
  }
  return 1;
}

int Bringup::clock() {
  begin("clock");
  auto fmt = [](long t) { std::string s = utc_stamp(t); return s.substr(0, 10) + " " + s.substr(11, 5) + " UTC"; };
  long floor = clock_floor();
  std::string st = clock_status();
  if (st == "usable") {
    say("System time " + fmt(h_.now()) + " is usable (the image was built " + fmt(floor) + ").");
    set("clock", "usable");
    return 0;
  }
  if (st == "before-build") say("The clock reads " + fmt(h_.now()) + ", before this image was built (" + fmt(floor) + "). Signature and certificate checks would fail.");
  else if (st == "certificate-expired") say("The clock reads " + fmt(h_.now()) + ", after the image's signing certificate expires.");
  else say("The clock reads " + fmt(h_.now()) + ", more than three years after this image was built.");
  if (!get("primary").empty() && clock_sync() == 0) {
    st = clock_status();
    if (st == "usable" || st == "implausible") { say("System time is now " + fmt(h_.now()) + "."); set("clock", "synchronized"); return 0; }
    if (st == "certificate-expired") { say("Network time confirms the image's signing certificate has expired. Download a newer image."); set("clock", "expired"); return 3; }
  } else {
    say("Network time synchronization did not answer.");
  }
  set("clock", "wrong");
  return 1;
}

// ---------------------------------------------------------------- 5. firmware, 6. Wi-Fi radios

int Bringup::firmware() {
  begin("firmware");
  bool ok = true;
  auto msgs = Firmware(h_, p_, log_).load(&ok);
  for (auto &m : msgs) say(m);
  if (msgs.empty()) say("No attached device needs firmware beyond what is already loaded.");
  else if (ok) say("Every device that asked for firmware has it now.");
  set("firmware", ok ? "ok" : "incomplete");
  return ok ? 0 : 1;
}

int Bringup::wifi_prepare(const std::string &wanted) {
  begin("wifi-prepare");
  // Drivers for devices that attached without one (generic firmware is on the media, so this needs no network).
  if (h_.have("devmatch"))
    for (auto &m : split_ws(h_.run({"devmatch"}, 20).out)) {
      if (m.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") != std::string::npos) continue;
      if (h_.run({"kldload", "-n", m}, 30).ok()) log_.line("loaded driver " + m);
    }
  std::string ut;
  read_file(p_.state + "/unattached", &ut);
  for (auto &l : split(ut, '\n')) {
    auto f = split(l, '\t');
    if (f.size() >= 3 && starts_with(f[0], "pci") && h_.run({"devctl", "attach", f[0]}, 30).ok()) log_.line("attached " + f[0] + " (" + f[2] + ")");
  }
  bool fw_ok = true;
  for (auto &m : Firmware(h_, p_, log_).load(&fw_ok)) say(m);
  auto radios = net_.radios();
  set("radios", join(radios, " "));
  if (radios.empty()) {
    say("No Wi-Fi radio is available.");
    set("wifi_radio", "");
    return 0;
  }
  std::string dev = wanted.empty() ? radios[0] : wanted;
  if (std::find(radios.begin(), radios.end(), dev) == radios.end()) { say("Wi-Fi radio " + dev + " is not attached."); return 1; }
  std::string err = wifi_.create(dev, country);
  if (!err.empty()) { say(err); return 1; }
  set("wifi_radio", dev);
  say("Wi-Fi radio ready: " + dev + " (" + net_.description(dev) + ") as wlan0.");
  return 0;
}

int Bringup::wifi_join(const Profile &p) {
  begin("wifi-join");
  if (p.ssid.empty()) { say("No Wi-Fi network is configured."); return 1; }
  Profile q = p;
  if (q.country.empty()) q.country = country;
  std::string err = wifi_.connect(q);
  set("wifi_error", err);
  if (!err.empty()) { say("Could not join " + p.ssid + ": " + err); return 1; }
  adopt("wlan0");
  say("Joined Wi-Fi network " + p.ssid + "; wlan0 address " + net_.address("wlan0") + ".");
  return 0;
}

// ---------------------------------------------------------------- the pipeline

int Bringup::checks() {
  if (run("dns", "Checking name resolution", [&] { return dns_with_fallback(); }) != 0) {
    set("failure", "No DNS server answered. Set a resolver that answers, or allow DNS to 1.1.1.1, 8.8.8.8 or 9.9.9.9.");
    return 1;
  }
  int c = run("clock", "Checking the clock", [&] { return clock(); });
  if (c == 3) { set("failure", "The image signing certificate has expired."); return 1; }
  if (c != 0) { set("failure", "The system clock is wrong and network time did not answer. Set the firmware clock to UTC, or allow NTP to pool.ntp.org."); return 1; }
  if (run("firmware", "Checking firmware", [&] { return firmware(); }) != 0) log_.line("firmware step incomplete; continuing");
  return 0;
}

int Bringup::pipeline(const Answers &a) {
  auto fail = [&](const std::string &m) { set("failure", m); log_.line("FAILED: " + m); return 1; };
  reset();
  run("discover", "Looking for network adapters", [&] { return discover(); });
  for (auto &s : split(a.dns, ',')) { std::string t = trim(s); if (!t.empty()) extra_dns.push_back(t); }
  if (!a.wifi.country.empty()) country = a.wifi.country;
  if (a.mode == "static") {
    if (!valid_ifname(a.ifc) || !valid_cidr(a.addr) || !valid_ipv4(a.gw)) return fail("Static addressing needs an interface, an address with prefix length and a gateway.");
    if (apply_static(a.ifc, a.addr, a.gw, a.dns) != 0) return fail("Could not apply the static address to " + a.ifc + ".");
  } else if (a.mode == "wifi") {
    if (run("wifi-prepare", "Preparing Wi-Fi radios", [&] { return wifi_prepare(a.ifc); }) != 0 || get("wifi_radio").empty()) return fail("No usable Wi-Fi radio.");
    if (run("wifi-join", "Joining Wi-Fi", [&] { return wifi_join(a.wifi); }) != 0) return fail("Could not join the configured Wi-Fi network.");
  } else {
    run("dhcp", "Asking for an address", [&] { return dhcp(a.ifc); });
  }
  if (!get("primary").empty()) {
    if (checks() != 0) return 1;
    // Radios become usable now that any firmware is in place.
    if (a.mode != "wifi") run("wifi-prepare", "Preparing Wi-Fi radios", [&] { return wifi_prepare(""); });
    return 0;
  }
  // No wired network: Wi-Fi first with local firmware, then the checks over Wi-Fi.
  run("wifi-prepare", "Preparing Wi-Fi radios", [&] { return wifi_prepare(""); });
  if (get("wifi_radio").empty()) return fail("No wired interface received a DHCP lease and no Wi-Fi radio is available.");
  if (a.wifi.ssid.empty()) return fail("No wired interface received a DHCP lease and no Wi-Fi network is configured.");
  if (run("wifi-join", "Joining Wi-Fi", [&] { return wifi_join(a.wifi); }) != 0) return fail("No wired interface received a DHCP lease and Wi-Fi did not connect.");
  return checks();
}

}  // namespace dnet
