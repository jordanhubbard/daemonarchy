// SPDX-License-Identifier: BSD-2-Clause
// farmctl: command line client for farmd (also installed as farmc). Minimal verb set: submit, wait, logs, cancel, status.
#include <poll.h>
#include <signal.h>
#include <termios.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <thread>
#include <vector>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <sstream>

#include "client.hpp"
#include "components.hpp"
#include "fleet_fetch.hpp"
#include "steps.hpp"
#include "job_client.hpp"
#include "config_file.hpp"
#include "cache_tools.hpp"
#include "fleet.hpp"
#include "farm_driver.hpp"
#include "fleet_ops.hpp"
#include "fleet_runner.hpp"
#include "fleet_job.hpp"
#include "http.hpp"
#include "mdns.hpp"
#include "release_build.hpp"
#include "safe_reboot.hpp"
#include "update.hpp"

using namespace farmd;

namespace {

enum Exit { kOk = 0, kError = 1, kUsage = 2, kBackPressure = 3, kUnreachable = 4, kNotFound = 5, kTaskFailed = 6, kDetached = 7, kInterrupted = 130 };

const char* kUsageText =
    "usage: farmctl [--endpoint URL] [--token-file FILE] [--ca-file FILE] [--client-cert FILE] [--client-key FILE] [--insecure] [--json] [--timeout S] COMMAND\n"
    "\n"
    "commands:\n"
    "  task submit KIND [ARG...]  (put -- before args that start with a dash)\n"
    "                         options: [--priority N] [--wall SECONDS] [--mem-mib N] [--cpus N] [--disk-mib N] [--cpu-seconds N] [--label K=V]... [--key IDEMPOTENCY_KEY] [--retries N] [--arch A] [--local] [--wait]\n"
    "  task run KIND [ARG...] submit and stream the output like a command run on this terminal (same options as submit)\n"
    "  task attach ID         replay the persisted log and follow it; works again after a detach, or from another terminal\n"
    "                         run/attach: Ctrl-C cancels the job, waits until farmd has settled it, exits 130; the detach key (default Ctrl-])\n"
    "                         or SIGHUP leaves the job running and exits 7; [--detach-key ^X|none] [--cancel-timeout S]\n"
    "  task get ID            show one task\n"
    "  task list [--state S] [--label K=V] [--limit N]\n"
    "  task wait ID           block until the task is finished\n"
    "  list PATTERN...|--all  the components that can be built and packaged (glob; --long adds the kind, --graph what each depends on, --json)\n"
      "  fetch [--config F] [--abi A] -o FILE.tar.gz //label   the built files of a component, from a worker that has the tree (farmctl fetch --help)\n"
    "  build [-v] [--farm] //label...  build components showing each package's steps (-v: all output; --json: one record per line)\n"
    "  task logs ID [-f|--all] print the last 1 MiB of the task log (says what it left out); --all the whole log; -f follows\n"
    "  task cancel ID         cancel a queued or running task\n"
    "  task rm ID             delete a finished task\n"
    "  status                 node status: utilization, backlog, running\n"
    "  capabilities           what the node can run\n"
    "  update status|check     self-update state of one node; check pulls from its configured update.url\n"
    "  update push BUNDLE --version V [--sig FILE] [--now]   push a bundle (made with `farmd bundle`); verified if the node is configured to;\n"
    "                         it installs when the node is idle, or with --now at once, the running tasks being re-adopted by the restart\n"
    "  fleet update --bundle FILE --version V [--sig FILE] [--now]   push to every registry worker, one at a time, waiting for each to come back;\n"
    "                         with --now no worker waits for its tasks: each restarts at once and must still be running as many as before\n"
    "  fleet join NAME ENDPOINT [--token-file F] [--registry FILE]   add a node to the JSON registry once it answers a status request\n"
    "  fleet leave NAME [--registry FILE]   remove it (a Lua registry is edited by hand)\n"
    "  fleet discover [--seconds S] [--json]   find farmd nodes that announce themselves over mDNS (--json prints a registry for --registry)\n"
    "  fleet monitor [--registry FILE] [--farm-config FILE]   serve the fleet page over the registry (default ~/.config/farmctl/fleet.json), re-read every poll round;\n"
    "                         the farm config adds its cache_url, notes and the workers the registry lacks (the registry wins for an endpoint)\n"
    "                         [--supervise] list every worker even if it is down (a service); [--tunnel-base PORT: ports of the ssh fallback for unbridged VMs] [--note NAME=TEXT]...\n"
    "                         serve and monitor: [--listen HOST:PORT] (0.0.0.0:8099 for the LAN) [--mdns [--name N]] announce _farmd-fleet._tcp\n"
    "                         [--progress-dir DIR]... [--progress-file FILE|RUNDIR]... where the build progress snapshots (or a release.err) are read\n"
    "                         [--cache-url URL]... show the shared Bazel cache (disk and S3-tier use) on the page; monitor reads the farm config's cache_url\n"
    "                         [--controls --controls-token-file FILE] drain/cancel buttons; only with a loopback --listen\n"
    "                         (unreachable workers are skipped with a warning; a loopback farmd URL plus ssh arguments is the tunnel fallback, closed on exit)\n"
    "  farm sync|targets|plan|run|stop COMMIT --config FARM.json   static partition of the monorepo targets over the workers of a farm config (farmctl farm --help)\n"
    "  fanout --config FARM.json --commit REF --targets FILE   1:n build of a target list: chunks placed by each worker's own room, retried elsewhere (farmctl fanout --help)\n"
    "  build world|ports|release [--manifest NAME|FILE]... [--commit REF] [--resume REPORT]   release builds of the manifests on the farm (farmctl build --help; aliases: world, ports, release)\n"
    "  scrape [--interval S] OUTDIR ENDPOINT... [-- CACHE-URL]   append every farmd's /v1/metrics (and the cache's) to per-source .prom files\n"
    "  srcsync publish|fetch|gc ...   source shards (docs/source-shards.md): publish a commit, assemble a tree from a manifest, drop old trees; see farmctl srcsync --help\n"
"  mesh members           the mesh as this node sees it: every peer, alive, suspect or dead, and how long since it changed\n"
    "  fleet deploy [--install-only] [--etc DIR] NODE MAXRUN BINDIR -- SSH-COMMAND...   install or refresh farmd on one worker over ssh as the\n"
    "                         ssh user, bound to 127.0.0.1:7391 (BINDIR holds farmd, farmctl, optionally VERSION); a running task survives\n"
    "  fleet tune [--max-running N | --per-cpu K] [--max-mem-mib N] [--metrics cpu,mem,disk,io] [--start-settle S] [--backlog-ratio R] [--mesh-src-dir DIR]\n"
    "                         [--no-restart] NODE -- SSH-COMMAND...   edit keys of a worker's farmd config in place and restart it\n"
    "  fleet rc-install [--etc DIR] -- SSH-COMMAND...   start farmd at boot through its rc.d script (sudo -n on the worker)\n"
    "  fleet service install FARMCTL [FARM-CONFIG] [--registry FILE] [--listen HOST:PORT] [--port-base N] [-- FARMCTL-ARGS...] | uninstall | status\n"
    "                         the fleet page as a persistent systemd user service on this host\n"
    "  fleet service install-events FARMD-FLEET [REGISTRY] [--listen HOST:PORT] [-- FARMD-FLEET-ARGS...]   the event-subscribing fleet service (registry default ~/.config/farmctl/fleet.json)\n"
    "  cache relay DEST_HOST:PORT [LISTEN_PORT] [LISTEN_HOST]   TCP relay so VMs reach the shared Bazel cache (default 127.0.0.1:9200)\n"
    "  cache serve DIR PORT [HOST] [--upstream URL]   throwaway unauthenticated HTTP Bazel cache (/ac/ and /cas/) for a trial; --upstream reads through to another cache with GET only\n"
    "  cache proxy UPSTREAM_URL PORT [HOST]   read-only (GET/HEAD) proxy of a cache: every write answers 405; /_stats shows counters\n"
    "  fleet runner COMMAND   runners as data: plan, add/list/show/update/remove/verify/repair static hosts, create/delete on-demand and cloud runners\n"
    "                         through provider specs, bootstrap, register, drain (farmctl fleet runner help; docs/fleet-runners.md)\n"
    "  drain | undrain        stop or resume accepting work on this node (running tasks finish)\n"
    "  safe-reboot [--check|--dry-run]   reboot this host only when no agent session or farm job would be killed (cron; see scripts/fleet/etc)\n"
    "  mesh members           the mesh as this node sees it: every peer, alive, suspect or dead, and how long since it changed\n"
    "  mesh jobs [--local]    the merged job ledger of the mesh (--local: this node only): job, state, owner, epoch, attempts\n"
    "  mesh job KEY           one job record: spec, owner, epoch, replicas, every attempt and why it moved\n"
    "  mesh submit [--key K] [--retries N] [--unreachable-after S] [--arch A] [--priority N] [--wall S] [--mem-mib N] [--cpus N] [--disk-mib N] [--cpu-seconds N] [--label K=V]... KIND [ARG...]\n"
    "                         submit a job to the mesh through this node: it owns it, replicates it, and another node takes it over if it dies\n"
    "  mesh cancel KEY        cancel a mesh job wherever it runs\n"
    "  fleet submit [--arch amd64|aarch64] [--exclude WORKER]... [--worker NAME] [--min-disk-gib N] KIND [ARG...]\n"
    "                         places the task on the least loaded registry worker (free slots, then cpu, then mem; skips draining, unreachable,\n"
    "                         full or low-disk workers, default under 20 GiB); prints the worker and the task id; --worker NAME overrides;\n"
    "                         --attach streams the output as task run does; fleet attach ID [--worker NAME] finds the worker that has the job\n"
    "                         also takes --priority, --label, --key and --wait as task submit does\n"
    "  fleet submit ... --retries N [--unreachable-after S] [--key JOB]   supervise the job: when its worker is lost (unreachable for S seconds, or\n"
    "                         restarted and the task gone) submit it again on an eligible worker as attempt N+1; cancelled and failed jobs are not retried\n"
    "  fleet job JOB          the attempts of a supervised job across the registry: worker, task, state, and why it moved\n"
    "  fleet status|serve     all workers of a registry: table, or a web page (serve --listen HOST:PORT [--controls])\n"
    "                         --discover adds the nodes found over mDNS (--seconds S, default 2) to, or stands in for, the registry\n"
    "                         registry: --registry FILE (JSON or Lua) or FARMD_REGISTRY or ~/.config/farmctl/fleet.json\n"
    "\n"
    "endpoint: http://HOST:PORT or unix:/PATH (env FARMD_ENDPOINT; default: this host's socket /var/run/farmd/farmd.sock or $FARMD_SOCKET when present, else http://127.0.0.1:7391)\n"
    "tls:      https:// endpoints verify the server against --ca-file (FARMD_CA_FILE) or the system store; --client-cert and\n"
    "          --client-key (FARMD_CLIENT_CERT, FARMD_CLIENT_KEY) answer mutual TLS; --insecure (FARMD_TLS_INSECURE=1) skips verification\n"
    "token:    the file named by --token-file or FARMD_TOKEN_FILE; none for an open farm\n"
    "exit codes: 0 ok, 1 error, 2 usage, 3 back-pressure (429/503), 4 unreachable, 5 not found, 6 task did not succeed, 7 detached, 130 cancelled by interrupt\n";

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
  if (t.has("log_age_s") && t.get("log_age_s").as_int() >= 60) printf("  [no output for %lld s]", static_cast<long long>(t.get("log_age_s").as_int()));
  printf("\n");
}

