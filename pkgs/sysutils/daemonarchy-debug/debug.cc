// daemonarchy-debug: console-approved SSH pairing for the live installer and installed systems (the 1.6.x remote-debug, rebuilt for 1.7).
//
//   daemonarchy-debug listen [PORT]   start an sshd on PORT (default 2222) with this machine's own host key; show the addresses, the port and the
//                                     host key fingerprint; every key an agent presents is shown here with its fingerprint and is let in only
//                                     when the person at the console answers y. Enter stops the listener and discards the approvals.
//   daemonarchy-debug status          is a listener running, on which port, which keys are approved
//   daemonarchy-debug unpair|stop     stop the listener and forget every approval (the host key stays, so the fingerprint does not change)
//   daemonarchy-debug authorize T K F the sshd AuthorizedKeysCommand (%t %k %f): not for people
//
// The agent gets a root shell: it is for inspecting and operating a machine whose owner is at the console and approved it. Nothing starts on its own,
// and no listener exists until `listen` is run. State is in /var/db/daemonarchy/remote-debug (0700, root); DAEMONARCHY_DEBUG_STATE overrides it for tests.
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <dirent.h>

namespace {

std::string state_dir() {
  const char *e = getenv("DAEMONARCHY_DEBUG_STATE");
  return e && *e ? e : "/var/db/daemonarchy/remote-debug";
}
std::string self_path() { const char *e = getenv("DAEMONARCHY_DEBUG_SELF"); return e && *e ? e : "/usr/sbin/daemonarchy-debug"; }

bool is_hex_fp(const std::string &s) {   // a fingerprint becomes a file name: only the characters of base64 and "SHA256:" are let through
  if (s.empty() || s.size() > 100) return false;
  for (unsigned char c : s) if (!(isalnum(c) || c == '+' || c == '/' || c == '=' || c == ':')) return false;
  return true;
}
std::string fp_file(const std::string &fp) {   // SHA256:abc/def+ghi -> abc_def-ghi
  std::string o;
  for (char c : fp) o += c == '/' ? '_' : c == '+' ? '-' : c == ':' ? '.' : c;
  return o;
}
void mkdirs(const std::string &p, mode_t m) {
  std::string cur;
  std::istringstream in(p);
  std::string part;
  if (!p.empty() && p[0] == '/') cur = "";
  while (std::getline(in, part, '/')) { if (part.empty()) continue; cur += "/" + part; if (mkdir(cur.c_str(), m) != 0 && errno != EEXIST) { perror(cur.c_str()); exit(1); } }
  chmod(p.c_str(), m);
}
bool exists(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0; }
std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream b; b << f.rdbuf(); return b.str(); }
void spit(const std::string &p, const std::string &t, mode_t m = 0600) {
  std::string tmp = p + ".tmp";
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, m);
  if (fd < 0) { perror(tmp.c_str()); exit(1); }
  if (write(fd, t.data(), t.size()) != (ssize_t)t.size()) { perror("write"); exit(1); }
  fsync(fd); close(fd);
  rename(tmp.c_str(), p.c_str());
}
std::string trim(std::string s) { while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); size_t i = 0; while (i < s.size() && isspace((unsigned char)s[i])) i++; return s.substr(i); }
std::vector<std::string> list_dir(const std::string &d) {
  std::vector<std::string> o;
  if (DIR *dir = opendir(d.c_str())) { while (dirent *e = readdir(dir)) if (e->d_name[0] != '.') o.push_back(e->d_name); closedir(dir); }
  return o;
}
int run(const std::vector<std::string> &argv, std::string *out = nullptr) {
  int p[2] = {-1, -1};
  if (out && pipe(p) != 0) return -1;
  pid_t pid = fork();
  if (pid == 0) {
    if (out) { dup2(p[1], 1); close(p[0]); close(p[1]); }
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  if (out) { close(p[1]); char b[4096]; ssize_t n; out->clear(); while ((n = read(p[0], b, sizeof b)) > 0) out->append(b, (size_t)n); close(p[0]); }
  int st = 0;
  waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

std::string ensure_host_key(const std::string &st) {
  std::string key = st + "/host_key";
  if (!exists(key)) {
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
  return p > 1 && kill(p, 0) == 0 ? p : 0;
}
void forget_approvals(const std::string &st) {
  for (const char *d : {"/approved", "/pending", "/rejected"})
    for (auto &f : list_dir(st + d)) unlink((st + d + "/" + f).c_str());
}
void stop_listener(const std::string &st) {
  if (pid_t p = listener_pid(st)) {
    kill(p, SIGTERM);
    for (int i = 0; i < 30 && kill(p, 0) == 0; i++) usleep(100000);
    if (kill(p, 0) == 0) kill(p, SIGKILL);
  }
  unlink((st + "/sshd.pid").c_str());
  unlink((st + "/port").c_str());
  forget_approvals(st);
}
void show_addresses(int port) {
  ifaddrs *ifa = nullptr;
  if (getifaddrs(&ifa) != 0) return;
  bool any = false;
  for (ifaddrs *a = ifa; a; a = a->ifa_next) {
    if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET || (a->ifa_flags & IFF_LOOPBACK)) continue;
    char b[64];
    inet_ntop(AF_INET, &((sockaddr_in *)a->ifa_addr)->sin_addr, b, sizeof b);
    printf("  %s  port %d  (%s)\n", b, port, a->ifa_name);
    any = true;
  }
  freeifaddrs(ifa);
  if (!any) printf("  no IPv4 address yet: bring a network up first (for example `dhclient em0`), then run listen again\n");
}

int cmd_authorize(const std::vector<std::string> &a) {   // sshd runs this as AuthorizedKeysCommand: print the key when the console has approved it
  if (a.size() != 3 || !is_hex_fp(a[2])) return 1;
  std::string st = state_dir(), f = fp_file(a[2]);
  std::string line = a[0] + " " + a[1] + "\n";
  mkdirs(st + "/pending", 0700); mkdirs(st + "/approved", 0700); mkdirs(st + "/rejected", 0700);
  if (exists(st + "/approved/" + f)) { fputs(line.c_str(), stdout); return 0; }
  if (exists(st + "/rejected/" + f)) return 0;
  spit(st + "/pending/" + f, a[2] + "\t" + a[0] + "\n");
  for (int i = 0; i < 300; i++) {   // the person at the console has 60 seconds to decide; sshd's own login grace time is set to match
    if (exists(st + "/approved/" + f)) { unlink((st + "/pending/" + f).c_str()); fputs(line.c_str(), stdout); return 0; }
    if (exists(st + "/rejected/" + f)) { unlink((st + "/pending/" + f).c_str()); return 0; }
    usleep(200000);
  }
  unlink((st + "/pending/" + f).c_str());
  return 0;
}

volatile sig_atomic_t g_stop = 0;
void on_sig(int) { g_stop = 1; }

int cmd_listen(const std::vector<std::string> &a) {
  int port = 2222;
  if (!a.empty()) { port = atoi(a[0].c_str()); if (port < 1 || port > 65535) { fprintf(stderr, "daemonarchy-debug: bad port %s\n", a[0].c_str()); return 64; } }
  if (geteuid() != 0 && !getenv("DAEMONARCHY_DEBUG_STATE")) { fprintf(stderr, "daemonarchy-debug: must be run as root\n"); return 1; }
  std::string st = state_dir();
  mkdirs(st, 0700);
  stop_listener(st);   // a new pairing starts with no approvals
  mkdirs(st + "/pending", 0700); mkdirs(st + "/approved", 0700); mkdirs(st + "/rejected", 0700);
  std::string key = ensure_host_key(st);
  std::ostringstream cfg;
  cfg << "Port " << port << "\nHostKey " << key << "\nPidFile " << st << "/sshd.pid\nAuthorizedKeysFile none\n"
      << "AuthorizedKeysCommand " << self_path() << " authorize %t %k %f\nAuthorizedKeysCommandUser root\n"
      << "PermitRootLogin prohibit-password\nPasswordAuthentication no\nKbdInteractiveAuthentication no\nPubkeyAuthentication yes\n"
      << "UsePAM no\nLoginGraceTime 90\nMaxAuthTries 3\nUseDNS no\n";
  spit(st + "/sshd_config", cfg.str(), 0600);
  if (run({"/usr/sbin/sshd", "-t", "-f", st + "/sshd_config"}) != 0) { fprintf(stderr, "daemonarchy-debug: the sshd configuration is not valid\n"); return 1; }
  pid_t pid = fork();
  if (pid == 0) {
    int lg = open((st + "/sshd.log").c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
    int nul = open("/dev/null", O_RDONLY);
    dup2(nul, 0); dup2(lg, 1); dup2(lg, 2);
    execl("/usr/sbin/sshd", "/usr/sbin/sshd", "-D", "-E", (st + "/sshd.log").c_str(), "-f", (st + "/sshd_config").c_str(), (char *)nullptr);
    _exit(127);
  }
  spit(st + "/port", std::to_string(port) + "\n");
  for (int i = 0; i < 50 && !exists(st + "/sshd.pid"); i++) usleep(100000);
  if (!listener_pid(st)) { fprintf(stderr, "daemonarchy-debug: sshd did not start; see %s/sshd.log\n", st.c_str()); return 1; }
  printf("\nRemote debug is listening. Give the agent one of these addresses:\n");
  show_addresses(port);
  printf("Server key: %s\n\n", host_fingerprint(key).c_str());
  printf("When the agent connects its key is shown here; type y to let it in. Press Enter at any time to stop and forget every approval.\n\n");
  fflush(stdout);
  signal(SIGINT, on_sig); signal(SIGTERM, on_sig);
  std::set<std::string> asked;
  while (!g_stop) {
    for (auto &f : list_dir(st + "/pending")) {
      if (asked.count(f)) continue;
      asked.insert(f);
      std::string rec = trim(slurp(st + "/pending/" + f));
      std::string fp = rec.substr(0, rec.find('\t'));
      printf("An agent presents the key %s. Let it in with a root shell? [y/N] ", rec.c_str());
      fflush(stdout);
      std::string ans;
      std::getline(std::cin, ans);
      if (!ans.empty() && (ans[0] == 'y' || ans[0] == 'Y')) { spit(st + "/approved/" + f, "approved\n"); printf("Approved %s.\n", fp.c_str()); }
      else { spit(st + "/rejected/" + f, "rejected\n"); printf("Rejected %s.\n", fp.c_str()); }
      fflush(stdout);
    }
    pollfd p{0, POLLIN, 0};
    if (poll(&p, 1, 300) > 0 && (p.revents & POLLIN)) {   // a bare Enter (or end of input on a closed console) ends the session
      std::string l;
      if (!std::getline(std::cin, l)) break;
      if (trim(l).empty()) break;
    }
    int stt;
    if (waitpid(pid, &stt, WNOHANG) == pid) { fprintf(stderr, "daemonarchy-debug: sshd ended; see %s/sshd.log\n", st.c_str()); break; }
  }
  stop_listener(st);
  printf("Remote debug stopped; every approval was discarded.\n");
  return 0;
}

int cmd_status() {
  std::string st = state_dir();
  pid_t p = listener_pid(st);
  if (!p) { printf("remote debug: not listening\n"); return 3; }
  printf("remote debug: listening on port %s", trim(slurp(st + "/port")).c_str());
  printf(", %zu approved key(s), %zu waiting\n", list_dir(st + "/approved").size(), list_dir(st + "/pending").size());
  return 0;
}

}  // namespace

int main(int argc, char **argv) {
  std::vector<std::string> a(argv + 1, argv + argc);
  if (a.empty() || a[0] == "help" || a[0] == "--help") {
    puts("usage: daemonarchy-debug listen [PORT] | status | unpair | stop\n"
         "  listen: start an ssh listener; an agent's key is let in only when you answer y at this console.\n"
         "  unpair, stop: end the listener and forget every approval.");
    return a.empty() ? 64 : 0;
  }
  std::string cmd = a[0];
  a.erase(a.begin());
  if (cmd == "listen") return cmd_listen(a);
  if (cmd == "authorize") return cmd_authorize(a);
  if (cmd == "status") return cmd_status();
  if (cmd == "unpair" || cmd == "stop") { stop_listener(state_dir()); puts("remote debug stopped; every approval was discarded"); return 0; }
  fprintf(stderr, "daemonarchy-debug: unknown command %s\n", cmd.c_str());
  return 64;
}
