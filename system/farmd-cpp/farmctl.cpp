// SPDX-License-Identifier: BSD-2-Clause
// farmctl: command line client for farmd (also installed as farmc). Minimal verb set: submit, wait, logs, cancel, status.
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <sstream>

#include "client.hpp"
#include "config_file.hpp"
#include "fleet.hpp"
#include "http.hpp"
#include "mdns.hpp"
#include "update.hpp"

using namespace farmd;

namespace {

enum Exit { kOk = 0, kError = 1, kUsage = 2, kBackPressure = 3, kUnreachable = 4, kNotFound = 5, kTaskFailed = 6 };

const char* kUsageText =
    "usage: farmctl [--endpoint URL] [--token-file FILE] [--ca-file FILE] [--client-cert FILE] [--client-key FILE] [--insecure] [--json] [--timeout S] COMMAND\n"
    "\n"
    "commands:\n"
    "  task submit KIND [ARG...]  (put -- before args that start with a dash)\n"
    "                         options: [--priority N] [--label K=V]... [--key IDEMPOTENCY_KEY] [--wait]\n"
    "  task get ID            show one task\n"
    "  task list [--state S] [--label K=V] [--limit N]\n"
    "  task wait ID           block until the task is finished\n"
    "  task logs ID [-f]      print the task log, -f follows until it finishes\n"
    "  task cancel ID         cancel a queued or running task\n"
    "  task rm ID             delete a finished task\n"
    "  status                 node status: utilization, backlog, running\n"
    "  capabilities           what the node can run\n"
    "  update status|check     self-update state of one node; check pulls from its configured update.url\n"
    "  update push BUNDLE --version V [--sig FILE]   push a bundle (made with `farmd bundle`); verified if the node is configured to\n"
    "  fleet update --bundle FILE --version V [--sig FILE]   push to every registry worker, one at a time, waiting for each to come back\n"
    "  fleet discover [--seconds S] [--json]   find farmd nodes that announce themselves over mDNS (--json prints a registry for --registry)\n"
    "  fleet monitor --farm-config FILE   open an ssh tunnel to each worker of a farm.py config, then serve the fleet page\n"
    "                         (unreachable workers are skipped with a warning; tunnels are closed on exit)\n"
    "  fleet status|serve     all workers of a registry: table, or a web page (serve --listen HOST:PORT [--controls])\n"
    "                         --discover adds the nodes found over mDNS (--seconds S, default 2) to, or stands in for, the registry\n"
    "                         registry: --registry FILE (JSON or Lua) or FARMD_REGISTRY or ~/.config/farmctl/fleet.json\n"
    "\n"
    "endpoint: http://HOST:PORT or unix:/PATH (env FARMD_ENDPOINT, default http://127.0.0.1:7391)\n"
    "tls:      https:// endpoints verify the server against --ca-file (FARMD_CA_FILE) or the system store; --client-cert and\n"
    "          --client-key (FARMD_CLIENT_CERT, FARMD_CLIENT_KEY) answer mutual TLS; --insecure (FARMD_TLS_INSECURE=1) skips verification\n"
    "token:    the file named by --token-file or FARMD_TOKEN_FILE; none for an open farm\n"
    "exit codes: 0 ok, 1 error, 2 usage, 3 back-pressure (429/503), 4 unreachable, 5 not found, 6 task did not succeed\n";

bool g_json = false;

std::string read_token(const std::string& path) {
  if (path.empty()) return "";
  std::ifstream f(path);
  std::string t;
  std::getline(f, t);
  while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
  return t;
}

int fail(const Reply& r) {
  if (r.unreachable()) {
    fprintf(stderr, "farmctl: unreachable: %s\n", r.transport_error.c_str());
    return kUnreachable;
  }
  std::string msg = r.body.get("message").str(r.raw.substr(0, 200));
  if (g_json) printf("%s\n", r.raw.c_str());
  fprintf(stderr, "farmctl: %d %s: %s\n", r.status, r.body.get("error").str("error").c_str(), msg.c_str());
  if (r.back_pressure()) {
    fprintf(stderr, "farmctl: retry after %ds, utilization %.2f\n", r.retry_after(), r.body.get("utilization").as_double());
    return kBackPressure;
  }
  return r.status == 404 ? kNotFound : kError;
}

void print_task(const Json& t) {
  if (g_json) { printf("%s\n", t.dump().c_str()); return; }
  printf("%s  %-9s  %s", t.get("id").str().c_str(), t.get("state").str().c_str(), t.get("kind").str().c_str());
  for (const auto& a : t.get("args").arr()) printf(" %s", a.str().c_str());
  if (!t.get("error").is_null()) printf("  (%s)", t.get("error").str().c_str());
  printf("\n");
}

int wait_task(const FarmClient& c, const std::string& id, int poll_ms, bool follow) {
  long long off = 0;
  for (;;) {
    Reply r = c.get(id);
    if (!r.ok()) return fail(r);
    if (follow) {
      Reply l = c.logs(id, off);
      if (l.ok() && !l.raw.empty()) { fwrite(l.raw.data(), 1, l.raw.size(), stdout); fflush(stdout); off += static_cast<long long>(l.raw.size()); }
    }
    std::string st = r.body.get("state").str();
    if (is_terminal_state(st)) {
      if (follow) {
        Reply l = c.logs(id, off);
        if (l.ok() && !l.raw.empty()) fwrite(l.raw.data(), 1, l.raw.size(), stdout);
      }
      print_task(r.body);
      return st == "succeeded" ? kOk : kTaskFailed;
    }
    usleep(poll_ms * 1000);
  }
}

std::string slurp_path(const std::string& p, bool* ok) {
  std::ifstream f(p, std::ios::binary);
  *ok = static_cast<bool>(f);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

Reply push_bundle(const FarmClient& c, const std::string& data, const std::string& version, const std::string& sig_b64) {
  std::map<std::string, std::string> h = {{"X-Farmd-Version", version}, {"Content-Type", "application/octet-stream"}};
  if (!sig_b64.empty()) h["X-Farmd-Signature"] = sig_b64;
  return c.call("POST", "/v1/update/push", data, h);
}

// Push to every worker in turn: wait for a draining node to install, then for it to answer again as VERSION. Stops at the first failure.
int fleet_update(const Fleet& fleet, const std::string& bundle_file, const std::string& version, const std::string& sig_file) {
  bool ok = false;
  std::string data = slurp_path(bundle_file, &ok);
  if (!ok || version.empty()) { fprintf(stderr, "farmctl: fleet update needs --bundle FILE and --version V\n"); return kUsage; }
  std::string sig;
  if (!sig_file.empty()) { std::string raw = slurp_path(sig_file, &ok); if (!ok) { fprintf(stderr, "farmctl: cannot read the signature file\n"); return kUsage; } sig = base64_encode(raw); }
  for (const auto& w : fleet.workers()) {
    std::string token;
    if (!w.token_file.empty()) token = read_token(w.token_file);
    FarmClient c(w.endpoint, token, 30);
    Reply caps = c.capabilities();
    if (!caps.ok()) { fprintf(stderr, "farmctl: %s: unreachable, stopping\n", w.name.c_str()); return kUnreachable; }
    std::string have = caps.body.get("farmd_version").str();
    try { if (!version_newer(version, have)) { printf("%-16s already %s\n", w.name.c_str(), have.c_str()); continue; } } catch (const UpdateError&) {}
    Reply r = push_bundle(c, data, version, sig);
    std::string res = r.body.get("result").str();
    if (!r.ok()) { fprintf(stderr, "farmctl: %s: push refused: %s\n", w.name.c_str(), r.body.get("error").str(r.body.get("message").str(res)).c_str()); return kError; }
    for (int i = 0; i < 600 && res == "draining"; i++) {   // up to ten minutes for running tasks to finish
      sleep(1);
      Reply s = c.call("GET", "/v1/update");
      res = s.body.get("last").get("result").str();
      if (!s.ok() && !s.unreachable()) break;
      if (s.unreachable()) { res = "installed; restarting"; break; }
    }
    if (res != "installed; restarting") { fprintf(stderr, "farmctl: %s: not installed: %s %s\n", w.name.c_str(), res.c_str(), r.body.get("error").str().c_str()); return kError; }
    bool back = false;
    for (int i = 0; i < 120 && !back; i++) {
      sleep(1);
      Reply cc = c.capabilities();
      back = cc.ok() && cc.body.get("farmd_version").str() == version;
    }
    if (!back) { fprintf(stderr, "farmctl: %s: did not come back as %s within two minutes\n", w.name.c_str(), version.c_str()); return kError; }
    printf("%-16s %s -> %s\n", w.name.c_str(), have.c_str(), version.c_str());
    fflush(stdout);
  }
  return kOk;
}

// `fleet monitor`: tunnels for every worker of a farm.py-style config ("ssh" argument array, optional "farmd" endpoint whose
// port is the local end), a fleet registry built in memory, and the fleet page. Only the tunnels this process started are
// stopped, by pid, on exit. The ssh arguments (jump host, port, key path) come from the config and are passed through
// unread; no secret is printed.
volatile sig_atomic_t g_stop = 0;
void on_term(int) { g_stop = 1; }

int fleet_monitor(const std::string& cfgpath, const std::string& listen, bool controls) {
  Json cfg;
  std::string err;
  if (!load_config_file(cfgpath, &cfg, &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return kUsage; }
  Fleet fleet;
  fleet.controls = controls;
  std::vector<pid_t> pids;
  int next_port = 17391;
  for (const auto& w : cfg.get("workers").arr()) {
    std::string name = w.get("name").str();
    std::vector<std::string> ssh;
    for (const auto& a : w.get("ssh").arr()) ssh.push_back(a.str());
    if (name.empty() || ssh.empty()) continue;
    int port = next_port++;
    std::string ep = w.get("farmd").str();
    size_t colon = ep.rfind(':');
    if (colon != std::string::npos && atoi(ep.c_str() + colon + 1) > 0) port = atoi(ep.c_str() + colon + 1);
    std::vector<std::string> av = {ssh[0], "-N", "-o", "ExitOnForwardFailure=yes", "-o", "BatchMode=yes", "-L", std::to_string(port) + ":127.0.0.1:7391"};
    av.insert(av.end(), ssh.begin() + 1, ssh.end());
    std::vector<char*> argv;
    for (auto& a : av) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
      int nul = open("/dev/null", O_RDWR);
      dup2(nul, 0); dup2(nul, 1); dup2(nul, 2);
      execvp(argv[0], argv.data());
      _exit(127);
    }
    if (pid < 0) { fprintf(stderr, "farmctl: warning: cannot start a tunnel for %s\n", name.c_str()); continue; }
    std::string url = "http://127.0.0.1:" + std::to_string(port);
    bool up = false;
    for (int i = 0; i < 40 && !up; i++) {
      int st;
      if (waitpid(pid, &st, WNOHANG) == pid) break;  // the tunnel exited: ssh failed
      Response r; std::string e;
      up = http_request(url, "GET", "/v1/health", {}, "", &r, &e, 2) && r.status == 200;
      if (!up) usleep(250000);
    }
    if (!up) {
      fprintf(stderr, "farmctl: warning: skipping %s: no farmd answered through its tunnel\n", name.c_str());
      kill(pid, SIGTERM);
      int st;
      waitpid(pid, &st, 0);
      continue;
    }
    pids.push_back(pid);
    fleet.add({name, url, ""});
  }
  if (fleet.workers().empty()) { fprintf(stderr, "farmctl: no worker is reachable\n"); return kUnreachable; }
  struct sigaction sa;
  sa.sa_handler = on_term; sigemptyset(&sa.sa_mask); sa.sa_flags = 0;
  sigaction(SIGINT, &sa, nullptr); sigaction(SIGTERM, &sa, nullptr);
  signal(SIGPIPE, SIG_IGN);
  HttpServer srv([&fleet](const Request& rq) { return fleet.handle(rq); });
  int rc = kOk;
  if (!srv.listen_tcp(listen, &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); rc = kError; }
  else {
    srv.start();
    printf("fleet page at http://127.0.0.1:%d/ (%zu workers, %s); Ctrl-C stops it and its tunnels\n", srv.port(), fleet.workers().size(), controls ? "controls on" : "read-only");
    fflush(stdout);
    while (!g_stop) usleep(100000);
    srv.stop();
  }
  for (pid_t p : pids) { kill(p, SIGTERM); int st; waitpid(p, &st, 0); }
  return rc;
}

}  // namespace

// Nodes that announce _farmd._tcp over mDNS, as registry entries.
static bool discover_workers(const MdnsOptions& mo, double secs, std::vector<WorkerEntry>* ws, Json* detail, std::string* err) {
  std::vector<MdnsFound> found = mdns_browse(mo, secs, err);
  if (!err->empty()) return false;
  *detail = Json::array();
  for (const auto& f : found) {
    std::string tls = f.txt.count("tls") ? f.txt.at("tls") : "0";
    WorkerEntry w;
    w.name = f.instance;
    w.endpoint = std::string(tls == "1" ? "https://" : "http://") + f.address + ":" + std::to_string(f.port);
    ws->push_back(w);
    Json d = Json::object();
    d["name"] = w.name; d["endpoint"] = w.endpoint; d["host"] = f.host;
    d["version"] = f.txt.count("version") ? f.txt.at("version") : "";
    detail->push(d);
  }
  return true;
}

int main(int argc, char** argv) {
  std::string endpoint = getenv("FARMD_ENDPOINT") ? getenv("FARMD_ENDPOINT") : "http://127.0.0.1:7391";
  std::string token_file = getenv("FARMD_TOKEN_FILE") ? getenv("FARMD_TOKEN_FILE") : "";
  int timeout = 30;
  std::vector<std::string> pos;
  // Options may appear anywhere; "--" ends them (so task arguments can start with a dash).
  std::string prio, key, state, label_filter, limit = "200";
  Json labels = Json::object();
  std::string registry = getenv("FARMD_REGISTRY") ? getenv("FARMD_REGISTRY") : "", listen = "127.0.0.1:8099";
  std::string farm_config, bundle_file, version_arg, sig_file;
  bool wait = false, follow = false, controls = false, discover = false;
  MdnsOptions mdns_opt;
  double discover_secs = 2;
  bool opts_done = false, tls_set = false;
  TlsClientOptions tlso = TlsClientOptions::from_env();
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto val = [&](std::string* out) {
      if (i + 1 >= argc) { fprintf(stderr, "farmctl: %s needs a value\n", a.c_str()); exit(kUsage); }
      *out = argv[++i];
    };
    if (!opts_done && a == "--") opts_done = true;
    else if (!opts_done && (a == "-h" || a == "--help")) { fputs(kUsageText, stdout); return kOk; }
    else if (!opts_done && a == "--json") g_json = true;
    else if (!opts_done && a == "--endpoint") val(&endpoint);
    else if (!opts_done && a == "--token-file") val(&token_file);
    else if (!opts_done && a == "--ca-file") { val(&tlso.ca_file); tls_set = true; }
    else if (!opts_done && a == "--client-cert") { val(&tlso.cert); tls_set = true; }
    else if (!opts_done && a == "--client-key") { val(&tlso.key); tls_set = true; }
    else if (!opts_done && a == "--insecure") { tlso.insecure = true; tls_set = true; }
    else if (!opts_done && a == "--timeout") { std::string t; val(&t); timeout = atoi(t.c_str()); }
    else if (!opts_done && a == "--registry") val(&registry);
    else if (!opts_done && a == "--bundle") val(&bundle_file);
    else if (!opts_done && a == "--version") val(&version_arg);
    else if (!opts_done && a == "--sig") val(&sig_file);
    else if (!opts_done && a == "--farm-config") val(&farm_config);
    else if (!opts_done && a == "--listen") val(&listen);
    else if (!opts_done && a == "--controls") controls = true;
    else if (!opts_done && a == "--discover") discover = true;
    else if (!opts_done && a == "--seconds") { std::string t; val(&t); discover_secs = atof(t.c_str()); }
    else if (!opts_done && a == "--mdns-group") val(&mdns_opt.group);
    else if (!opts_done && a == "--mdns-port") { std::string t; val(&t); mdns_opt.port = atoi(t.c_str()); }
    else if (!opts_done && a == "--priority") val(&prio);
    else if (!opts_done && a == "--key") val(&key);
    else if (!opts_done && a == "--state") val(&state);
    else if (!opts_done && a == "--limit") val(&limit);
    else if (!opts_done && a == "--label") {
      std::string kv;
      val(&kv);
      size_t eq = kv.find('=');
      if (eq == std::string::npos) { fprintf(stderr, "farmctl: --label wants K=V\n"); return kUsage; }
      labels[kv.substr(0, eq)] = kv.substr(eq + 1);
      label_filter = kv;
      for (auto& ch : label_filter) if (ch == '=') ch = ':';  // the API filter is K:V
    } else if (!opts_done && a == "--wait") wait = true;
    else if (!opts_done && a == "-f") follow = true;
    else pos.push_back(a);
  }
  if (tls_set) set_client_tls(tlso);
  if (pos.empty()) { fputs(kUsageText, stderr); return kUsage; }
  FarmClient c(endpoint, read_token(token_file), timeout);