// stdout keeps the log's own bytes; what was left out is said on stderr, so it is never mistaken for the whole log.
void print_log(const std::string& text, long long skipped) {
  if (skipped > 0) fprintf(stderr, "farmctl: %lld bytes of earlier output not shown (--all prints the whole log)\n", skipped);
  fwrite(text.data(), 1, text.size(), stdout);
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


int attach_task_cli(const FarmClient& c, const std::string& id, const AttachOptions& o) { return attach_job(c, id, o, "farmctl", g_json); }

std::string slurp_path(const std::string& p, bool* ok) {
  std::ifstream f(p, std::ios::binary);
  *ok = static_cast<bool>(f);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

Reply push_bundle(const FarmClient& c, const std::string& data, const std::string& version, const std::string& sig_b64, bool now = false) {
  std::map<std::string, std::string> h = {{"X-Farmd-Version", version}, {"Content-Type", "application/octet-stream"}};
  if (now) h["X-Farmd-Apply"] = "now";
  if (!sig_b64.empty()) h["X-Farmd-Signature"] = sig_b64;
  return c.call("POST", "/v1/update/push", data, h);
}

// Push to every worker in turn: wait for a draining node to install, then for it to answer again as VERSION. Stops at the first failure.
int fleet_update(const Fleet& fleet, const std::string& bundle_file, const std::string& version, const std::string& sig_file, bool now) {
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
    long long before = 0;
    { Reply st = c.status(); if (st.ok()) before = st.body.get("running").as_int(); }
    Reply r = push_bundle(c, data, version, sig, now);
    std::string res = r.body.get("result").str();
    if (!r.ok()) { fprintf(stderr, "farmctl: %s: push refused: %s\n", w.name.c_str(), r.body.get("error").str(r.body.get("message").str(res)).c_str()); return kError; }
    for (int i = 0; i < 600 && res == "draining"; i++) {   // up to ten minutes for running tasks to finish
      sleep(1);
      Reply s = c.call("GET", "/v1/update");
      res = s.body.get("last").get("result").str();
      if (!s.ok() && !s.unreachable()) break;
      if (s.unreachable()) { res = "installed; restarting"; break; }
    }
    if (res.rfind("installed; restarting", 0) != 0) { fprintf(stderr, "farmctl: %s: not installed: %s %s\n", w.name.c_str(), res.c_str(), r.body.get("error").str().c_str()); return kError; }
    bool back = false;
    for (int i = 0; i < 120 && !back; i++) {
      sleep(1);
      Reply cc = c.capabilities();
      back = cc.ok() && cc.body.get("farmd_version").str() == version;
    }
    if (!back) { fprintf(stderr, "farmctl: %s: did not come back as %s within two minutes\n", w.name.c_str(), version.c_str()); return kError; }
    if (now) {   // the point of applying now: the work that was running is still running
      Reply st = c.status();
      long long after = st.ok() ? st.body.get("running").as_int() : -1;
      printf("%-16s now %s; running tasks before %lld, after %lld%s\n", w.name.c_str(), version.c_str(), before, after, after < before ? "  <-- LOST TASKS" : "");
      if (after < before) return kError;
    }
    printf("%-16s %s -> %s\n", w.name.c_str(), have.c_str(), version.c_str());
    fflush(stdout);
  }
  return kOk;
}

// `fleet monitor`: the fleet page over the farm's dynamic registry (--registry FILE, default ~/.config/farmctl/fleet.json), re-read on every poll
// round, so workers that join, leave or move appear and disappear without a restart. A farm config (--farm-config) adds what only it holds (cache_url,
// a note per worker) and the workers the registry does not list; for a worker in both, the registry's endpoint is the one used. The one fallback is a
// farm-config-only VM that is not bridged onto the LAN (a loopback "farmd" URL and an "ssh" argument array): the monitor keeps an ssh -L tunnel to its
// farmd up. Only the tunnels this process started are stopped, by pid, on exit. The ssh arguments are passed through unread; no secret is printed.
// The registry used when --registry is not given: ~/.config/farmctl/fleet.lua or fleet.json, when present.
std::string default_registry() {
  const char* home = getenv("HOME");
  for (const char* f : {"/.config/farmctl/fleet.lua", "/.config/farmctl/fleet.json"}) {
    std::string p = std::string(home ? home : "") + f;
    if (access(p.c_str(), R_OK) == 0) return p;
  }
  return "";
}

volatile sig_atomic_t g_stop = 0;
void on_term(int) { g_stop = 1; }

struct ServeOpts {
  std::string listen = "127.0.0.1:8099", token_file, name, title;
  bool controls = false, mdns = false;
  std::vector<std::string> mdns_addresses;
  MdnsOptions mdns_opt;
  std::map<std::string, std::string> notes;   // worker name -> note
  std::vector<std::string> progress_dirs, progress_files;   // build progress snapshots shown on the fleet page (default: the well-known directory)
  std::vector<std::string> caches;            // shared Bazel cache URLs shown on the fleet page (monitor: the farm config's cache_url)
  int tunnel_base = 0;                        // monitor: fallback tunnels use local ports from here by worker position (0: the loopback port of the config)
  bool supervise = false;                     // monitor: list every worker even when it does not answer yet; keep fallback tunnels up
};

bool loopback_host(const std::string& listen) {
  std::string h = listen.substr(0, listen.rfind(':'));
  return h.rfind("127.", 0) == 0 || h == "localhost" || h == "[::1]" || h == "::1";
}

// Controls are for the operator at this host only: a token file and a loopback listener, or they stay off.
bool check_controls(const ServeOpts& o, Fleet* fleet, std::string* err) {
  fleet->controls = o.controls;
  if (!o.controls) return true;
  if (!loopback_host(o.listen)) { *err = "--controls needs a loopback --listen (the LAN view is read-only)"; return false; }
  if (o.token_file.empty()) { *err = "--controls needs --controls-token-file FILE (mode 0600)"; return false; }
  struct stat st;
  if (stat(o.token_file.c_str(), &st) != 0) { *err = "cannot read " + o.token_file; return false; }
  if (st.st_mode & 077) { *err = o.token_file + " must not be readable by others (chmod 600)"; return false; }
  fleet->controls_token = read_token(o.token_file);
  if (fleet->controls_token.empty()) { *err = o.token_file + " is empty"; return false; }
  return true;
}

// Serves the fleet page until a signal; announces it over mDNS when asked. 0 when stopped by a signal.
int serve_fleet(Fleet& fleet, const ServeOpts& o, const char* tail) {
  std::string err;
  if (!o.title.empty()) fleet.title = o.title;
  if (!o.caches.empty()) fleet.caches = o.caches;
  fleet.progress_dirs = o.progress_dirs; fleet.progress_files = o.progress_files;
  HttpServer srv([&fleet](const Request& rq) { return fleet.handle(rq); });
  if (!srv.listen_tcp(o.listen, &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return kError; }
  srv.start();
  std::string host = o.listen.substr(0, o.listen.rfind(':'));
  if (host.empty() || host == "0.0.0.0") host = "127.0.0.1";
  printf("fleet page at http://%s:%d/ (%zu workers, %s)%s\n", host.c_str(), srv.port(), fleet.workers().size(), o.controls ? "controls on" : "read-only", tail);
  fflush(stdout);
  MdnsAnnouncer ann;
  if (o.mdns) {
    MdnsService svc;
    svc.type = kMdnsFleetService;
    char hn[256] = "fleet";
    gethostname(hn, sizeof hn);
    std::string inst = o.name.empty() ? std::string(hn).substr(0, std::string(hn).find('.')) : o.name;
    for (auto& ch : inst) if (!isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_') ch = '-';
    svc.instance = inst; svc.host = inst + ".local"; svc.port = srv.port();
    svc.addresses = o.mdns_addresses.empty() ? mdns_local_addresses() : o.mdns_addresses;
    svc.txt = {{"path", "/"}, {"readonly", o.controls ? "0" : "1"}, {"title", fleet.title}};
    if (svc.addresses.empty() || !ann.start(o.mdns_opt, svc, &err)) fprintf(stderr, "farmctl: warning: mDNS announce off: %s\n", svc.addresses.empty() ? "no IPv4 address" : err.c_str());
  }
  signal(SIGPIPE, SIG_IGN);
  while (!g_stop) usleep(100000);
  ann.stop();
  srv.stop();
  return kOk;
}

struct Tunnel {
  std::string name;
  std::vector<std::string> av;
  int port = 0;
  pid_t pid = 0;
  double retry_at = 0;
};

pid_t spawn_tunnel(const std::vector<std::string>& av) {
  std::vector<char*> argv;
  for (auto& a : av) argv.push_back(const_cast<char*>(a.c_str()));
  argv.push_back(nullptr);
  pid_t pid = fork();
  if (pid == 0) {
    int nul = open("/dev/null", O_RDWR);
    dup2(nul, 0); dup2(nul, 1); dup2(nul, 2);
    setsid();
    execvp(argv[0], argv.data());
    _exit(127);
  }
  return pid;
}

double mono_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

int fleet_monitor(const std::string& cfgpath, const std::string& registry, const ServeOpts& o) {
  Json cfg = Json::object();
  std::string err;
  if (!cfgpath.empty() && !load_config_file(cfgpath, &cfg, &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return kUsage; }
  Fleet fleet;
  if (!check_controls(o, &fleet, &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return kUsage; }
  std::vector<WorkerEntry> in_registry, base;   // base: the farm-config-only workers
  if (!registry.empty() && !read_registry(registry, &in_registry, &err)) { fprintf(stderr, "farmctl: registry: %s\n", err.c_str()); return kUsage; }
  if (fleet.caches.empty() && !cfg.get("cache_url").str().empty()) fleet.caches.push_back(cfg.get("cache_url").str());
  fleet.progress_dirs = o.progress_dirs; fleet.progress_files = o.progress_files;
  std::vector<Tunnel> tunnels;
  int idx = 0;
  for (const auto& w : cfg.get("workers").arr()) {
    std::string name = w.get("name").str();
    std::vector<std::string> ssh;
    for (const auto& a : w.get("ssh").arr()) ssh.push_back(a.str());
    std::string ep = w.get("farmd").str();
    std::string note = o.notes.count(name) ? o.notes.at(name) : w.get("farmd_note").str();
    int pos = idx++;
    if (name.empty()) continue;
    bool registered = false;
    for (const auto& r : in_registry) registered = registered || r.name == name;
    if (registered) continue;   // the registry is the authority for its workers: no tunnel, no probe
    Tunnel t;
    t.name = name;
    if (!ep.empty() && !loopback_host(ep.substr(ep.find("//") == std::string::npos ? 0 : ep.find("//") + 2))) {
      // direct: the worker's farmd is reachable on the LAN at its URL
      WorkerEntry we; we.name = name; we.endpoint = ep; we.note = note;
      if (!o.supervise) {
        Response r; std::string e;
        if (!http_request(ep, "GET", "/v1/health", {}, "", &r, &e, 3) || r.status != 200) {
          fprintf(stderr, "farmctl: warning: skipping %s: no farmd answered at %s\n", name.c_str(), ep.c_str());
          continue;
        }
      }
      base.push_back(we);
      continue;
    }
    if (ssh.empty()) {
      if (ep.empty()) continue;   // neither a URL nor a way in
      WorkerEntry we; we.name = name; we.endpoint = ep; we.note = note;   // a loopback farmd on this host, nothing to tunnel
      base.push_back(we);
      continue;
    }
    // fallback: a VM that is not bridged, reached through an ssh tunnel
    int port = (o.tunnel_base ? o.tunnel_base : 17391) + pos;
    size_t colon = ep.rfind(':');
    if (!o.tunnel_base && colon != std::string::npos && atoi(ep.c_str() + colon + 1) > 0) port = atoi(ep.c_str() + colon + 1);
    t.port = port;
    t.av = {ssh[0], "-N", "-o", "ExitOnForwardFailure=yes", "-o", "BatchMode=yes", "-o", "ServerAliveInterval=15", "-o", "ServerAliveCountMax=3", "-L", std::to_string(port) + ":127.0.0.1:7391"};
    t.av.insert(t.av.end(), ssh.begin() + 1, ssh.end());
    std::string url = "http://127.0.0.1:" + std::to_string(port);
    t.pid = spawn_tunnel(t.av);
    if (t.pid < 0) { fprintf(stderr, "farmctl: warning: cannot start a tunnel for %s\n", name.c_str()); if (!o.supervise) continue; t.pid = 0; }
    if (o.supervise) {   // every worker is listed; an unreachable one shows as such and its tunnel is retried
      WorkerEntry we; we.name = name; we.endpoint = url; we.note = note;
      base.push_back(we);
      tunnels.push_back(t);
      continue;
    }
    bool up = false;
    for (int i = 0; i < 40 && !up; i++) {
      int st;
      if (waitpid(t.pid, &st, WNOHANG) == t.pid) break;  // the tunnel exited: ssh failed
      Response r; std::string e;
      up = http_request(url, "GET", "/v1/health", {}, "", &r, &e, 2) && r.status == 200;
      if (!up) usleep(250000);
    }
    if (!up) {
      fprintf(stderr, "farmctl: warning: skipping %s: no farmd answered through its tunnel\n", name.c_str());
      kill(t.pid, SIGTERM);
      int st;
      waitpid(t.pid, &st, 0);
      continue;
    }
    tunnels.push_back(t);
    WorkerEntry we; we.name = name; we.endpoint = url; we.note = note;
    base.push_back(we);
  }
  fleet.set_source(registry_source(registry, base, o.notes));
  if (!fleet.source_error().empty()) { fprintf(stderr, "farmctl: registry: %s\n", fleet.source_error().c_str()); return kUsage; }
  if (fleet.workers().empty()) { fprintf(stderr, "farmctl: no worker is reachable\n"); return kUnreachable; }
  struct sigaction sa;
  sa.sa_handler = on_term; sigemptyset(&sa.sa_mask); sa.sa_flags = 0;
  sigaction(SIGINT, &sa, nullptr); sigaction(SIGTERM, &sa, nullptr);
  // the supervisor: a tunnel that died is started again after a pause (the farm host or the jump host may be down for a while)
  std::atomic<bool> sup_stop{false};
  std::thread sup([&] {
    while (!sup_stop) {
      usleep(500000);
      if (!o.supervise) continue;
      for (auto& t : tunnels) {
        int st;
        if (t.pid > 0 && waitpid(t.pid, &st, WNOHANG) == t.pid) { t.pid = 0; t.retry_at = mono_now() + 10; }
        if (t.pid <= 0 && mono_now() >= t.retry_at) { t.pid = spawn_tunnel(t.av); if (t.pid < 0) { t.pid = 0; t.retry_at = mono_now() + 10; } }
      }
    }
  });
  int rc = serve_fleet(fleet, o, "; Ctrl-C stops it and its tunnels");
  sup_stop = true;
  sup.join();
  for (auto& t : tunnels) if (t.pid > 0) { kill(t.pid, SIGTERM); int st; waitpid(t.pid, &st, 0); }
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
  // The build farm drivers (farm_driver.cpp, fanout.cpp, scrape.cpp) take their own options: they are handed the rest of the command line.
  if (argc >= 2 && !strcmp(argv[1], "srcsync")) return srcsync_main(std::vector<std::string>(argv + 2, argv + argc));
  if (argc >= 2 && (!strcmp(argv[1], "farm") || !strcmp(argv[1], "fanout") || !strcmp(argv[1], "scrape")))
    return farm_driver_main(argv[1], std::vector<std::string>(argv + 2, argv + argc));
  // The release engineer's builds (release_build.cpp): `farmctl build world|ports|release`, and `farmctl world|ports|release`.
  // `farmctl list PATTERN...|--all`: the components that can be built and packaged (components.cpp). `--json` may come before or after the verb.
  {
    int at = argc >= 2 && !strcmp(argv[1], "--json") ? 2 : 1;
    if (argc > at && !strcmp(argv[at], "list")) return farmd::components::list_command(std::vector<std::string>(argv + at + 1, argv + argc), at == 2);
  }
  if (argc >= 2 && !strcmp(argv[1], "fetch")) return farmd::fetch::command(std::vector<std::string>(argv + 2, argv + argc));
  // `farmctl build [-v] [--json] //label...`: a component, with its steps shown. On this host with Bazel (steps.cpp; other arguments go to Bazel), or,
  // with --farm (or --config FILE), on the farm, where the other arguments are those of `farmctl build release`.
  {
    int at = argc >= 2 && !strcmp(argv[1], "--json") ? 2 : 1;
    if (argc > at + 1 && !strcmp(argv[at], "build")) {
      std::vector<std::string> labels, rest;
      bool verbose = false, json = at == 2, farm = false;
      for (int i = at + 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "-v" || a == "--verbose") verbose = true;
        else if (a == "--json") json = true;
        else if (a == "--farm") farm = true;
        else if (a == "--select" && i + 1 < argc) {   // an expression of the predicate language, as `farmctl list` takes it
          Json j;
          std::string err;
          std::set<std::string> found;
          std::vector<std::string> notes;
          const std::string e = argv[++i];
          if (!farmd::query::check(e, &err) || !farmd::components::index(".", &j, &err)) { fprintf(stderr, "farmctl: build: %s\n", err.c_str()); return 2; }
          const farmd::query::Index x = farmd::query::index_of(j);
          if (!farmd::query::select(x, e, farmd::components::evidence(x.commit), &found, &notes, &err)) { fprintf(stderr, "farmctl: build: %s\n", err.c_str()); return 1; }
          for (const auto& n : notes) fprintf(stderr, "farmctl: build: built evidence, %s\n", n.c_str());
          fprintf(stderr, "farmctl: build: %zu components selected\n", found.size());
          if (found.empty()) return 5;
          labels.insert(labels.end(), found.begin(), found.end());
        }
        else if (a.rfind("//", 0) == 0 || a.rfind("@", 0) == 0) labels.push_back(a);
        else { farm = farm || a == "--config"; rest.push_back(a); }
      }
      const std::string first = argv[at + 1];
      if (!labels.empty() && first != "world" && first != "ports" && first != "release" && first != "everything-manifest") {
        if (!farm) return farmd::steps::local_build(labels, rest, verbose, json);
        const char* tmp = getenv("TMPDIR");
        std::string path = std::string(tmp && *tmp ? tmp : "/tmp") + "/farmctl-targets.XXXXXX";
        int fd = mkstemp(&path[0]);
        if (fd < 0) { perror("farmctl: mkstemp"); return 1; }
        std::string body;
        for (const auto& l : labels) body += l + "\n";
        const bool written = write(fd, body.data(), body.size()) == static_cast<ssize_t>(body.size());
        close(fd);
        if (!written) { perror("farmctl: writing the targets"); unlink(path.c_str()); return 1; }
        std::vector<std::string> args = {"--targets", path, "--manifest", "base", "--no-gc",
                                         "--component", labels[0] + (labels.size() > 1 ? " +" + std::to_string(labels.size() - 1) : "")};
        // A component is sent as it is, without reading the graph. A manifest node is a whole release: its closure is built leaves first over the farm.
        if (std::none_of(labels.begin(), labels.end(), [](const std::string& l) { return l.rfind(farmd::drv::release::kManifestNodePrefix, 0) == 0; })) args.push_back("--no-graph");
        args.insert(args.end(), rest.begin(), rest.end());
        if (verbose) args.push_back("--verbose");
        if (json) args.push_back("--json-events");
        const int rc = farmd::drv::release::entry("release", args);
        unlink(path.c_str());
        return rc;
      }
    }
  }
  if (argc >= 3 && !strcmp(argv[1], "build"))
    return farmd::drv::release::entry(argv[2], std::vector<std::string>(argv + 3, argv + argc));
  if (argc >= 2 && (!strcmp(argv[1], "world") || !strcmp(argv[1], "ports") || !strcmp(argv[1], "release")))
    return farmd::drv::release::entry(argv[1], std::vector<std::string>(argv + 2, argv + argc));
  if (argc == 2 && !strcmp(argv[1], "build")) return farmd::drv::release::entry("--help", {});
  if (argc >= 3 && !strcmp(argv[1], "fleet") && !strcmp(argv[2], "runner")) return runner_main(std::vector<std::string>(argv + 3, argv + argc));
  // Every host runs a farm of one on a local unix socket: with no endpoint given, use that socket when it exists.
  std::string endpoint = default_local_endpoint();
  std::string token_file = getenv("FARMD_TOKEN_FILE") ? getenv("FARMD_TOKEN_FILE") : "";
  int timeout = 30;
  std::vector<std::string> pos;
  // Options may appear anywhere; "--" ends them (so task arguments can start with a dash).
  std::string prio, key, state, label_filter, limit = "200"; std::string wall;
  std::string mem_mib, cpus_arg, disk_mib, cpu_secs;   // resource limits of a submitted task or job (the node's defaults and maxima apply to what is not given)
  Json labels = Json::object();
  // The priority, resource limits and labels given on the command line, put into a task or job spec.
  auto apply_spec_options = [&](Json& spec) {
    if (!prio.empty()) spec["priority"] = atoi(prio.c_str());
    Json rs = Json::object();
    if (!wall.empty()) rs["wall_seconds"] = atoll(wall.c_str());
    if (!mem_mib.empty()) rs["mem_bytes"] = atoll(mem_mib.c_str()) * 1048576LL;
    if (!disk_mib.empty()) rs["disk_bytes"] = atoll(disk_mib.c_str()) * 1048576LL;
    if (!cpus_arg.empty()) rs["cpus"] = atoll(cpus_arg.c_str());
    if (!cpu_secs.empty()) rs["cpu_seconds"] = atoll(cpu_secs.c_str());
    if (!rs.obj().empty()) spec["resources"] = rs;
    if (!labels.obj().empty()) spec["labels"] = labels;
  };
  std::string registry = getenv("FARMD_REGISTRY") ? getenv("FARMD_REGISTRY") : "", listen = "127.0.0.1:8099";
  std::string farm_config, bundle_file, version_arg, sig_file;
  bool all_logs = false, wait = false, follow = false, controls = false, discover = false;
  MdnsOptions mdns_opt;
  double discover_secs = 2;
  ServeOpts so;
  bool opts_done = false, tls_set = false, listen_given = false;
  size_t dashdash = std::string::npos;   // pos.size() where "--" was: what follows is an ssh invocation or passed-through arguments
  DeployOptions dep;
  TuneOptions tune;
  std::string port_base;
  TlsClientOptions tlso = TlsClientOptions::from_env();
  PlaceOptions place;
  AttachOptions ao;
  bool attach = false, local_only = false, apply_now = false;
  std::string pin_worker;
  int retries = -1;
  double unreachable_after = 30;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto val = [&](std::string* out) {
      if (i + 1 >= argc) { fprintf(stderr, "farmctl: %s needs a value\n", a.c_str()); exit(kUsage); }
      *out = argv[++i];
    };
    if (!opts_done && a == "--") { opts_done = true; dashdash = pos.size(); }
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
    else if (!opts_done && a == "--attach") attach = true;
    else if (!opts_done && a == "--detach-key") { std::string t; val(&t); if (!parse_detach_key(t, &ao.detach_key)) { fprintf(stderr, "farmctl: --detach-key wants ^X, ctrl-X, one character or none\n"); return kUsage; } }
    else if (!opts_done && a == "--cancel-timeout") { std::string t; val(&t); ao.cancel_timeout = atof(t.c_str()); }
    else if (!opts_done && a == "--arch") val(&place.arch);
    else if (!opts_done && a == "--exclude") { std::string t; val(&t); place.exclude.push_back(t); }
    else if (!opts_done && a == "--worker") val(&pin_worker);
    else if (!opts_done && a == "--min-disk-gib") { std::string t; val(&t); place.min_disk_free = static_cast<long long>(atof(t.c_str()) * (1LL << 30)); }
    else if (!opts_done && a == "--bundle") val(&bundle_file);
    else if (!opts_done && a == "--version") val(&version_arg);
    else if (!opts_done && a == "--sig") val(&sig_file);
    else if (!opts_done && a == "--farm-config") val(&farm_config);
    else if (!opts_done && a == "--cache-url") { std::string u; val(&u); so.caches.push_back(u); }
    else if (!opts_done && a == "--progress-dir") { std::string d; val(&d); so.progress_dirs.push_back(d); }
    else if (!opts_done && a == "--progress-file") { std::string d; val(&d); so.progress_files.push_back(d); }
    else if (!opts_done && a == "--listen") { val(&listen); listen_given = true; }
    else if (!opts_done && a == "--install-only") dep.install_only = true;
    else if (!opts_done && a == "--no-restart") tune.no_restart = true;
    else if (!opts_done && a == "--etc") val(&dep.etc_dir);
    else if (!opts_done && a == "--port-base") val(&port_base);
    else if (!opts_done && a == "--max-running") { std::string t; val(&t); tune.max_running = atoll(t.c_str()); }
    else if (!opts_done && a == "--max-mem-mib") { std::string t; val(&t); tune.max_mem_mib = atoll(t.c_str()); }
    else if (!opts_done && a == "--per-cpu") { std::string t; val(&t); tune.per_cpu = atof(t.c_str()); }
    else if (!opts_done && a == "--metrics") val(&tune.metrics);
    else if (!opts_done && a == "--start-settle") { std::string t; val(&t); tune.start_settle = atof(t.c_str()); tune.have_start_settle = true; }
    else if (!opts_done && a == "--backlog-ratio") { std::string t; val(&t); tune.backlog_ratio = atof(t.c_str()); tune.have_backlog_ratio = true; }
    else if (!opts_done && a == "--mesh-src-dir") val(&tune.mesh_src_dir);
    else if (!opts_done && a == "--controls") controls = true;
    else if (!opts_done && a == "--retries") { std::string t; val(&t); retries = atoi(t.c_str()); }
    else if (!opts_done && a == "--unreachable-after") { std::string t; val(&t); unreachable_after = atof(t.c_str()); }
    else if (!opts_done && a == "--discover") discover = true;
    else if (!opts_done && a == "--local") local_only = true;
    else if (!opts_done && a == "--now") apply_now = true;
    else if (!opts_done && a == "--controls-token-file") val(&so.token_file);
    else if (!opts_done && a == "--mdns") so.mdns = true;
    else if (!opts_done && a == "--name") val(&so.name);
    else if (!opts_done && a == "--title") val(&so.title);
    else if (!opts_done && a == "--mdns-address") { std::string t; val(&t); so.mdns_addresses.push_back(t); }
    else if (!opts_done && a == "--tunnel-base") { std::string t; val(&t); so.tunnel_base = atoi(t.c_str()); }
    else if (!opts_done && a == "--supervise") so.supervise = true;
    else if (!opts_done && a == "--note") {
      std::string kv;
      val(&kv);
      size_t eq = kv.find('=');
      if (eq == std::string::npos) { fprintf(stderr, "farmctl: --note wants NAME=TEXT\n"); return kUsage; }
      so.notes[kv.substr(0, eq)] = kv.substr(eq + 1);
    }
    else if (!opts_done && a == "--seconds") { std::string t; val(&t); discover_secs = atof(t.c_str()); }
    else if (!opts_done && a == "--mdns-group") val(&mdns_opt.group);
    else if (!opts_done && a == "--mdns-port") { std::string t; val(&t); mdns_opt.port = atoi(t.c_str()); }
    else if (!opts_done && a == "--priority") val(&prio);
    else if (!opts_done && a == "--wall") val(&wall);   // seconds this task may run (up to the node's maximum)
    else if (!opts_done && a == "--mem-mib") val(&mem_mib);
    else if (!opts_done && a == "--cpus") val(&cpus_arg);
    else if (!opts_done && a == "--disk-mib") val(&disk_mib);
    else if (!opts_done && a == "--cpu-seconds") val(&cpu_secs);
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
    else if (!opts_done && a == "--all") all_logs = true;
    else pos.push_back(a);
  }
  if (tls_set) set_client_tls(tlso);
  if (pos.empty()) { fputs(kUsageText, stderr); return kUsage; }

  // Operating the farm from here: nothing below talks to a farmd of this host; ssh is run by fork/exec with an argument vector.
  {
    auto emit = [](const std::string& out, const std::string& err) { fputs(out.c_str(), stdout); fputs(err.c_str(), stderr); fflush(stdout); };
    auto ssh_of = [&](std::vector<std::string>* ssh) {
      if (dashdash == std::string::npos || dashdash >= pos.size()) { fprintf(stderr, "farmctl: an ssh invocation is needed after --, for example: -- ssh -o BatchMode=yes HOST\n"); return false; }
      ssh->assign(pos.begin() + static_cast<long>(dashdash), pos.end());
      return true;
    };
    size_t head = std::min(dashdash, pos.size());   // the words before "--"
    std::string out, err;
    int rc = -1;
    if (pos[0] == "fleet" && pos.size() >= 2 && pos[1] == "deploy") {
      std::vector<std::string> ssh;
      if (head != 5 || !ssh_of(&ssh)) { if (head != 5) fprintf(stderr, "usage: farmctl fleet deploy [--install-only] [--etc DIR] NODE MAXRUN BINDIR -- SSH-COMMAND...\n"); return kUsage; }
      dep.node = pos[2]; dep.maxrun = atoll(pos[3].c_str()); dep.bindir = pos[4];
      rc = fleet_deploy(dep, ssh, &out, &err);
    } else if (pos[0] == "fleet" && pos.size() >= 2 && pos[1] == "tune") {
      std::vector<std::string> ssh;
      if (head != 3 || !ssh_of(&ssh)) { if (head != 3) fprintf(stderr, "usage: farmctl fleet tune [options] NODE -- SSH-COMMAND...\n"); return kUsage; }
      tune.node = pos[2];
      rc = fleet_tune(tune, ssh, &out, &err);
    } else if (pos[0] == "fleet" && pos.size() >= 2 && pos[1] == "rc-install") {
      std::vector<std::string> ssh;
      if (head != 2 || !ssh_of(&ssh)) return kUsage;
      rc = fleet_rc_install(dep.etc_dir, ssh, &out, &err);
    } else if (pos[0] == "fleet" && pos.size() >= 3 && pos[1] == "service") {
      ServiceOptions so2;
      so2.command = pos[2];
      if (head > 3) so2.farmctl = pos[3];
      if (head > 4) so2.config = pos[4];
      so2.registry = registry;
      if (listen_given) so2.listen = listen;
      if (!port_base.empty()) so2.port_base = port_base;
      if (dashdash != std::string::npos) so2.extra.assign(pos.begin() + static_cast<long>(dashdash), pos.end());
      rc = fleet_service(so2, &out, &err);
    } else if (pos[0] == "cache" && pos.size() >= 2) {
      return cache_main(pos[1], std::vector<std::string>(pos.begin() + 2, pos.end()));
    } else if (pos[0] == "safe-reboot") {
      return safe_reboot_main(std::vector<std::string>(pos.begin() + 1, pos.end()));
    }
    if (rc >= 0) { emit(out, err); return rc; }
  }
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
  if ((pos[0] == "drain" || pos[0] == "undrain") && pos.size() == 1) {
    Reply r = c.call("POST", "/v1/" + pos[0]);
    if (!r.ok()) return fail(r);
    printf("%s\n", r.body.dump().c_str());
    return kOk;
  }
  if (pos[0] == "capabilities" && pos.size() == 1) {
    Reply r = c.capabilities();
    if (!r.ok()) return fail(r);
    printf("%s\n", r.body.dump().c_str());
    return kOk;
  }
  if (pos[0] == "fleet" && pos.size() == 2 && pos[1] == "monitor") {
    if (registry.empty()) registry = default_registry();
    if (farm_config.empty() && registry.empty() && access("fleet/farm.local.json", R_OK) == 0) farm_config = "fleet/farm.local.json";   // the untracked per-operator file
    if (farm_config.empty() && registry.empty()) { fprintf(stderr, "farmctl: fleet monitor needs --registry FILE or --farm-config FILE (see farmctl fleet join, or copy fleet/farm.example.json to fleet/farm.local.json)\n"); return kUsage; }
    so.listen = listen; so.controls = controls; so.mdns_opt = mdns_opt;
    return fleet_monitor(farm_config, registry, so);
  }
  if (pos[0] == "fleet" && pos.size() >= 2 && (pos[1] == "join" || pos[1] == "leave")) {
    // Edit the JSON registry: a worker is one entry {name, endpoint, token_file}; the token itself is never written.
    bool join = pos[1] == "join";
    if (pos.size() != (join ? 4u : 3u)) { fprintf(stderr, "usage: farmctl fleet join NAME ENDPOINT [--token-file F] [--registry FILE]\n       farmctl fleet leave NAME [--registry FILE]\n"); return kUsage; }
    std::string path = registry;
    if (path.empty()) { const char* h = getenv("HOME"); path = std::string(h ? h : "") + "/.config/farmctl/fleet.json"; }
    if (path.size() > 4 && path.compare(path.size() - 4, 4, ".lua") == 0) { fprintf(stderr, "farmctl: %s is a Lua registry: edit it by hand (join and leave write JSON)\n", path.c_str()); return kUsage; }
    const std::string& name = pos[2];
    if (name.empty() || name.size() > 64 || name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") != std::string::npos) { fprintf(stderr, "farmctl: bad worker name\n"); return kUsage; }
    Json reg = Json::object(), list = Json::array();
    { std::ifstream in(path); if (in) { std::stringstream ss; ss << in.rdbuf(); std::string perr; if (!Json::parse(ss.str(), &reg, &perr) || !reg.is_object()) { fprintf(stderr, "farmctl: %s: not a JSON registry\n", path.c_str()); return kUsage; } } }
    bool found = false, any_token = false;
    Json old = reg.get("workers");
    for (const auto& w : old.arr()) {
      if (w.get("name").str() == name) {
        found = true;
        if (join && w.get("endpoint").str() != pos[3]) { fprintf(stderr, "farmctl: %s is already in the registry with another endpoint (leave it first)\n", name.c_str()); return kUsage; }
      }
      if (!(w.get("name").str() == name && !join)) { list.push(w); if (!w.get("token_file").str().empty()) any_token = true; }
    }
    if (!join) {
      if (!found) { fprintf(stderr, "farmctl: no worker named %s in %s\n", name.c_str(), path.c_str()); return kNotFound; }
    } else if (found) {
      printf("%s is already in %s\n", name.c_str(), path.c_str());
      return kOk;
    } else {
      FarmClient wc(pos[3], token_file.empty() ? "" : read_token(token_file), timeout);
      Reply r = wc.status();
      if (!r.ok()) { fprintf(stderr, "farmctl: %s did not answer a status request (%d): not joined\n", pos[3].c_str(), r.status); return r.status == 0 ? kUnreachable : kError; }
      Json e = Json::object();
      e["name"] = name; e["endpoint"] = pos[3];
      if (!token_file.empty()) { e["token_file"] = token_file; any_token = true; }
      list.push(e);
    }
    (void)any_token;                                         // the file is always 0600: it names token files and endpoints of the LAN
    reg["workers"] = list;
    size_t sl = path.rfind('/');
    if (sl != std::string::npos && sl > 0) { std::string dir = path.substr(0, sl); for (size_t p = 1; (p = dir.find('/', p)) != std::string::npos; p++) mkdir(dir.substr(0, p).c_str(), 0700); mkdir(dir.c_str(), 0700); }
    std::string tmp = path + ".tmp." + std::to_string(getpid());
    { int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600); std::string body = reg.dump() + "\n";
      if (fd < 0 || write(fd, body.data(), body.size()) != static_cast<ssize_t>(body.size())) { if (fd >= 0) close(fd); unlink(tmp.c_str()); fprintf(stderr, "farmctl: cannot write %s\n", path.c_str()); return kError; }
      close(fd); }
    if (rename(tmp.c_str(), path.c_str()) != 0) { unlink(tmp.c_str()); fprintf(stderr, "farmctl: cannot replace %s\n", path.c_str()); return kError; }
    printf("%s %s %s (%zu worker%s)\n", join ? "joined" : "left", name.c_str(), path.c_str(), list.arr().size(), list.arr().size() == 1 ? "" : "s");
    return kOk;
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
    if (registry.empty() && !discover) registry = default_registry();
    Fleet fleet;
    std::string ferr;
    if (pos.size() == 3 && pos[1] == "attach") {
      if (!registry.empty() && !fleet.load(registry, &ferr)) { fprintf(stderr, "farmctl: registry: %s\n", ferr.c_str()); return kUsage; }
      if (registry.empty()) { fprintf(stderr, "farmctl: registry: none given (--registry FILE)\n"); return kUsage; }
      for (const auto& w : fleet.workers()) {
        if (!pin_worker.empty() && w.name != pin_worker) continue;
        FarmClient wc(w.endpoint, w.token_file.empty() ? "" : read_token(w.token_file), timeout);
        Reply g = wc.get(pos[2]);
        if (!g.ok()) continue;                 // not this worker (404) or it is down; look at the next
        fprintf(stderr, "farmctl: %s on %s\n", pos[2].c_str(), w.name.c_str());
        return attach_task_cli(wc, pos[2], ao);
      }
      fprintf(stderr, "farmctl: no worker of the registry knows task %s\n", pos[2].c_str());
      return kNotFound;
    }
    if (pos.size() == 3 && pos[1] == "job") {
      if (!registry.empty() && !fleet.load(registry, &ferr)) { fprintf(stderr, "farmctl: registry: %s\n", ferr.c_str()); return kUsage; }
      if (registry.empty()) { fprintf(stderr, "farmctl: registry: none given (--registry FILE)\n"); return kUsage; }
      Json chain = job_chain(fleet, pos[2]);
      if (chain.arr().empty()) { fprintf(stderr, "farmctl: no task labelled job=%s on any worker\n", pos[2].c_str()); return kNotFound; }
      for (const auto& c : chain.arr()) {
        const Json& t = c.get("task"); const Json& l = t.get("labels");
        printf("attempt %s  %-12s %s  %s%s%s\n", l.get("attempt").str("?").c_str(), c.get("worker").str().c_str(), t.get("id").str().c_str(), t.get("state").str().c_str(),
               l.has("retry_cause") ? ("  after " + l.get("retry_cause").str() + " of " + l.get("retry_from").str()).c_str() : "", "");
      }
      return kOk;
    }
    if (pos.size() >= 3 && pos[1] == "submit") {
      if (!registry.empty() && !fleet.load(registry, &ferr)) { fprintf(stderr, "farmctl: registry: %s\n", ferr.c_str()); return kUsage; }
      if (registry.empty() && !discover) { fprintf(stderr, "farmctl: registry: none given (--registry FILE or --discover)\n"); return kUsage; }
      if (discover) {
        std::vector<WorkerEntry> ws;
        Json detail;
        std::string derr;
        if (discover_workers(mdns_opt, discover_secs, &ws, &detail, &derr))
          for (const auto& w : ws) {
            bool known = false;
            for (const auto& e : fleet.workers()) known = known || e.endpoint == w.endpoint || e.name == w.name;
            if (!known) fleet.add(w);
          }
      }
      Json spec = Json::object();
      spec["kind"] = pos[2];
      Json args = Json::array();
      for (size_t i = 3; i < pos.size(); i++) args.push(pos[i]);
      spec["args"] = args;
      apply_spec_options(spec);
      if (retries >= 0) {
        // A job that moves when its worker is lost: attempts KEY-a1, KEY-a2, ... with the cause recorded (docs/roadmap/remote-execution.md)
        if (key.empty()) key = "job-" + std::to_string(getpid()) + "-" + std::to_string(time(nullptr));
        RetryOptions ro;
        ro.retries = retries; ro.unreachable_after = unreachable_after;
        JobResult jr = run_job_with_retries(fleet, place, spec, key, ro, [](const std::string& l) { fprintf(stderr, "farmctl: %s\n", l.c_str()); });
        printf("%s %s attempts=%zu\n", key.c_str(), jr.state.c_str(), jr.attempts.size());
        if (!jr.reason.empty()) fprintf(stderr, "farmctl: %s\n", jr.reason.c_str());
        if (jr.state == "succeeded") return kOk;
        if (jr.state == "cancelled") return kInterrupted;
        if (jr.state == "gave-up") return kBackPressure;
        return jr.state == "refused" ? kError : kTaskFailed;
      }
      std::vector<std::string> order;
      if (!pin_worker.empty()) {
        bool found = false;
        for (const auto& w : fleet.workers()) found = found || w.name == pin_worker;
        if (!found) { fprintf(stderr, "farmctl: no worker named %s in the registry\n", pin_worker.c_str()); return kUsage; }
        order.push_back(pin_worker);
      } else {
        std::vector<std::string> skipped;
        for (const auto& c : rank_workers(fleet.snapshot(), place, &skipped)) order.push_back(c.name);
        if (order.empty()) {
          fprintf(stderr, "farmctl: no worker can take the task\n");
          for (const auto& s : skipped) fprintf(stderr, "  %s\n", s.c_str());
          return kBackPressure;
        }
      }
      Reply last;
      for (const auto& name : order) {
        for (const auto& w : fleet.workers()) {
          if (w.name != name) continue;
          FarmClient wc(w.endpoint, w.token_file.empty() ? "" : read_token(w.token_file), timeout);
          Reply r = wc.submit(spec, key);
          if (r.ok()) {
            std::string id = r.body.get("id").str();
            if (attach) fprintf(stderr, "farmctl: %s %s\n", name.c_str(), id.c_str());   // stdout carries only the job's output
            else if (g_json) { Json o = Json::object(); o["worker"] = name; o["id"] = id; o["task"] = r.body; printf("%s\n", o.dump().c_str()); }
            else printf("%s %s\n", name.c_str(), id.c_str());
            fflush(stdout);
            if (attach) return attach_task_cli(wc, id, ao);
            return wait ? wait_task(wc, id, 500, false) : kOk;
          }
          last = r;
          // a full or unreachable worker: try the next best; any other refusal (bad kind, bad arguments) is final
          if (!(r.unreachable() || r.back_pressure()) || !pin_worker.empty()) return fail(r);
        }
      }
      return fail(last);
    }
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
    { std::string cerr_; so.listen = listen; so.controls = controls; if (pos[1] == "serve" && !check_controls(so, &fleet, &cerr_)) { fprintf(stderr, "farmctl: %s\n", cerr_.c_str()); return kUsage; } }
    if (pos[1] == "update") return fleet_update(fleet, bundle_file, version_arg, sig_file, apply_now);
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
    so.listen = listen; so.controls = controls; so.mdns_opt = mdns_opt;
    {   // serve re-reads the registry every round; the nodes found over mDNS at start stay as long as the registry does not list them
      std::vector<WorkerEntry> found;
      for (const auto& w : fleet.workers()) { bool in_reg = false; std::vector<WorkerEntry> r; std::string e; if (!registry.empty() && read_registry(registry, &r, &e)) for (const auto& x : r) in_reg = in_reg || x.name == w.name; if (!in_reg) found.push_back(w); }
      fleet.set_source(registry_source(registry, found, so.notes));
    }
    struct sigaction sa;
    sa.sa_handler = on_term; sigemptyset(&sa.sa_mask); sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr); sigaction(SIGTERM, &sa, nullptr);
    return serve_fleet(fleet, so, "");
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
      Reply r = push_bundle(c, data, version_arg, sig, apply_now);
      if (r.unreachable()) return fail(r);
      printf("%s\n", r.body.dump().c_str());
      return r.ok() ? kOk : (r.back_pressure() ? kBackPressure : kError);
    }
    fputs(kUsageText, stderr);
    return kUsage;
  }
  if (pos[0] == "mesh" && pos.size() >= 2) {
    const std::string& mv = pos[1];
    if (mv == "members" && pos.size() == 2) {
      Reply r = c.call("GET", "/v1/mesh/members");
      if (!r.ok()) return fail(r);
      if (g_json) { printf("%s\n", r.body.dump().c_str()); return kOk; }
      printf("self %s\n%-20s %-8s %8s  %s\n", r.body.get("self").str().c_str(), "NODE", "STATE", "AGE(s)", "ENDPOINT");
      for (const auto& m : r.body.get("members").arr())
        printf("%-20s %-8s %8.1f  %s\n", m.get("name").str().c_str(), m.get("state").str().c_str(), m.get("age").as_double(), m.get("endpoint").str().c_str());
      return kOk;
    }
    if (mv == "jobs" && pos.size() == 2) {
      Reply r = c.call("GET", local_only ? "/v1/mesh/jobs?local=1" : "/v1/mesh/jobs");
      if (!r.ok()) return fail(r);
      if (g_json) { printf("%s\n", r.body.dump().c_str()); return kOk; }
      printf("%-28s %-16s %-18s %5s %8s\n", "JOB", "STATE", "OWNER", "EPOCH", "ATTEMPTS");
      for (const auto& j : r.body.get("jobs").arr())
        printf("%-28s %-16s %-18s %5lld %8zu\n", j.get("key").str().c_str(), j.get("state").str().c_str(), j.get("owner").str().c_str(), j.get("epoch").as_int(),
               j.get("attempts").arr().size());
      if (!r.body.get("complete").as_bool()) printf("(this node's ledger only)\n");
      return kOk;
    }
    if (mv == "job" && pos.size() == 3) {
      Reply r = c.call("GET", "/v1/mesh/jobs/" + pos[2]);
      if (!r.ok()) return fail(r);
      printf("%s\n", r.body.dump().c_str());
      return kOk;
    }
    if (mv == "cancel" && pos.size() == 3) {
      Reply r = c.call("POST", "/v1/mesh/jobs/" + pos[2] + "/cancel", "{}");
      if (!r.ok()) return fail(r);
      printf("%s\n", r.body.dump().c_str());
      return kOk;
    }
    if (mv == "submit" && pos.size() >= 3) {
      Json args = Json::array();
      for (size_t i = 3; i < pos.size(); ++i) args.push(Json(pos[i]));
      Json spec = Json::object();
      spec["kind"] = pos[2]; spec["args"] = args;
      apply_spec_options(spec);
      Json body = Json::object();
      body["spec"] = spec;
      if (!key.empty()) body["key"] = key;
      if (retries >= 0) body["retries"] = static_cast<long long>(retries);
      body["unreachable_after"] = unreachable_after;
      if (!place.arch.empty()) body["arch"] = place.arch;
      Reply r = c.call("POST", "/v1/mesh/jobs", body.dump());
      if (!r.ok()) return fail(r);
      if (g_json) printf("%s\n", r.body.dump().c_str());
      else printf("%s owner %s epoch %lld\n", r.body.get("key").str().c_str(), r.body.get("owner").str().c_str(), r.body.get("epoch").as_int());
      return kOk;
    }
    fputs(kUsageText, stderr);
    return kUsage;
  }
  if (pos[0] != "task" || pos.size() < 2) { fputs(kUsageText, stderr); return kUsage; }
  const std::string& verb = pos[1];

  if (verb == "submit" || verb == "run") {
    if (pos.size() < 3) { fprintf(stderr, "farmctl: task %s needs a KIND\n", verb.c_str()); return kUsage; }
    Json spec = Json::object();
    spec["kind"] = pos[2];
    Json args = Json::array();
    for (size_t i = 3; i < pos.size(); i++) args.push(pos[i]);
    spec["args"] = args;
    apply_spec_options(spec);
    // Durable by default: a job in the mesh outlives its worker and the node that owns it (docs/roadmap/farm-mesh.md). A node with no mesh, or --local,
    // runs it as a plain task there, which is lost if that node restarts.
    if (!local_only) {
      DurableJobs dj(c);
      if (dj.available()) {
        const std::string jkey = key.empty() ? new_job_key() : key;
        Reply jr = dj.submit(spec, jkey, retries, place.arch);
        if (!jr.ok()) return fail(jr);
        if (verb == "run" || attach) { fprintf(stderr, "farmctl: job %s\n", jkey.c_str()); return dj.attach(jkey, ao, "farmctl", g_json); }
        if (wait) { if (!g_json) printf("%s\n", jkey.c_str()); return dj.wait(jkey, "farmctl"); }
        if (g_json) printf("%s\n", jr.body.dump().c_str()); else printf("%s\n", jkey.c_str());
        return kOk;
      }
      fprintf(stderr, "farmctl: this node has no mesh; the task is not durable (it is lost if the node restarts)\n");
    }
    Reply r = c.submit(spec, key);
    if (!r.ok()) return fail(r);
    if (verb == "run" || attach) {
      fprintf(stderr, "farmctl: task %s\n", r.body.get("id").str().c_str());
      return attach_task_cli(c, r.body.get("id").str(), ao);
    }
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
    else {
      for (const auto& t : r.body.get("tasks").arr()) print_task(t);
      if (r.body.get("omitted").as_int(0) > 0)
        fprintf(stderr, "farmctl: %lld older finished tasks not shown (--limit N shows more)\n", static_cast<long long>(r.body.get("omitted").as_int()));
    }
    return kOk;
  }
  if (pos.size() != 3) { fprintf(stderr, "farmctl: task %s needs exactly one ID\n", verb.c_str()); return kUsage; }
  const std::string& id = pos[2];
  if (!looks_like_task_id(id)) {   // a job key: the job is in the mesh, its attempts on whichever workers
    DurableJobs dj(c);
    if (verb == "get") {
      Reply r = dj.job(id);
      if (!r.ok()) return fail(r);
      printf("%s\n", r.body.get("record").dump().c_str());
      return kOk;
    }
    if (verb == "wait") return dj.wait(id, "farmctl");
    if (verb == "attach") return dj.attach(id, ao, "farmctl", g_json);
    if (verb == "logs") {
      if (follow) return dj.attach(id, ao, "farmctl", g_json);
      long long skipped = 0;
      Reply r = dj.logs(id, all_logs, &skipped);
      if (!r.ok()) return fail(r);
      print_log(r.raw, skipped);
      return kOk;
    }
    if (verb == "cancel") {
      Reply r = dj.cancel(id);
      if (!r.ok()) return fail(r);
      printf("%s\n", r.body.dump().c_str());
      return kOk;
    }
    fprintf(stderr, "farmctl: task %s is not available on a job key (a job record is kept by the mesh)\n", verb.c_str());
    return kUsage;
  }
  if (verb == "get") {
    Reply r = c.get(id);
    if (!r.ok()) return fail(r);
    printf("%s\n", g_json ? r.body.dump().c_str() : r.body.dump().c_str());
    return kOk;
  }
  if (verb == "wait") return wait_task(c, id, 500, false);
  if (verb == "attach") return attach_task_cli(c, id, ao);
  if (verb == "logs") {
    if (follow) return wait_task(c, id, 300, true) == kUnreachable ? kUnreachable : kOk;
    long long skipped = 0;
    Reply r = all_logs ? c.log_all(id) : c.log_tail(id, 1LL << 20, &skipped);
    if (!r.ok()) return fail(r);
    print_log(r.raw, skipped);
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
