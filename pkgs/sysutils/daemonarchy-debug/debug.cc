// daemonarchy-debug: console-approved SSH pairing for the live installer and installed systems (the 1.6.x remote-debug, rebuilt for 1.7 as one C++ program).
//
//   daemonarchy-debug listen [PORT]   start an sshd on PORT (default 2222) with this machine's own host key; show the addresses, the port and the
//                                     host key fingerprint; every key an agent presents is shown here with its fingerprint and is let in only
//                                     when the person at the console answers y. Enter stops the listener and discards the approvals; `b` and Enter
//                                     leave it running in the background; Ctrl-C or a hangup suspends it (the grant stays).
//   daemonarchy-debug background      start (or resume) the listener without a console view; new keys wait for `approve`
//   daemonarchy-debug pending | approve FINGERPRINT | deny FINGERPRINT     the console decision for a key, from any shell on the machine
//   daemonarchy-debug status [--details]   listener, port, approved keys; publish-status writes /var/run/daemonarchy-debug.status
//   daemonarchy-debug stop|unpair     stop the listener and forget the grant and every approval (the host key stays: the fingerprint does not change)
//   daemonarchy-debug resume | reconcile | watch     boot resume of a retained grant, one watchdog pass, the watchdog (the rc.d service runs it)
//   daemonarchy-debug snapshot | observe | activity TEXT | done       what an approved agent uses from its shell
//   daemonarchy-debug bundle [--send|--stdout|--log F|--trace F|--journal F|--out DIR]     the failed-install bundle
//   daemonarchy-debug wifi-save | wifi-resume | export TARGET     the Wi-Fi retention hook (daemonarchy-net) and the copy of the grant for the installed system
//   daemonarchy-debug authorize T K F | session | _collect     internal: the sshd AuthorizedKeysCommand, ForceCommand and the collector
//
// The agent gets a root shell: it is for inspecting and operating a machine whose owner is at the console and approved it. Nothing starts on its own
// except the resume of a grant a person approved at a console; no listener exists until `listen` is run. State is in /var/db/daemonarchy/remote-debug
// (0700, root); DAEMONARCHY_DEBUG_STATE overrides it for tests.
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "dbg.h"

using namespace ddbg;