  if (pos[0] == "status" && pos.size() == 1) {
    Reply r = c.status();
    if (!r.ok()) return fail(r);
    if (g_json) printf("%s\n", r.body.dump().c_str());
    else {
      printf("utilization %.2f  running %lld/%lld  backlog %lld/%lld  %s\n", r.body.get("utilization").get("max").as_double(), r.body.get("running").as_int(),
             r.body.get("max_running").as_int(), r.body.get("backlog").get("length").as_int(), r.body.get("backlog").get("max").as_int(),
             r.body.get("draining").as_bool() ? "DRAINING" : "accepting");
    }
    return kOk;
  }
  if (pos[0] == "capabilities" && pos.size() == 1) {
    Reply r = c.capabilities();
    if (!r.ok()) return fail(r);
    printf("%s\n", r.body.dump().c_str());
    return kOk;
  }
  if (pos[0] == "fleet" && pos.size() == 2 && pos[1] == "monitor") {
    if (farm_config.empty()) { fprintf(stderr, "farmctl: fleet monitor needs --farm-config FILE (the farm.py config)\n"); return kUsage; }
    return fleet_monitor(farm_config, listen, controls);
  }
  if (pos[0] == "fleet" && pos.size() == 2 && pos[1] == "discover") {
    std::vector<WorkerEntry> ws;
    Json detail;
    std::string derr;
    if (!discover_workers(mdns_opt, discover_secs, &ws, &detail, &derr)) { fprintf(stderr, "farmctl: %s\n", derr.c_str()); return kError; }
    if (g_json) { Json o = Json::object(); o["workers"] = detail; printf("%s\n", o.dump().c_str()); }
    else {
      for (const auto& d : detail.arr()) printf("%-16s %-28s %-10s %s\n", d.get("name").str().c_str(), d.get("endpoint").str().c_str(), d.get("version").str().c_str(), d.get("host").str().c_str());
      if (detail.arr().empty()) fprintf(stderr, "farmctl: no farmd nodes answered over mDNS in %g s\n", discover_secs);
    }
    return detail.arr().empty() ? kUnreachable : kOk;
  }
  if (pos[0] == "fleet") {
    if (registry.empty() && !discover) {
      const char* home = getenv("HOME");
      for (const char* f : {"/.config/farmctl/fleet.lua", "/.config/farmctl/fleet.json"}) {
        std::string p = std::string(home ? home : "") + f;
        if (access(p.c_str(), R_OK) == 0) { registry = p; break; }
      }
    }
    Fleet fleet;
    std::string ferr;
    if (pos.size() != 2 || (pos[1] != "status" && pos[1] != "serve" && pos[1] != "update")) { fputs(kUsageText, stderr); return kUsage; }
    if (!registry.empty() && !fleet.load(registry, &ferr)) { fprintf(stderr, "farmctl: registry: %s\n", ferr.c_str()); return kUsage; }
    if (registry.empty() && !discover) { fprintf(stderr, "farmctl: registry: none given (--registry FILE or --discover)\n"); return kUsage; }
    if (discover) {
      std::vector<WorkerEntry> ws;
      Json detail;
      std::string derr;
      if (!discover_workers(mdns_opt, discover_secs, &ws, &detail, &derr)) { fprintf(stderr, "farmctl: %s\n", derr.c_str()); return kError; }
      for (const auto& w : ws) {
        bool known = false;
        for (const auto& e : fleet.workers()) known = known || e.endpoint == w.endpoint || e.name == w.name;
        if (!known) fleet.add(w);
      }
    }
    fleet.controls = controls;
    if (pos[1] == "update") return fleet_update(fleet, bundle_file, version_arg, sig_file);
    if (pos[1] == "status") {
      Json snap = fleet.snapshot();
      if (g_json) printf("%s\n", snap.dump().c_str());
      else {
        int down = 0;
        for (const auto& w : snap.get("workers").arr()) {
          if (!w.get("reachable").as_bool()) { printf("%-16s UNREACHABLE  %s\n", w.get("name").str().c_str(), w.get("error").str().c_str()); down++; continue; }
          const Json& s = w.get("status");
          printf("%-16s util %.2f  running %lld/%lld  backlog %lld/%lld  %s\n", w.get("name").str().c_str(), s.get("utilization").get("max").as_double(), s.get("running").as_int(),
                 s.get("max_running").as_int(), s.get("backlog").get("length").as_int(), s.get("backlog").get("max").as_int(), s.get("draining").as_bool() ? "DRAINING" : "accepting");
        }
        return down ? kUnreachable : kOk;
      }
      for (const auto& w : snap.get("workers").arr()) if (!w.get("reachable").as_bool()) return kUnreachable;
      return kOk;
    }
    HttpServer srv([&fleet](const Request& rq) { return fleet.handle(rq); });
    if (!srv.listen_tcp(listen, &ferr)) { fprintf(stderr, "farmctl: %s\n", ferr.c_str()); return kError; }
    srv.start();
    printf("fleet page at http://127.0.0.1:%d/ (%s)\n", srv.port(), controls ? "controls on" : "read-only");
    fflush(stdout);
    signal(SIGPIPE, SIG_IGN);
    for (;;) pause();
  }
  if (pos[0] == "update" && pos.size() >= 2) {
    if (pos[1] == "status" || pos[1] == "check") {
      Reply r = pos[1] == "status" ? c.call("GET", "/v1/update") : c.call("POST", "/v1/update/check");
      if (!r.ok()) return fail(r);
      printf("%s\n", r.body.dump().c_str());
      return kOk;
    }
    if (pos[1] == "push" && pos.size() == 3) {
      bool ok = false;
      std::string data = slurp_path(pos[2], &ok), sig;
      if (!ok || version_arg.empty()) { fprintf(stderr, "farmctl: update push BUNDLE --version V [--sig FILE]\n"); return kUsage; }
      if (!sig_file.empty()) { std::string raw = slurp_path(sig_file, &ok); if (!ok) { fprintf(stderr, "farmctl: cannot read the signature file\n"); return kUsage; } sig = base64_encode(raw); }
      Reply r = push_bundle(c, data, version_arg, sig);
      if (r.unreachable()) return fail(r);
      printf("%s\n", r.body.dump().c_str());
      return r.ok() ? kOk : (r.back_pressure() ? kBackPressure : kError);
    }
    fputs(kUsageText, stderr);
    return kUsage;
  }
  if (pos[0] != "task" || pos.size() < 2) { fputs(kUsageText, stderr); return kUsage; }
  const std::string& verb = pos[1];

