#include "netselect.h"

#include <fcntl.h>
#include <dirent.h>
#include <sys/file.h>
#include <unistd.h>

#include <algorithm>
#include <regex>
#include <set>

#include "dns.h"
#include "ifinfo.h"

namespace dnet {

struct NetSelect::Lock {
  int fd = -1;
  Lock(const std::string &dir, int timeout_s) {
    mkdirs(dir, 0755);
    fd = open((dir + "/lock").c_str(), O_RDWR | O_CREAT, 0600);
    if (fd < 0) return;
    for (int i = 0; i < timeout_s * 10; i++) {
      if (flock(fd, LOCK_EX | LOCK_NB) == 0) return;
      usleep(100000);
    }
    close(fd);
    fd = -1;
  }
  ~Lock() { if (fd >= 0) { flock(fd, LOCK_UN); close(fd); } }
  bool held() const { return fd >= 0; }
};

std::string NetSelect::link(const std::string &ifc) {
  std::string out = h_.run({"ifconfig", ifc}, 5).out;
  if (out.empty() || starts_with(out, "ifconfig:")) return "absent";
  std::string st = parse_link_state(out);
  return st == "no-cable" ? "no-carrier" : st == "up" || st == "unknown" ? st : "down";
}

bool gateway_answers(Host &h, const std::string &ifc, const std::string &addr, const std::string &gw, int timeout_s) {
  if (!valid_ipv4(gw)) return false;
  h.run({"ping", "-c", "1", "-t", std::to_string(timeout_s), "-S", addr, gw}, timeout_s + 2);
  std::string out = h.run({"arp", "-n", gw}, 5).out;
  static const std::regex at(" at ([0-9a-fA-F]{1,2}:){5}[0-9a-fA-F]{1,2} on ([a-z0-9_]+)");
  std::smatch m;
  return std::regex_search(out, m, at) && m[2].str() == ifc;
}

bool NetSelect::gateway_ok(const std::string &ifc, const std::string &addr, const std::string &gw) { return gateway_answers(h_, ifc, addr, gw, c_.gateway_timeout); }

int NetSelect::lease(const std::string &ifc, std::string reason, const std::string &status, const std::string &addr, std::string gw, const std::string &dns,
                     const std::string &search) {
  if (!valid_ifname(ifc)) return 1;
  mkdirs(p_.run, 0755);
  if (T2Link(h_, p_, log_).is(ifc)) {
    log_.line(ifc + " " + reason + " ignored: Apple T2 internal link, never a route or DNS candidate");
    if (file_exists(p_.run + "/cand." + ifc)) return locked_drop(ifc);
    return 0;
  }
  if (reason == "TIMEOUT" && status != "0") reason = "TIMEOUT-FAIL";
  std::map<std::string, std::string> pend;
  static const std::set<std::string> live = {"BOUND", "RENEW", "REBIND", "REBOOT", "TIMEOUT"};
  if (live.count(reason)) {
    if (!valid_ipv4(addr)) { log_.line(ifc + " " + reason + " ignored: no valid address"); return 0; }
    gw = split_ws(gw).empty() ? "" : split_ws(gw)[0];
    if (!valid_ipv4(gw)) gw.clear();
    std::string lk = link(ifc);
    int cls = 0;
    bool gw_ok = false;
    if (!gw.empty() && gateway_ok(ifc, addr, gw)) { gw_ok = true; cls = 2; }
    else if (!gw.empty()) cls = 1;
    std::vector<std::string> servers, ok_servers, rcodes;
    for (auto &s : split_ws(dns)) { if (valid_ipv4(s) && servers.size() < 3) servers.push_back(s); }
    auto probes = c_.dns_probe ? c_.dns_probe(servers, c_.dns_name, c_.dns_timeout * 1000, addr) : dns_query_many(servers, c_.dns_name, c_.dns_timeout * 1000, addr);
    for (size_t i = 0; i < servers.size(); i++)
      if (probes[i].answered) { ok_servers.push_back(servers[i]); rcodes.push_back(servers[i] + ":" + dns_rcode_name(probes[i].rcode)); }
    if (cls == 2 && !ok_servers.empty()) cls = 3;
    std::string clean;
    for (char ch : search) if (isalnum((unsigned char)ch) || ch == '.' || ch == '-' || ch == ' ') clean += ch;
    pend = {{"status", "lease"}, {"reason", reason}, {"address", addr}, {"gateway", gw}, {"gateway_ok", gw_ok ? "yes" : "no"}, {"dns", join(split_ws(dns), " ")},
            {"dns_ok", join(ok_servers, " ")}, {"dns_rcodes", join(rcodes, " ")}, {"search", join(split_ws(clean), " ")}, {"link", lk}, {"class", std::to_string(cls)}};
    log_.line(ifc + " " + reason + " address=" + addr + " gateway=" + (gw.empty() ? "none" : gw) + " gateway_arp=" + (gw_ok ? "yes" : "no") + " dns=[" +
              join(split_ws(dns), " ") + "] answered=[" + join(rcodes, " ") + "] link=" + lk + " class=" + std::to_string(cls));
  } else {
    pend = {{"status", "gone"}, {"reason", reason}, {"class", "0"}};
    log_.line(ifc + " " + reason + ": lease ended");
  }
  return locked_commit(ifc, pend);
}

int NetSelect::link_down(const std::string &ifc) {
  if (!valid_ifname(ifc)) return 1;
  Kv cand(p_.run + "/cand." + ifc);
  auto m = cand.all();
  if (m.empty()) return 0;
  m["status"] = "link-down";
  m["reason"] = "LINK_DOWN";
  m["link"] = "down";
  log_.line(ifc + " link down");
  return locked_commit(ifc, m);
}

// A candidate recorded as link-down when LINK_DOWN arrived is not dead for good: nothing hands a LINK_UP to us, and dhclient renews without a hook when the
// lease is still valid. So the kernel's word counts: when the link is up again, the interface is UP, it still holds the leased address and its gateway
// answers, the candidate is a lease again (it keeps its class and its place in line). Called under the lock.
bool NetSelect::revive(const std::string &ifc) {
  Kv c(p_.run + "/cand." + ifc);
  if (c.get("status") != "link-down") return false;
  std::string lk = link(ifc);
  if (lk != "up" && lk != "unknown") return false;
  auto addrs = parse_inet_addresses(h_.run({"ifconfig", ifc, "inet"}, 5).out);
  if (std::find(addrs.begin(), addrs.end(), c.get("address")) == addrs.end()) return false;
  std::string gw = c.get("gateway");
  if (!gw.empty() && !gateway_ok(ifc, c.get("address"), gw)) return false;
  auto m = c.all();
  m["status"] = "lease";
  m["reason"] = "LINK_UP";
  m["link"] = lk;
  std::string out;
  for (auto &kv : m) out += kv.first + "=" + kv.second + "\n";
  write_atomic(p_.run + "/cand." + ifc, out, 0644);
  log_.line(ifc + " link up again: lease " + c.get("address") + " usable");
  return true;
}

int NetSelect::link_up(const std::string &ifc) {
  if (!valid_ifname(ifc)) return 1;
  Lock l(p_.run, c_.lock_timeout);
  if (!l.held()) { log_.line("lock not acquired within " + std::to_string(c_.lock_timeout) + "s for " + ifc); return 1; }
  revive(ifc);
  do_elect();
  return 0;
}

int NetSelect::elect() {
  Lock l(p_.run, c_.lock_timeout);
  if (!l.held()) { log_.line("lock not acquired within " + std::to_string(c_.lock_timeout) + "s for elect"); return 1; }
  do_elect();
  return 0;
}

int NetSelect::locked_drop(const std::string &ifc) {
  Lock l(p_.run, c_.lock_timeout);
  if (!l.held()) { log_.line("lock not acquired for drop " + ifc); return 1; }
  unlink((p_.run + "/cand." + ifc).c_str());
  do_elect();
  return 0;
}

int NetSelect::locked_commit(const std::string &ifc, const std::map<std::string, std::string> &pending) {
  Lock l(p_.run, c_.lock_timeout);
  if (!l.held()) { log_.line("lock not acquired within " + std::to_string(c_.lock_timeout) + "s for " + ifc); return 1; }
  Kv cand(p_.run + "/cand." + ifc);
  auto m = pending;
  auto pi = m.find("status");
  if (pi != m.end() && pi->second == "lease") {
    // First-usable order: a candidate keeps its place while it holds the same address, and joins the back of the line otherwise.
    std::string seq;
    if (cand.get("status") == "lease" && cand.get("address") == m["address"]) seq = cand.get("seq");
    if (seq.empty()) {
      Kv counter(p_.run + "/seq");
      long n = atol(counter.get("n").c_str()) + 1;
      counter.set("n", std::to_string(n));
      seq = std::to_string(n);
    }
    m["seq"] = seq;
  }
  std::string out;
  for (auto &kv : m) out += kv.first + "=" + kv.second + "\n";
  write_atomic(p_.run + "/cand." + ifc, out, 0644);
  do_elect();
  return 0;
}

bool NetSelect::valid_candidate(const std::string &ifc) {
  Kv c(p_.run + "/cand." + ifc);
  if (c.get("status") != "lease") return false;
  if (T2Link(h_, p_, log_).is(ifc)) return false;
  if (atoi(c.get("class").c_str()) < 1) return false;
  std::string lk = link(ifc);
  if (lk != "up" && lk != "unknown") return false;
  auto addrs = parse_inet_addresses(h_.run({"ifconfig", ifc, "inet"}, 5).out);
  return std::find(addrs.begin(), addrs.end(), c.get("address")) != addrs.end();
}

std::pair<std::string, std::string> NetSelect::default_route() {
  std::string gw, ifc;
  for (auto &l : split(h_.run({"route", "-n", "get", "-inet", "default"}, 5).out, '\n')) {
    auto w = split_ws(l);
    if (w.size() >= 2 && w[0] == "gateway:") gw = w[1];
    if (w.size() >= 2 && w[0] == "interface:") ifc = w[1];
  }
  return {gw, ifc};
}

void NetSelect::publish_route(const std::string &ifc) {
  std::string gw = candidate(ifc, "gateway");
  if (gw.empty()) return;
  auto cur = default_route();
  if (!cur.second.empty() && cur.first == gw && cur.second == ifc) return;
  if (!cur.second.empty() && !file_exists(p_.run + "/cand." + cur.second) && !file_exists(p_.run + "/pin")) {
    log_.line("default route via " + cur.second + " is not DHCP-managed; left alone");
    return;
  }
  bool ok;
  if (!cur.second.empty()) {
    ok = h_.run({"route", "-q", "change", "default", gw}, 5).ok();
    if (!ok) { h_.run({"route", "-q", "delete", "default"}, 5); ok = h_.run({"route", "-q", "add", "default", gw}, 5).ok(); }
  } else {
    ok = h_.run({"route", "-q", "add", "default", gw}, 5).ok();
  }
  log_.line(ok ? "default route via " + gw + " (" + ifc + ")" : "could not set the default route via " + gw + " (" + ifc + ")");
}

void NetSelect::write_resolv(const std::string &ifc) {
  Kv c(p_.run + "/cand." + ifc), pin(p_.run + "/pin");
  bool pinned_here = pin.get("primary") == ifc;  // the pin's servers belong to the pinned interface only
  std::string servers = pinned_here && !pin.get("dns").empty() ? join(split(pin.get("dns"), ','), " ") : "";
  std::string search = pinned_here && !pin.get("dns").empty() ? pin.get("domain") : c.get("search");
  if (servers.empty()) servers = c.get("dns_ok");
  if (servers.empty()) servers = c.get("dns");
  if (servers.empty()) return;
  if (pinned_here && !pin.get("dns").empty() && search.empty()) search = c.get("search");
  std::string body = "# Generated by daemonarchy-net for " + ifc + "\n";
  if (!search.empty()) body += "search " + search + "\n";
  for (auto &s : split_ws(servers)) body += "nameserver " + s + "\n";
  std::string tail;
  if (read_file(p_.resolv + ".tail", &tail)) body += tail;
  std::string target = resolve_link(p_.resolv), cur;
  if (read_file(target, &cur) && cur == body) return;
  if (write_atomic(target, body, 0644)) log_.line("resolv.conf: " + join(split_ws(servers), " ") + " (from " + ifc + ")");
  else log_.line("could not write " + target);
}

void NetSelect::do_elect() {
  if (DIR *d = opendir(p_.run.c_str())) {
    std::vector<std::string> down;
    while (dirent *e = readdir(d)) { std::string n = e->d_name; if (starts_with(n, "cand.") && valid_ifname(n.substr(5))) down.push_back(n.substr(5)); }
    closedir(d);
    for (auto &ifc : down) revive(ifc);
  }
  Kv pin(p_.run + "/pin");
  std::string pinned = pin.get("primary");
  std::string owner;
  { std::string t; if (read_file(p_.run + "/owner", &t)) owner = trim(t); }
  if (!pinned.empty()) {
    // The pin owner chose the route and DNS for this boot. A pinned interface that is not a DHCP candidate at all (a static address, an interface
    // adopted by hand) is left to whoever pinned it: nothing is touched here. A pinned DHCP candidate is the owner while it is usable; when its link or
    // lease goes away the pin yields and the ordinary election picks the next best.
    if (!file_exists(p_.run + "/cand." + pinned)) return;
    if (valid_candidate(pinned)) {
      if (owner != pinned) {
        write_atomic(p_.run + "/owner", pinned + "\n");
        log_.line("owner " + pinned + " (pinned) replaces " + (owner.empty() ? "none" : owner));
      }
      publish_route(pinned);
      write_resolv(pinned);
      return;
    }
    log_.line("pinned " + pinned + " is not usable now (" + candidate(pinned, "reason") + "); the election decides");
  }
  int owner_class = 0;
  if (!owner.empty() && valid_candidate(owner)) owner_class = atoi(candidate(owner, "class").c_str());
  else if (!owner.empty()) log_.line("owner " + owner + " is no longer usable (" + candidate(owner, "reason") + ")");
  std::string best;
  int best_class = 0;
  long best_seq = 0;
  std::vector<std::string> names;
  if (DIR *d = opendir(p_.run.c_str())) {
    while (dirent *e = readdir(d)) { std::string n = e->d_name; if (starts_with(n, "cand.")) names.push_back(n.substr(5)); }
    closedir(d);
  }
  std::sort(names.begin(), names.end());
  for (auto &ifc : names) {
    if (!valid_candidate(ifc)) continue;
    int cls = atoi(candidate(ifc, "class").c_str());
    long seq = atol(candidate(ifc, "seq").c_str());
    if (cls > best_class || (cls == best_class && seq < best_seq)) { best = ifc; best_class = cls; best_seq = seq; }
  }
  // The first owner keeps ownership unless a strictly better class exists.
  if (owner_class > 0 && best_class <= owner_class) best = owner;
  if (best.empty()) {
    auto cur = default_route();
    if (!cur.second.empty() && file_exists(p_.run + "/cand." + cur.second)) {
      h_.run({"route", "-q", "delete", "default"}, 5);
      log_.line("no usable interface: removed the default route via " + cur.second);
    }
    if (!owner.empty()) log_.line("no usable interface; offline until a link or lease returns");
    unlink((p_.run + "/owner").c_str());
    return;
  }
  if (best != owner) {
    write_atomic(p_.run + "/owner", best + "\n");
    log_.line("owner " + best + " (class " + candidate(best, "class") + ") replaces " + (owner.empty() ? "none" : owner));
    if (!file_exists(p_.run + "/first-usable")) {
      write_atomic(p_.run + "/first-usable", best + " at " + utc_stamp(h_.now()) + "\n");
      log_.line("first usable interface " + best);
    }
  }
  publish_route(best);
  write_resolv(best);
}

std::string NetSelect::owner() const {
  std::string t;
  return read_file(p_.run + "/owner", &t) ? trim(t) : "";
}

bool NetSelect::pin(const std::string &primary, const std::vector<std::string> &dns, const std::string &domain) {
  mkdirs(p_.run, 0755);
  Lock l(p_.run, c_.lock_timeout);
  if (!l.held()) return false;
  Kv pn(p_.run + "/pin");
  unlink((p_.run + "/pin").c_str());
  bool ok = pn.set("primary", primary) && pn.set("dns", join(dns, ",")) && pn.set("domain", domain);
  log_.line("pinned primary connection " + primary);
  return ok;
}

void NetSelect::unpin() {
  Lock l(p_.run, c_.lock_timeout);
  unlink((p_.run + "/pin").c_str());
}

std::string NetSelect::status() {
  std::string o = "owner: " + (owner().empty() ? std::string("none") : owner()) + "\n";
  Kv pin(p_.run + "/pin");
  if (!pin.get("primary").empty()) o += "pinned: " + pin.get("primary") + "\n";
  std::string fu;
  if (read_file(p_.run + "/first-usable", &fu)) o += "first usable: " + trim(fu) + "\n";
  std::vector<std::string> names;
  if (DIR *d = opendir(p_.run.c_str())) {
    while (dirent *e = readdir(d)) { std::string n = e->d_name; if (starts_with(n, "cand.")) names.push_back(n.substr(5)); }
    closedir(d);
  }
  std::sort(names.begin(), names.end());
  for (auto &n : names) {
    std::string line;
    for (auto &kv : Kv(p_.run + "/cand." + n).all()) line += kv.first + "=" + kv.second + " ";
    o += n + ": " + line + "\n";
  }
  std::string t2 = T2Link(h_, p_, log_).status();
  if (!starts_with(t2, "no Apple T2")) o += t2;
  o += "log: " + p_.log + "\n";
  return o;
}

}  // namespace dnet
