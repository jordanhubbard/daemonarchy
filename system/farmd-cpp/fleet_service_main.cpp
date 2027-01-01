// SPDX-License-Identifier: BSD-2-Clause
// farmd-fleet: the fleet web service (see fleet_service.hpp and docs/fleet-ui-and-metrics.md).
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "fleet_service.hpp"
#include "mdns.hpp"
#include "version.hpp"

using namespace farmd;

namespace {

volatile sig_atomic_t g_stop = 0;
void on_term(int) { g_stop = 1; }

const char* kUsage =
    "usage: farmd-fleet [--registry FILE] [--listen HOST:PORT] [--title TEXT]\n"
    "                   [--mdns [--name N] [--mdns-address IPV4]...] [--no-mesh]\n"
    "                   [--controls --controls-token-file FILE [--controls-lan]]   builds, logs, downloads, drain and cancel, for who has the token\n"
    "                                       (a loopback listener only, unless --controls-lan: plain HTTP shows the token to whoever reads the network)\n"
    "                   [--progress-dir DIR]...   where release drivers write their progress (default: the well-known directory)\n"
    "                   [--repo DIR [--farmctl PATH] [--farm-config FILE] [--build-dir DIR]]   components page: browse; build (with --controls)\n"
    "                   [--allow-publish | --publish-token-file FILE]   accept POST /v1/builds/NAME from build drivers\n"
    "                   [--poll SECONDS] [--resync SECONDS]\n"
    "Follows the fleet registry (default ~/.config/farmctl/fleet.json) and subscribes to every node's /v1/events stream.\n";

bool loopback_host(const std::string& listen) {
  std::string h = listen.substr(0, listen.rfind(':'));
  return h.rfind("127.", 0) == 0 || h == "localhost" || h == "[::1]" || h == "::1";
}

std::string read_secret(const std::string& path, std::string* err) {
  struct stat st;
  if (stat(path.c_str(), &st) != 0) { *err = "cannot read " + path; return ""; }
  if (st.st_mode & 077) { *err = path + " must not be readable by others (chmod 600)"; return ""; }
  std::ifstream f(path);
  std::string t;
  std::getline(f, t);
  while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
  if (t.empty()) *err = path + " is empty";
  return t;
}

}  // namespace

