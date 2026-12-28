#include "cli.h"

#include <unistd.h>

#include <iostream>
#include <map>
#include <memory>
#include <set>

#include "bringup.h"
#include "firmware.h"
#include "netselect.h"
#include "screens.h"
#include "t2link.h"

namespace dnet {

static std::string unquote(std::string v) {
  v = trim(v);
  if (v.size() >= 2 && ((v.front() == '\'' && v.back() == '\'') || (v.front() == '"' && v.back() == '"'))) return v.substr(1, v.size() - 2);
  std::string o;
  for (size_t i = 0; i < v.size(); i++) { if (v[i] == '\\' && i + 1 < v.size()) i++; o += v[i]; }  // printf %q escapes
  return o;
}

bool parse_answers(const std::string &text, Answers *a) {
  for (auto &l : split(text, '\n')) {
    size_t eq = l.find('=');
    if (eq == std::string::npos || l[0] == '#') continue;
    std::string k = trim(l.substr(0, eq)), v = unquote(l.substr(eq + 1));
    if (k == "net_mode") a->mode = v;
    else if (k == "net_if") a->ifc = v;
    else if (k == "net_addr") a->addr = v;
    else if (k == "net_gw") a->gw = v;
    else if (k == "net_dns") a->dns = v;
    else if (k == "wifi_ssid") a->wifi.ssid = v;
    else if (k == "wifi_psk") a->wifi.psk = v;
    else if (k == "wifi_hidden") a->wifi.hidden = v == "true";
    else if (k == "wifi_country") a->wifi.country = v;
  }
  return a->mode == "dhcp" || a->mode == "static" || a->mode == "wifi";
}

namespace {

struct Opts {
  std::vector<std::string> pos;
  std::map<std::string, std::string> kv;
  std::set<std::string> flags;
};
const std::set<std::string> kValued = {"--mode", "--if", "--addr", "--gw", "--dns", "--ssid", "--psk-file", "--bssid", "--country", "--answers", "--record", "--radio"};
const std::set<std::string> kBool = {"--interactive", "--bsddialog", "--plain", "--hidden", "--psk-stdin"};

bool parse_opts(const std::vector<std::string> &args, size_t from, Opts *o, std::ostream &err) {
  for (size_t i = from; i < args.size(); i++) {
    const std::string &a = args[i];
    if (kValued.count(a)) {
      if (i + 1 >= args.size()) { err << "daemonarchy-net: " << a << " needs a value\n"; return false; }
      o->kv[a] = args[++i];
    } else if (kBool.count(a)) o->flags.insert(a);
    else if (starts_with(a, "--")) { err << "daemonarchy-net: unknown option " << a << "\n"; return false; }
    else o->pos.push_back(a);
  }
  return true;
}

std::string read_psk(const Opts &o, std::istream *in = nullptr) {
  auto f = o.kv.find("--psk-file");
  std::string t;
  if (f != o.kv.end() && read_file(f->second, &t)) return t.substr(0, t.find('\n'));
  if (o.flags.count("--psk-stdin")) { std::getline(in ? *in : std::cin, t); return t; }
  const char *e = getenv("DAEMONARCHY_WIFI_PSK");
  return e ? e : "";
}

const char *kUsageText =
    "usage: daemonarchy-net up [--interactive] [--bsddialog|--plain] [--mode dhcp|static|wifi] [--if IF] [--addr A/N] [--gw G] [--dns S,S]\n"
    "                          [--ssid NAME] [--psk-file FILE] [--hidden] [--bssid MAC] [--country CC] [--answers FILE] [--record FILE]\n"
    "       daemonarchy-net addresses | discover | status | report | firmware\n"
    "       daemonarchy-net wifi save|restore|scan|join SSID|config SSID|rcconf RADIO\n"
    "       daemonarchy-net netselect lease|link-down|elect|watch|status|unpin ...\n"
    "       daemonarchy-net t2link is|list|rc-vars|attach|configure|status ...\n";

int cmd_up(const Opts &o, Host &h, const Paths &p, std::ostream &out, std::ostream &err, Ui *ui_override) {
  Answers a;
  auto get = [&](const char *k) { auto i = o.kv.find(k); return i == o.kv.end() ? std::string() : i->second; };
  if (!get("--answers").empty()) {
    std::string t;
    if (!read_file(get("--answers"), &t) || !parse_answers(t, &a)) { err << "daemonarchy-net: cannot use the answers in " << get("--answers") << "\n"; return kUsage; }
  }
  if (!get("--mode").empty()) a.mode = get("--mode");
  if (a.mode != "dhcp" && a.mode != "static" && a.mode != "wifi") { err << "daemonarchy-net: --mode is dhcp, static or wifi\n"; return kUsage; }
  if (!get("--if").empty()) a.ifc = get("--if");
  if (!get("--addr").empty()) a.addr = get("--addr");
  if (!get("--gw").empty()) a.gw = get("--gw");
  if (!get("--dns").empty()) a.dns = get("--dns");
  if (!get("--ssid").empty()) a.wifi.ssid = get("--ssid");
  if (!get("--bssid").empty()) a.wifi.bssid = get("--bssid");
  if (!get("--country").empty()) a.wifi.country = get("--country");
  if (o.flags.count("--hidden")) a.wifi.hidden = true;
  std::string psk = read_psk(o);
  if (!psk.empty()) a.wifi.psk = psk;
  if (!a.wifi.country.empty() && !valid_country(a.wifi.country)) { err << "daemonarchy-net: the country is two capital letters, like US or DE\n"; return kUsage; }
  mkdirs(p.state, 0700);
  Bringup b(h, p);
  int rc;
  if (o.flags.count("--interactive")) {
    std::unique_ptr<Ui> own;
    Ui *ui = ui_override;
    if (!ui) {
      if (!o.flags.count("--plain") && (o.flags.count("--bsddialog") || (isatty(1) && h.have("bsddialog")))) own.reset(new DialogUi());
      else own.reset(new PlainUi(&std::cin, &out));
      ui = own.get();
    }
    Screens s(b, *ui);
    rc = s.run(a) == 0 ? kOk : kLeft;
  } else {
    b.on_done = [&](const std::string &, int, const std::vector<std::string> &lines) { for (auto &l : lines) out << "  network: " << l << "\n"; };
    rc = b.pipeline(a) == 0 ? kOk : kFailed;
    if (rc != kOk) err << "Network setup failed: " << b.failure() << "\nDiagnostic log: " << p.log << "\n";
  }
  if (rc == kOk) {
    std::string primary = b.get("primary");
    out << "Network ready: " << primary << " (" << b.ifaces().address(primary) << ") gateway " << b.get("primary_gateway") << ", DNS " << b.get("dns") << " (" << b.get("dns_source") << ")\n";
    if (!get("--record").empty()) {
      std::string rec;
      read_file(get("--record"), &rec);
      if (a.mode == "dhcp") rec += primary == "wlan0" ? "net_mode=wifi\nnet_if=" + b.get("wifi_radio") + "\n" : "net_if=" + primary + "\n";
      rec += "net_dns=" + b.get("dns") + "\nnet_dns_source=" + b.get("dns_source") + "\n";
      write_atomic(get("--record"), rec, 0600);
    }
  }
  return rc;
}

int cmd_wifi(const std::vector<std::string> &args, const Opts &o, Host &h, const Paths &p, std::ostream &out, std::ostream &err) {
  if (o.pos.empty()) { err << kUsageText; return kUsage; }
  Log log(p.log);
  Wifi w(h, p, log);
  const std::string &v = o.pos[0];
  if (v == "save" || v == "restore") {
    std::string e = v == "save" ? w.save() : w.restore();
    if (!e.empty()) { err << "daemonarchy-net: " << e << "\n"; return kFailed; }
    out << (v == "save" ? "Wi-Fi profile retained with the debug grant.\n" : "Wi-Fi recovery requested. Check WPA and DHCP status before relying on this address.\n");
    return kOk;
  }
  if (v == "config" && o.pos.size() == 2) {
    // For the installer: the wpa_supplicant.conf of the installed system (the desktop's Wi-Fi panel joins and forgets through wpa_cli, hence the group).
    Profile pr;
    pr.ssid = o.pos[1];
    pr.psk = read_psk(o);
    pr.hidden = o.flags.count("--hidden") > 0;
    if (o.kv.count("--bssid")) pr.bssid = o.kv.at("--bssid");
    if (o.kv.count("--country")) pr.country = o.kv.at("--country");
    std::string why = check_profile(pr);
    if (!why.empty()) { err << "daemonarchy-net: " << why << "\n"; return kFailed; }
    out << wpa_config(pr, "DIR=/var/run/wpa_supplicant GROUP=wheel");
    return kOk;
  }
  if (v == "rcconf" && o.pos.size() == 2 && valid_ifname(o.pos[1])) {
    // The rc.conf lines that bring the radio up on the installed system.
    out << "wlans_" << o.pos[1] << "=\"wlan0\"\nifconfig_wlan0=\"WPA DHCP\"\n";
    auto c = o.kv.find("--country");
    if (c != o.kv.end()) {
      if (!valid_country(c->second)) { err << "daemonarchy-net: the country is two capital letters, like US or DE\n"; return kFailed; }
      out << "create_args_wlan0=\"country " << c->second << "\"\n";
    }
    return kOk;
  }
  Bringup b(h, p);
  auto c = o.kv.find("--country");
  if (c != o.kv.end()) b.country = c->second;
  auto r = o.kv.find("--radio");
  if (v == "scan") {
    if (b.wifi_prepare(r == o.kv.end() ? "" : r->second) != 0 || b.get("wifi_radio").empty()) { err << b.report({"wifi-prepare"}); return kFailed; }
    for (auto &ap : strongest_per_ssid(w.scan())) out << ap.ssid << "\t" << ap.bssid << "\t" << ap.signal << "\t" << (ap.security == Security::Open ? "open" : ap.security == Security::Personal ? (ap.sae ? "wpa3" : "wpa2") : ap.security == Security::Enterprise ? "enterprise" : "wep") << "\n";
    return kOk;
  }
  if (v == "join" && o.pos.size() == 2) {
    Profile pr;
    pr.ssid = o.pos[1];
    pr.psk = read_psk(o);
    pr.hidden = o.flags.count("--hidden") > 0;
    if (o.kv.count("--bssid")) pr.bssid = o.kv.at("--bssid");
    pr.country = b.country;
    if (b.wifi_prepare(r == o.kv.end() ? "" : r->second) != 0 || b.get("wifi_radio").empty()) { err << b.report({"wifi-prepare"}); return kFailed; }
    if (b.wifi_join(pr) != 0) { err << b.report({"wifi-join"}); return kFailed; }
    out << b.report({"wifi-join"});
    return kOk;
  }
  (void)args;
  err << kUsageText;
  return kUsage;
}

int cmd_netselect(const std::vector<std::string> &args, Host &h, const Paths &p, std::ostream &out, std::ostream &err) {
  Log log(p.log);
  NetSelect ns(h, p, log);
  if (args.size() < 2) { err << kUsageText; return kUsage; }
  const std::string &v = args[1];
  if (v == "lease" && args.size() >= 8) return ns.lease(args[2], args[3], args[4], args[5], args[6], args[7], args.size() > 8 ? args[8] : "");
  if (v == "link-down" && args.size() >= 3) return ns.link_down(args[2]);
  if (v == "elect") return ns.elect();
  if (v == "watch") {
    // `watch --daemon --pidfile FILE`: detach by ourselves (rc.d starts it this way; daemon(8) would stay attached to the script's output).
    bool background = false;
    std::string pidfile;
    for (size_t i = 2; i < args.size(); i++) { if (args[i] == "--daemon") background = true; else if (args[i] == "--pidfile" && i + 1 < args.size()) pidfile = args[++i]; }
    if (background && daemon(0, 0) != 0) { err << "daemonarchy-net: cannot detach\n"; return kFailed; }
    if (!pidfile.empty()) write_atomic(pidfile, std::to_string((long)getpid()) + "\n");
    return netselect_watch(h, p, log, NetSelectConfig(), pidfile);
  }
  if (v == "status") { out << ns.status(); return kOk; }
  if (v == "unpin") { ns.unpin(); return kOk; }
  err << kUsageText;
  return kUsage;
}

int cmd_t2link(const std::vector<std::string> &args, Host &h, const Paths &p, std::ostream &out, std::ostream &err) {
  Log log(p.log);
  T2Link t(h, p, log);
  if (args.size() < 2) { err << kUsageText; return kUsage; }
  const std::string &v = args[1];
  if (v == "is" && args.size() >= 3) return t.is(args[2]) ? kOk : kFailed;
  if (v == "list") { for (auto &i : t.list()) out << i << "\n"; return kOk; }
  if (v == "rc-vars") { out << t.rc_vars(); return kOk; }
  if (v == "attach" && args.size() >= 3) return t.attach(args[2]) ? kOk : kFailed;
  if (v == "configure" && args.size() >= 3) return t.configure(args[2]) ? kOk : kFailed;
  if (v == "status") { out << t.status(); return kOk; }
  err << kUsageText;
  return kUsage;
}

}  // namespace

int cli_main(const std::vector<std::string> &args, Host &host, const Paths &paths, std::ostream &out, std::ostream &err, Ui *ui_override) {
  if (args.empty() || args[0] == "-h" || args[0] == "--help" || args[0] == "help") { (args.empty() ? err : out) << kUsageText; return args.empty() ? kUsage : kOk; }
  const std::string &cmd = args[0];
  if (cmd == "netselect") return cmd_netselect(args, host, paths, out, err);
  if (cmd == "t2link") return cmd_t2link(args, host, paths, out, err);
  Opts o;
  if (!parse_opts(args, 1, &o, err)) return kUsage;
  if (cmd == "up") return cmd_up(o, host, paths, out, err, ui_override);
  if (cmd == "wifi") return cmd_wifi(args, o, host, paths, out, err);
  if (cmd == "addresses") {
    auto eps = Ifaces(host).endpoints();
    for (auto &e : eps) out << e.address << " " << e.ifname << "\n";
    return eps.empty() ? kFailed : kOk;
  }
  if (cmd == "status") {
    Bringup b(host, paths);
    for (auto &kv : Kv(paths.state + "/result").all()) out << kv.first << "=" << kv.second << "\n";
    out << NetSelect(host, paths, Log(paths.log)).status();
    return kOk;
  }
  if (cmd == "discover") {  // what the adapters are; changes nothing except setting the Apple T2 link to IPv6 link-local only
    mkdirs(paths.state, 0700);
    Bringup b(host, paths);
    b.discover();
    out << b.report({"discover"});
    return kOk;
  }
  if (cmd == "report") { Bringup b(host, paths); out << b.report_all(); return kOk; }
  if (cmd == "firmware") {
    bool ok = true;
    auto msgs = Firmware(host, paths, Log(paths.log)).load(&ok);
    if (msgs.empty()) out << "No device has asked for firmware it did not get.\n";
    for (auto &m : msgs) out << m << "\n";
    return ok ? kOk : kFailed;
  }
  err << "daemonarchy-net: unknown command " << cmd << "\n" << kUsageText;
  return kUsage;
}

}  // namespace dnet