namespace {

volatile sig_atomic_t g_stop = 0;
void on_sig(int) { g_stop = 1; }

bool need_root() {
  if (geteuid() == 0 || getenv("DAEMONARCHY_DEBUG_STATE")) return true;
  fprintf(stderr, "daemonarchy-debug: must be run as root\n");
  return false;
}

void show_how(const std::string &st, int port) {
  auto ad = addresses();
  printf("\nRemote debug is listening. Give the agent one of these addresses:\n");
  for (auto &a : ad) printf("  %s  port %d\n", a.c_str(), port);
  if (ad.empty()) printf("  no IPv4 address yet: bring a network up first (for example `daemonarchy-net up`), then run listen again\n");
  printf("Server key: %s\n\n", host_fingerprint(st + "/host_key").c_str());
}

int cmd_listen(const std::vector<std::string> &a, bool background_only) {
  int port = 0;
  if (!a.empty()) { port = atoi(a[0].c_str()); if (port < 1 || port > 65535) { fprintf(stderr, "daemonarchy-debug: bad port %s\n", a[0].c_str()); return 64; } }
  if (!need_root()) return 1;
  std::string st = state_dir();
  mkdirs(st, 0700);
  if (!port) port = configured_port(st);
  bool attached = false;
  if (listener_pid(st) && exists(st + "/background")) {   // a listener left in the background: this console view attaches to it
    attached = true;
    port = configured_port(st);
    printf("Attached to the remote debug listener that is running in the background.\n");
  } else {
    bool resumed = has_grant(st);
    std::string err = start_listener(st, port, true, background_only);
    if (!err.empty()) { fprintf(stderr, "daemonarchy-debug: %s\n", err.c_str()); return 1; }
    if (resumed) printf("Resuming the operator-approved debugging grant; its approvals are retained.\n");
    if (background_only) {
      show_how(st, port);
      printf("Remote debug is running in the background. Approve each new agent with `daemonarchy-debug pending` and `approve`.\n");
      return 0;
    }
  }
  show_how(st, port);
  if (attached) printf("Press Enter to leave it running in the background, or type stop and Enter to stop it.\n\n");
  else printf("When the agent connects its key is shown here; type y to let it in. Press Enter at any time to stop and forget every approval; `b` and Enter keep it running in the background.\n\n");
  fflush(stdout);
  signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGHUP, on_sig);
  std::set<std::string> asked;
  std::string last_progress;
  bool keep = false, revoke = false;
  while (!g_stop && has_grant(st)) {   // leaves too when the grant is removed from elsewhere (an unpair): this view must not believe it owns a session that is gone
    for (auto &rec : pending_keys(st)) {
      std::string fp = rec.substr(0, rec.find('\t'));
      if (asked.count(fp)) continue;
      asked.insert(fp);
      printf("An agent presents the key %s. Let it in with a root shell? [y/N] ", rec.c_str());
      fflush(stdout);
      std::string ans;
      std::getline(std::cin, ans);
      if (!ans.empty() && (ans[0] == 'y' || ans[0] == 'Y')) { decide(st, true, fp); printf("Approved %s.\n", fp.c_str()); }
      else { decide(st, false, fp); printf("Rejected %s.\n", fp.c_str()); }
      fflush(stdout);
    }
    std::string progress = trim(slurp(st + "/progress"));
    if (progress != last_progress) { last_progress = progress; if (!progress.empty()) printf("\n%s\n", progress.c_str()); fflush(stdout); }
    pollfd p{0, POLLIN, 0};
    if (poll(&p, 1, 300) > 0 && (p.revents & (POLLIN | POLLHUP))) {   // a bare Enter (or end of input on a closed console) ends the session
      std::string l;
      if (!std::getline(std::cin, l)) { revoke = true; break; }
      l = trim(l);
      if (l == "b" || l == "B" || (attached && l.empty())) { keep = true; break; }
      if (attached && l != "stop") continue;
      revoke = true;
      break;
    }
    if (!listener_pid(st)) { fprintf(stderr, "daemonarchy-debug: sshd ended; see %s/sshd.log\n", st.c_str()); break; }
  }
  if (keep) {
    spit(st + "/background", "1\n");
    printf("Remote debug keeps running in the background.\n");
    return 0;
  }
  if (!has_grant(st)) { printf("Remote debug was stopped from elsewhere; leaving this view.\n"); return 0; }
  if (g_stop && !revoke) {   // Ctrl-C, a hangup or a termination: the listener stops, the grant and its approvals are retained for the next boot
    suspend_listener(st);
    printf("Remote debug suspended; approvals are retained and access resumes at boot. `daemonarchy-debug stop` revokes them.\n");
    return 0;
  }
  stop_listener(st);
  printf("Remote debug stopped; every approval was discarded.\n");
  return 0;
}

int cmd_status(bool details) {
  std::string st = state_dir();
  std::string ph = phase(st);
  bool up = ph == "listening" || ph == "attached";
  if (!up) printf("remote debug: not listening\n");
  else printf("remote debug: listening on port %d, %zu approved key(s), %zu waiting\n", configured_port(st), approved_count(st), pending_count(st));
  if (details) {
    std::string ad;
    for (auto &a : addresses()) ad += (ad.empty() ? "" : ",") + a;
    printf("Grant: %s\nApproved agent: %s\nListener: %s\nIPv4 addresses: %s\nPort: %s\nState: %s\n", has_grant(st) ? "yes" : "no", approved_count(st) ? "yes" : "no",
           up ? "yes" : "no", ad.empty() ? "none" : ad.c_str(), has_grant(st) ? std::to_string(configured_port(st)).c_str() : "none", ph.c_str());
    if (ph == "orphaned") printf("A listener from a removed grant is still running. Run daemonarchy-debug reconcile to clear it.\n");
    else if (ph == "degraded") printf("The listener is running but does not answer SSH. Run daemonarchy-debug reconcile to restart it.\n");
    else if (ph == "stopped") printf("The grant is retained and the listener is stopped. Run daemonarchy-debug resume; inspect %s/sshd.log if it fails.\n", st.c_str());
    else if (ph == "unpaired") printf("No retained debugging grant. Pair at the console with daemonarchy-debug listen.\n");
  }
  return up ? 0 : 3;
}