int main(int argc, char** argv) {
  FleetServiceOptions o;
  std::string controls_file, publish_file, name;
  bool mdns = false, controls_lan = false;
  std::vector<std::string> mdns_addresses;
  MdnsOptions mopt;
  const char* home = getenv("HOME");
  o.registry = std::string(home ? home : "") + "/.config/farmctl/fleet.json";
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto val = [&](std::string* v) { if (i + 1 >= argc) { fprintf(stderr, "farmd-fleet: %s needs a value\n%s", a.c_str(), kUsage); exit(2); } *v = argv[++i]; };
    std::string t;
    if (a == "--registry") val(&o.registry);
    else if (a == "--listen") val(&o.listen);
    else if (a == "--title") val(&o.title);
    else if (a == "--name") val(&name);
    else if (a == "--mdns") mdns = true;
    else if (a == "--mdns-address") { val(&t); mdns_addresses.push_back(t); }
    else if (a == "--mdns-group") val(&mopt.group);
    else if (a == "--mdns-port") { val(&t); mopt.port = atoi(t.c_str()); }
    else if (a == "--no-mesh") o.follow_mesh = false;
    else if (a == "--controls") o.controls = true;
    else if (a == "--controls-lan") controls_lan = true;
    else if (a == "--progress-dir") { val(&t); o.progress_dirs.push_back(t); }
    else if (a == "--repo") val(&o.builds.repo);
    else if (a == "--farmctl") val(&o.builds.farmctl);
    else if (a == "--farm-config") val(&o.builds.farm_config);
    else if (a == "--build-dir") val(&o.builds.dir);
    else if (a == "--controls-token-file") val(&controls_file);
    else if (a == "--allow-publish") o.allow_publish = true;
    else if (a == "--publish-token-file") val(&publish_file);
    else if (a == "--poll") { val(&t); o.poll_interval = std::max(1.0, atof(t.c_str())); }
    else if (a == "--resync") { val(&t); o.resync_interval = std::max(5.0, atof(t.c_str())); }
    else if (a == "--version") { printf("farmd-fleet %s\n", kVersion); return 0; }
    else if (a == "-h" || a == "--help") { fputs(kUsage, stdout); return 0; }
    else { fprintf(stderr, "farmd-fleet: unknown option %s\n%s", a.c_str(), kUsage); return 2; }
  }
  std::string err;
  if (o.builds.dir.empty()) { const char* h = getenv("HOME"); o.builds.dir = std::string(h && *h ? h : "/tmp") + "/.local/state/farmd-fleet/builds"; }
  if (o.controls) {   // controls need a token file; off this host they are asked for by name (--controls-lan)
    if (!loopback_host(o.listen) && !controls_lan) { fprintf(stderr, "farmd-fleet: --controls needs a loopback --listen, or --controls-lan to offer them on the network\n"); return 2; }
    if (controls_file.empty()) { fprintf(stderr, "farmd-fleet: --controls needs --controls-token-file FILE (mode 0600)\n"); return 2; }
    o.controls_token = read_secret(controls_file, &err);
    if (o.controls_token.empty()) { fprintf(stderr, "farmd-fleet: %s\n", err.c_str()); return 2; }
  }
  if (!publish_file.empty()) {
    o.publish_token = read_secret(publish_file, &err);
    if (o.publish_token.empty()) { fprintf(stderr, "farmd-fleet: %s\n", err.c_str()); return 2; }
    o.allow_publish = true;
  }
  signal(SIGPIPE, SIG_IGN);
  signal(SIGINT, on_term);
  signal(SIGTERM, on_term);
  FleetModel model;
  FleetService svc(o, &model);
  if (!svc.start(&err)) { fprintf(stderr, "farmd-fleet: %s\n", err.c_str()); return 1; }
  HttpServer srv([&svc](const Request& rq) { return svc.handle(rq); });
  if (!srv.listen_tcp(o.listen, &err)) { fprintf(stderr, "farmd-fleet: %s\n", err.c_str()); return 1; }
  srv.start();
  std::string host = o.listen.substr(0, o.listen.rfind(':'));
  if (host.empty() || host == "0.0.0.0") host = "127.0.0.1";
  printf("farmd-fleet %s at http://%s:%d/ (%zu nodes, %s%s)\n", kVersion, host.c_str(), srv.port(), model.names().size(), o.controls ? "controls on" : "read-only",
         o.allow_publish ? ", build publishing on" : "");
  fflush(stdout);
  MdnsAnnouncer ann;
  if (mdns) {
    MdnsService ms;
    ms.type = kMdnsFleetService;
    char hn[256] = "fleet";
    gethostname(hn, sizeof hn);
    std::string inst = name.empty() ? std::string(hn).substr(0, std::string(hn).find('.')) : name;
    for (auto& ch : inst) if (!isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_') ch = '-';
    ms.instance = inst; ms.host = inst + ".local"; ms.port = srv.port();
    ms.addresses = mdns_addresses.empty() ? mdns_local_addresses() : mdns_addresses;
    ms.txt = {{"path", "/"}, {"readonly", o.controls ? "0" : "1"}, {"title", o.title}, {"api", "events"}};
    if (ms.addresses.empty() || !ann.start(mopt, ms, &err)) fprintf(stderr, "farmd-fleet: warning: mDNS announce off: %s\n", ms.addresses.empty() ? "no IPv4 address" : err.c_str());
  }
  while (!g_stop) usleep(100000);
  ann.stop();
  svc.stop();
  srv.stop();
  return 0;
}