  if (verb == "submit") {
    if (pos.size() < 3) { fprintf(stderr, "farmctl: task submit needs a KIND\n"); return kUsage; }
    Json spec = Json::object();
    spec["kind"] = pos[2];
    Json args = Json::array();
    for (size_t i = 3; i < pos.size(); i++) args.push(pos[i]);
    spec["args"] = args;
    if (!prio.empty()) spec["priority"] = atoi(prio.c_str());
    if (!labels.obj().empty()) spec["labels"] = labels;
    Reply r = c.submit(spec, key);
    if (!r.ok()) return fail(r);
    if (wait) {
      if (!g_json) printf("%s\n", r.body.get("id").str().c_str());
      return wait_task(c, r.body.get("id").str(), 500, false);
    }
    if (g_json) printf("%s\n", r.body.dump().c_str());
    else printf("%s\n", r.body.get("id").str().c_str());
    return kOk;
  }
  if (verb == "list") {
    Reply r = c.list(state, label_filter, atoi(limit.c_str()));
    if (!r.ok()) return fail(r);
    if (g_json) printf("%s\n", r.body.dump().c_str());
    else for (const auto& t : r.body.get("tasks").arr()) print_task(t);
    return kOk;
  }
  if (pos.size() != 3) { fprintf(stderr, "farmctl: task %s needs exactly one ID\n", verb.c_str()); return kUsage; }
  const std::string& id = pos[2];
  if (verb == "get") {
    Reply r = c.get(id);
    if (!r.ok()) return fail(r);
    printf("%s\n", g_json ? r.body.dump().c_str() : r.body.dump().c_str());
    return kOk;
  }
  if (verb == "wait") return wait_task(c, id, 500, false);
  if (verb == "logs") {
    if (follow) return wait_task(c, id, 300, true) == kUnreachable ? kUnreachable : kOk;
    Reply r = c.logs(id);
    if (!r.ok()) return fail(r);
    fwrite(r.raw.data(), 1, r.raw.size(), stdout);
    return kOk;
  }
  if (verb == "cancel" || verb == "rm") {
    Reply r = verb == "cancel" ? c.cancel(id) : c.remove(id);
    if (!r.ok()) return fail(r);
    if (g_json) printf("%s\n", r.body.dump().c_str());
    else if (verb == "cancel") print_task(r.body);
    else printf("deleted %s\n", id.c_str());
    return kOk;
  }
  fprintf(stderr, "farmctl: unknown task verb '%s'\n", verb.c_str());
  return kUsage;
}