// The sshd ForceCommand: tracks this attachment with a lease, starts the collector, then runs what the agent asked for.
int cmd_session() {
  std::string st = state_dir();
  if (!has_grant(st)) { fprintf(stderr, "Remote debug: remote access has stopped.\n"); return 1; }
  mkdirs(st + "/connected", 0700);
  std::string marker = st + "/connected/" + std::to_string(getpid());
  if (!spit(marker, std::to_string(getpid()) + "\n")) { fprintf(stderr, "Remote debug: cannot track an approved remote attachment.\n"); return 1; }
  pid_t self = getpid();
  pid_t beat = fork();
  if (beat == 0) {   // renews the lease while the session lives; its descriptors are closed so sshd does not wait for it
    int nul = open("/dev/null", O_RDWR);
    dup2(nul, 0); dup2(nul, 1); dup2(nul, 2);
    while (kill(self, 0) == 0 && exists(marker)) { utimes(marker.c_str(), nullptr); sleep(10); }
    _exit(0);
  }
  std::string progress = trim(slurp(st + "/progress"));
  if (progress.rfind("Activity:", 0) != 0 && progress.rfind("Remote debugging complete.", 0) != 0) write_progress(st, "Agent connected successfully. Remote debugging is under way.");
  publish_status(st);
  ensure_collector(st);
  const char *oc = getenv("SSH_ORIGINAL_COMMAND");
  std::string cmd = oc ? oc : "";
  signal(SIGHUP, on_sig); signal(SIGTERM, on_sig);
  pid_t child = fork();
  if (child == 0) {
    signal(SIGHUP, SIG_DFL); signal(SIGTERM, SIG_DFL);
    if (cmd.empty()) execl("/bin/sh", "-sh", "-l", (char *)nullptr);
    else if (cmd == "internal-sftp") execl("/usr/libexec/sftp-server", "sftp-server", (char *)nullptr);
    else execl("/bin/sh", "sh", "-c", cmd.c_str(), (char *)nullptr);
    _exit(127);
  }
  int status = 0;
  for (;;) {
    pid_t r = waitpid(child, &status, 0);
    if (r == child) break;
    if (r < 0 && g_stop) { kill(child, SIGHUP); g_stop = 0; }
  }
  if (beat > 0) kill(beat, SIGTERM);
  unlink(marker.c_str());
  publish_status(st);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 143;
}

int cmd_watch() {
  std::string st = state_dir();
  signal(SIGTERM, on_sig); signal(SIGINT, on_sig);
  while (!g_stop && has_grant(st)) {
    reconcile(st);
    for (int i = 0; i < 100 && !g_stop; i++) usleep(100000);
  }
  return 0;
}

const char *HELP =
    "usage: daemonarchy-debug listen [PORT] | background [PORT] | status [--details] | pending | approve FP | deny FP | stop | unpair\n"
    "       daemonarchy-debug resume | reconcile | watch | publish-status | wifi-save | wifi-resume | export TARGET\n"
    "       daemonarchy-debug snapshot | observe | activity TEXT | done | bundle [--send|--stdout|--log F|--trace F|--journal F|--out DIR]\n"
    "  listen: start an ssh listener; an agent's key is let in only when you answer y at this console. Enter stops it and forgets every approval; b + Enter keeps it\n"
    "          in the background; Ctrl-C suspends it (the grant is kept and resumes at boot).\n"
    "  stop, unpair: end the listener and forget the grant and every approval; the server key stays, so its fingerprint does not change.\n"
    "  From an approved ssh connection: activity 'what I am doing', snapshot (one bounded read-only report), observe (stream kernel and system diagnostics), done.\n"
    "  bundle: collect the failed-install log, trace and inventory; an agent fetches it with `bundle --stdout > bundle.tar`.\n";

}  // namespace

