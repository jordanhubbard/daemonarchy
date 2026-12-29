#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sstream>

#include "dbg.h"

namespace ddbg {

namespace {
const int LEASE_EXPIRY = 45;   // seconds a session may go without renewing its marker

std::string sshd_path() { const char *e = getenv("DAEMONARCHY_DEBUG_SSHD"); return e && *e ? e : "/usr/sbin/sshd"; }
void ensure_dirs(const std::string &st) {
  mkdirs(st, 0700);
  for (const char *d : {"/pending", "/approved", "/rejected"}) mkdirs(st + d, 0700);
}
void forget_approvals(const std::string &st) {
  for (const char *d : {"/approved", "/pending", "/rejected"})
    for (auto &f : list_dir(st + d)) unlink((st + d + "/" + f).c_str());
}
void terminate(pid_t pid) {
  run({"pkill", "-TERM", "-P", std::to_string(pid)});   // the per-connection children: an agent's session ends with the listener
  kill(pid, SIGTERM);
  for (int i = 0; i < 30 && kill(pid, 0) == 0; i++) usleep(100000);
  if (kill(pid, 0) == 0) { run({"pkill", "-KILL", "-P", std::to_string(pid)}); kill(pid, SIGKILL); }
}
}  // namespace

bool has_grant(const std::string &st) { return exists(st + "/grant"); }
size_t approved_count(const std::string &st) { return list_dir(st + "/approved").size(); }
size_t pending_count(const std::string &st) { return list_dir(st + "/pending").size(); }

std::string ensure_host_key(const std::string &st) {
  std::string key = st + "/host_key";
  if (!exists(key) || !exists(key + ".pub")) {
    unlink(key.c_str());
    unlink((key + ".pub").c_str());
    if (run({"ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-f", key}) != 0) { fprintf(stderr, "daemonarchy-debug: ssh-keygen failed\n"); exit(1); }
  }
  return key;
}
std::string host_fingerprint(const std::string &key) {
  std::string o;
  run({"ssh-keygen", "-l", "-f", key + ".pub"}, &o);
  return trim(o);
}

pid_t listener_pid(const std::string &st) {
  std::string t = trim(slurp(st + "/sshd.pid"));
  if (t.empty()) return 0;
  pid_t p = (pid_t)atol(t.c_str());
  if (p <= 1 || (kill(p, 0) != 0 && errno != EPERM)) return 0;
  // a reboot leaves a pid file whose number may belong to another process: only our exact configuration is ours
  return proc_command(p).find(st + "/sshd_config") != std::string::npos ? p : 0;
}

bool listener_answers(int port) {
  int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return false;
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons((uint16_t)port);
  inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
  bool ok = false;
  int c = connect(fd, (sockaddr *)&a, sizeof a);
  pollfd p{fd, POLLOUT, 0};
  if (c == 0 || (errno == EINPROGRESS && poll(&p, 1, 3000) > 0)) {
    int e = 0;
    socklen_t l = sizeof e;
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &l) == 0 && e == 0) {
      pollfd r{fd, POLLIN, 0};
      char b[8] = {0};
      if (poll(&r, 1, 3000) > 0 && read(fd, b, 4) == 4) ok = memcmp(b, "SSH-", 4) == 0;
    }
  }
  close(fd);
  return ok;
}

std::vector<std::string> addresses() {
  std::vector<std::string> o;
  ifaddrs *ifa = nullptr;
  if (getifaddrs(&ifa) != 0) return o;
  for (ifaddrs *a = ifa; a; a = a->ifa_next) {
    if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET || (a->ifa_flags & IFF_LOOPBACK)) continue;
    char b[64];
    inet_ntop(AF_INET, &((sockaddr_in *)a->ifa_addr)->sin_addr, b, sizeof b);
    o.push_back(b);
  }
  freeifaddrs(ifa);
  return o;
}
bool have_address() { return !addresses().empty(); }

int configured_port(const std::string &st) {
  int p = atoi(trim(slurp(st + "/port")).c_str());
  return p >= 1 && p <= 65535 ? p : 2222;
}