int main(int argc, char **argv) {
  std::vector<std::string> a(argv + 1, argv + argc);
  if (a.empty() || a[0] == "help" || a[0] == "--help") { fputs(HELP, a.empty() ? stderr : stdout); return a.empty() ? 64 : 0; }
  std::string cmd = a[0], st = state_dir();
  a.erase(a.begin());
  if (cmd == "listen") return cmd_listen(a, false);
  if (cmd == "background") return cmd_listen(a, true);
  if (cmd == "authorize") return a.size() == 3 ? authorize(st, a[0], a[1], a[2]) : 1;
  if (cmd == "session") return cmd_session();
  if (cmd == "_collect") return cmd_collect(st);
  if (cmd == "status") return cmd_status(!a.empty() && a[0] == "--details");
  if (cmd == "publish-status") { if (!need_root()) return 1; publish_status(st); return 0; }
  if (cmd == "unpair" || cmd == "stop") { if (!need_root()) return 1; stop_listener(st); puts("remote debug stopped; every approval was discarded"); return 0; }
  if (cmd == "pending") { for (auto &r : pending_keys(st)) puts(r.c_str()); return 0; }
  if ((cmd == "approve" || cmd == "deny") && a.size() == 1) {
    if (!need_root()) return 1;
    bool known = false;
    for (auto &r : pending_keys(st)) known = known || r.substr(0, r.find('\t')) == a[0];
    if (!is_fp(a[0]) || !known) { fprintf(stderr, "daemonarchy-debug: no pending request for %s\n", a[0].c_str()); return 1; }
    decide(st, cmd == "approve", a[0]);
    puts(cmd == "approve" ? "Agent approved." : "Agent denied.");
    return 0;
  }
  if (cmd == "resume") return need_root() ? resume(st) : 1;
  if (cmd == "reconcile") return need_root() ? reconcile(st) : 1;
  if (cmd == "watch") return need_root() ? cmd_watch() : 1;
  if (cmd == "wifi-save" || cmd == "wifi-resume") {
    if (!need_root()) return 1;
    int rc = wifi(cmd == "wifi-save" ? "save" : "restore");
    if (rc == 127) fprintf(stderr, "daemonarchy-debug: daemonarchy-net is not installed\n");
    return rc;
  }
  if (cmd == "export" && a.size() == 1) return need_root() ? export_grant(st, a[0]) : 1;
  if (cmd == "snapshot") return cmd_snapshot();
  if (cmd == "observe") return cmd_observe(st);
  if (cmd == "activity") {
    std::string t;
    for (auto &x : a) t += (t.empty() ? "" : " ") + x;
    t = sanitize_activity(t);
    if (t.empty()) { fprintf(stderr, "Remote debug: describe the current activity.\n"); return 1; }
    if (!has_grant(st)) { fprintf(stderr, "Remote debug: no active remote debug session.\n"); return 1; }
    write_progress(st, "Activity: " + t);
    publish_status(st);
    return 0;
  }
  if (cmd == "done") {
    if (!has_grant(st)) { fprintf(stderr, "Remote debug: no active remote debug session.\n"); return 1; }
    write_progress(st, "Remote debugging complete. It is OK to stop this session (press Enter).");
    publish_status(st);
    return 0;
  }
  if (cmd == "bundle") {
    BundleArgs b;
    for (size_t i = 0; i < a.size(); i++) {
      auto val = [&](std::string &dst) { if (i + 1 >= a.size()) { fprintf(stderr, "daemonarchy-debug: %s wants a value\n", a[i].c_str()); exit(64); } dst = a[++i]; };
      if (a[i] == "--stdout") b.to_stdout = true;
      else if (a[i] == "--send") b.send = true;
      else if (a[i] == "--log") val(b.log);
      else if (a[i] == "--trace") val(b.trace);
      else if (a[i] == "--journal") val(b.journal);
      else if (a[i] == "--out") val(b.out);
      else { fprintf(stderr, "daemonarchy-debug: unknown bundle option %s\n", a[i].c_str()); return 64; }
    }
    return need_root() ? cmd_bundle(st, b) : 1;
  }
  fprintf(stderr, "daemonarchy-debug: unknown command %s\n", cmd.c_str());
  return 64;
}