std::string start_listener(const std::string &st, int port, bool console, bool background) {
  ensure_dirs(st);
  if (listener_pid(st)) suspend_listener(st);
  std::string key = ensure_host_key(st);
  bool resumed = has_grant(st);
  if (!resumed) {
    forget_approvals(st);   // a new pairing starts with no approvals
    spit(st + "/grant", "created " + utc_now() + "\n");
  }
  if (console) spit(st + "/console", "1\n"); else unlink((st + "/console").c_str());
  if (background) spit(st + "/background", "1\n"); else unlink((st + "/background").c_str());
  run({"rm", "-rf", st + "/connected"});
  write_progress(st, resumed ? "Remote debugging resumed. Previous agent approval is retained." : "Waiting for console-approved agent pairing.");
  std::ostringstream cfg;
  cfg << "Port " << port << "\nHostKey " << key << "\nPidFile " << st << "/sshd.pid\nAuthorizedKeysFile none\n"
      << "AuthorizedKeysCommand " << self_path() << " authorize %t %k %f\nAuthorizedKeysCommandUser root\n"
      << "PermitRootLogin prohibit-password\nAllowUsers root\nAuthenticationMethods publickey\nPasswordAuthentication no\nKbdInteractiveAuthentication no\n"
      << "PubkeyAuthentication yes\nUsePAM no\nStrictModes yes\nLoginGraceTime 90\nMaxAuthTries 3\nMaxStartups 3:30:10\nUseDNS no\n"
      << "ClientAliveInterval 15\nClientAliveCountMax 3\nAllowAgentForwarding no\nAllowTcpForwarding no\nX11Forwarding no\n"
      << "Subsystem sftp internal-sftp\nForceCommand " << self_path() << " session\n";
  spit(st + "/sshd_config", cfg.str());
  if (run({sshd_path(), "-t", "-f", st + "/sshd_config"}) != 0) return "the sshd configuration is not valid";
  spit(st + "/port", std::to_string(port) + "\n");
  unlink((st + "/sshd.pid").c_str());
  pid_t pid = fork();
  if (pid < 0) return "cannot fork";
  if (pid == 0) {
    setsid();   // its own session: a hangup or Ctrl-C on the console must not stop a listener left in the background
    int lg = open((st + "/sshd.log").c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
    int nul = open("/dev/null", O_RDONLY);
    dup2(nul, 0); dup2(lg, 1); dup2(lg, 2);
    execl(sshd_path().c_str(), sshd_path().c_str(), "-D", "-E", (st + "/sshd.log").c_str(), "-f", (st + "/sshd_config").c_str(), (char *)nullptr);
    _exit(127);
  }
  for (int i = 0; i < 50 && !listener_pid(st); i++) usleep(100000);
  if (!listener_pid(st)) return "sshd did not start; see " + st + "/sshd.log";
  publish_status(st);
  return "";
}

void suspend_listener(const std::string &st) {
  if (pid_t p = listener_pid(st)) terminate(p);
  unlink((st + "/sshd.pid").c_str());
  unlink((st + "/console").c_str());
  run({"rm", "-rf", st + "/connected"});
  publish_status(st);
}

void stop_listener(const std::string &st) {
  unlink((st + "/grant").c_str());   // first: the watchdog must not resume what is being revoked
  suspend_listener(st);
  forget_approvals(st);
  for (const char *f : {"/port", "/background", "/progress", "/bundle"}) unlink((st + f).c_str());
  publish_status(st);
}

size_t live_attachments(const std::string &st) {
  size_t n = 0;
  int64_t now = time(nullptr);
  std::string base = self_path();
  base = base.substr(base.rfind('/') == std::string::npos ? 0 : base.rfind('/') + 1);
  for (auto &m : list_dir(st + "/connected")) {
    std::string path = st + "/connected/" + m;
    pid_t pid = (pid_t)atol(m.c_str());
    if (pid <= 1 || (kill(pid, 0) != 0 && errno != EPERM) || proc_command(pid).find(base) == std::string::npos) { unlink(path.c_str()); continue; }
    if (now - mtime(path) > LEASE_EXPIRY) { kill(pid, SIGHUP); unlink(path.c_str()); continue; }   // a lapsed lease ends the attachment
    n++;
  }
  return n;
}

std::string phase(const std::string &st) {
  if (!has_grant(st)) return listener_pid(st) ? "orphaned" : "unpaired";
  if (!listener_pid(st)) return "stopped";
  int port = configured_port(st);
  if (!listener_answers(port)) {
    // one refused probe proves little: sshd sheds load while several agents wait for approval (MaxStartups); trust a pairing in progress
    sleep(1);
    if (!listener_answers(port) && pending_count(st) == 0) return "degraded";
  }
  return live_attachments(st) ? "attached" : "listening";
}

std::string render_status(const std::string &st, const std::string &ph, int64_t now) {
  bool grant = has_grant(st), listening = ph == "listening" || ph == "attached";
  std::string ad, port;
  if (grant) {
    for (auto &a : addresses()) ad += (ad.empty() ? "" : " ") + a;
    port = std::to_string(configured_port(st));
  }
  std::ostringstream o;
  o << "schema=1\ngrant=" << grant << "\nlistener=" << listening << "\nconnected=" << (ph == "attached") << "\naddresses=" << ad << "\nport=" << port
    << "\nstate=" << ph << "\nupdated=" << now << "\n";
  std::string act = trim(slurp(st + "/progress"));
  if (grant && act.rfind("Activity: ", 0) == 0) o << "activity=" << sanitize_activity(act.substr(10)) << "\n";
  std::string b = trim(slurp(st + "/bundle"));
  if (grant && !b.empty()) o << "bundle=" << sanitize_activity(b) << "\n";
  return o.str();
}

void publish_status(const std::string &st) {
  if (has_grant(st) && have_address() && time(nullptr) - mtime(st + "/wifi-checked") > 60) {   // keep the Wi-Fi profile with the grant, at most once a minute
    spit(st + "/wifi-checked", "1\n");
    wifi("save");
  }
  std::string text = render_status(st, phase(st), time(nullptr));
  std::string p = status_path();
  std::string tmp = p + ".tmp";
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (fd < 0) return;
  bool ok = write(fd, text.data(), text.size()) == (ssize_t)text.size();
  close(fd);
  chmod(tmp.c_str(), 0644);
  if (!ok || rename(tmp.c_str(), p.c_str()) != 0) unlink(tmp.c_str());
}

std::vector<std::string> pending_keys(const std::string &st) {
  std::vector<std::string> o;
  for (auto &f : list_dir(st + "/pending")) {
    std::string rec = trim(slurp(st + "/pending/" + f));
    if (!rec.empty()) o.push_back(rec);
  }
  return o;
}

void decide(const std::string &st, bool approve, const std::string &fp) {
  if (!is_fp(fp)) return;
  std::string f = fp_file(fp);
  spit(st + (approve ? "/approved/" : "/rejected/") + f, approve ? "approved\n" : "rejected\n");
  unlink((st + "/pending/" + f).c_str());
}

int authorize(const std::string &st, const std::string &type, const std::string &key, const std::string &fp, FILE *out, int wait_ds) {
  if (!is_fp(fp)) return 1;
  std::string f = fp_file(fp), line = type + " " + key + "\n";
  if (exists(st + "/approved/" + f)) { fputs(line.c_str(), out); return 0; }
  if (exists(st + "/rejected/" + f)) return 0;
  if (!exists(st + "/console")) return 0;   // a resumed listener admits only keys that were approved at a console before
  mkdirs(st + "/pending", 0700);
  spit(st + "/pending/" + f, fp + "\t" + type + "\n");
  for (int i = 0; i < wait_ds; i++) {   // the person at the console has 60 seconds to decide (300 x 0.2 s)
    if (exists(st + "/approved/" + f)) { unlink((st + "/pending/" + f).c_str()); fputs(line.c_str(), out); return 0; }
    if (exists(st + "/rejected/" + f)) { unlink((st + "/pending/" + f).c_str()); return 0; }
    usleep(200000);
  }
  unlink((st + "/pending/" + f).c_str());
  return 0;
}

int wifi(const std::string &verb) {
  // The retention hook of slice C: `daemonarchy-net wifi save` keeps the active profile with the grant, `wifi restore` brings the link back
  // after a reboot. The grant's directory is passed in the environment so the profile can live beside it.
  setenv("DAEMONARCHY_DEBUG_STATE", state_dir().c_str(), 1);
  return run({"daemonarchy-net", "wifi", verb});
}

void write_progress(const std::string &st, const std::string &line) { spit(st + "/progress", line + "\n"); }

int resume(const std::string &st) {
  if (!has_grant(st) || approved_count(st) == 0) return 0;
  if (listener_pid(st)) return 0;
  if (!have_address()) wifi("restore");   // networking may still be coming up; the watchdog tries again
  if (!have_address()) return 0;
  std::string err = start_listener(st, configured_port(st), false, true);
  if (!err.empty()) { fprintf(stderr, "daemonarchy-debug: %s\n", err.c_str()); return 1; }
  return 0;
}

int reconcile(const std::string &st) {
  std::string ph = phase(st);
  if (ph == "orphaned") suspend_listener(st);
  else if (ph == "degraded") { suspend_listener(st); resume(st); }
  else if (ph == "stopped") resume(st);
  publish_status(st);
  return 0;
}

int export_grant(const std::string &st, const std::string &target) {
  if (!has_grant(st) || !exists(st + "/host_key")) { fprintf(stderr, "daemonarchy-debug: no retained grant to export\n"); return 1; }
  std::string dst = target + "/var/db/daemonarchy/remote-debug";
  mkdirs(dst, 0700);
  mkdirs(dst + "/approved", 0700);
  for (const char *f : {"host_key", "host_key.pub", "grant", "port"}) if (exists(st + "/" + f)) spit(dst + "/" + f, slurp(st + "/" + f));
  for (auto &f : list_dir(st + "/approved")) spit(dst + "/approved/" + f, slurp(st + "/approved/" + f));
  for (auto &f : list_dir(st)) if (f.rfind("wifi", 0) == 0 && f != "wifi-checked") spit(dst + "/" + f, slurp(st + "/" + f));   // the Wi-Fi profile kept with the grant
  return 0;
}

}  // namespace ddbg
