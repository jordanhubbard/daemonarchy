// daemonarchy-live: the installer medium's console session. getty starts it as the login program of the console (gettytab "live", autologin as root).
//
// It runs the installer (`daemonarchy-install interactive --bsddialog`, the work and the dialogs are the installer's) and owns what happens around it:
//  - on a vt console it moves the user to its own terminal (ttyv1) so that the messages other writers send to the console terminal (ttyv0, where
//    /dev/console is) cannot be drawn over the screens; the serial console has one terminal only (the kernel messages are muted at boot, see loader.conf);
//  - the installer's exit status decides what is said: 0 is INSTALL SUCCEEDED and a restart (only after Enter, so that the medium can be removed first),
//    anything else is INSTALL FAILED with its status and a menu: try again, a shell, remote debugging (`daemonarchy-debug listen`), restart;
//  - Ctrl-C while the installer runs leaves it for a shell, as it always did.
// Nothing here says "installed" for anything but an installer that exited 0.
#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __FreeBSD__
#include <sys/consio.h>
#endif

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

volatile sig_atomic_t g_int = 0;
void on_int(int) { g_int = 1; }

int run(const std::vector<std::string> &argv, std::string *out = nullptr, bool dialog = false) {
  int p[2] = {-1, -1};
  if (out && pipe(p) != 0) return -1;
  fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    signal(SIGINT, SIG_DFL);
    if (out) {
      if (dialog) { close(p[0]); if (p[1] != 3) { dup2(p[1], 3); close(p[1]); } }   // bsddialog draws on stdout; the answer comes back on fd 3
      else { dup2(p[1], 1); close(p[0]); close(p[1]); }
    }
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  if (out) {
    close(p[1]);
    char b[1024];
    ssize_t n;
    out->clear();
    while ((n = read(p[0], b, sizeof b)) > 0 || (n < 0 && errno == EINTR)) if (n > 0) out->append(b, (size_t)n);
    close(p[0]);
  }
  int st = 0;
  while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
    if (g_int) kill(pid, SIGINT);
  }
  return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
}

[[noreturn]] void shell() {
  puts("\nA shell. `reboot` restarts; `daemonarchy-debug listen` opens remote debugging; `daemonarchy-live` starts the installer session again.");
  execl("/bin/sh", "sh", (char *)nullptr);
  _exit(127);
}

void own_terminal() {
#ifdef __FreeBSD__
  const char *t = ttyname(0);
  if (t && strncmp(t, "/dev/ttyv", 9) == 0 && t[9] >= '0' && t[9] <= '9') {
    int vt = atoi(t + 9) + 1;
    ioctl(0, VT_ACTIVATE, vt);
  }
#endif
}

// A drive labelled CIDATA (MS-DOS, ISO 9660 or UFS: the cloud-init NoCloud label) holds daemonarchy-install.conf: the install then asks nothing.
bool cidata_present() {
  for (const char *p : {"/dev/msdosfs/CIDATA", "/dev/iso9660/CIDATA", "/dev/ufs/CIDATA", "/dev/gpt/CIDATA"}) if (access(p, F_OK) == 0) return true;
  return false;
}

std::string menu(const std::string &text, const std::vector<std::pair<std::string, std::string>> &items) {
  std::vector<std::string> a = {"bsddialog", "--output-fd", "3", "--menu", text, "0", "0", std::to_string(items.size())};
  for (auto &i : items) { a.push_back(i.first); a.push_back(i.second); }
  std::string out;
  if (run(a, &out, true) != 0) return "";
  while (!out.empty() && isspace((unsigned char)out.back())) out.pop_back();
  return out;
}

// The network comes up before the installer (it fetches nothing today, but the source tree, the debug link and the installer's own sources need it): first the
// automatic bring-up (DHCP on whatever has a link); when that finds nothing, daemonarchy-net's screens (wired, USB tethering, Wi-Fi with scan and WPA2/WPA3, a static
// address, the country prompt). The serial console gets the plain prompts, the screen the dialogs.
void network(bool ask_always = false) {
  if (!ask_always && run({"daemonarchy-net", "up"}) == 0) return;
  const char *t = ttyname(0);
  bool serial = t && strncmp(t, "/dev/ttyu", 9) == 0;
  run({"daemonarchy-net", "up", "--interactive", serial ? "--plain" : "--bsddialog"});
}

}  // namespace

// `daemonarchy-live --ttys`, run by rc before init starts the terminals: /etc/ttys for the terminals this machine has. A machine without a framebuffer (a
// headless board, QEMU without a display device) has no ttyv*: a getty on each would fail and be respawned every 30 seconds, and init's messages about it
// would be drawn over the installer's dialogs. The installer then runs on the serial terminal; with neither kind, on the console device itself.
int write_ttys() {
  bool vt = access("/dev/ttyv0", F_OK) == 0, serial = access("/dev/ttyu0", F_OK) == 0;
  std::string t =
      "# Written at boot by daemonarchy-live --ttys: only the terminals this machine has run a getty.\n"
      "console\t";
  t += (vt || serial) ? "none\t\t\t\tunknown\toff\tsecure\n" : "\"/usr/libexec/getty live\"\tvt100\ton\tsecure\n";
  if (vt) t += "ttyv0\t\"/usr/libexec/getty liveshell\"\txterm\ton\tsecure\nttyv1\t\"/usr/libexec/getty live\"\txterm\ton\tsecure\n";
  if (serial) t += "ttyu0\t\"/usr/libexec/getty live\"\tvt100\ton\tsecure\n";
  FILE *f = fopen("/etc/ttys", "w");
  if (!f) return 1;
  fputs(t.c_str(), f);
  fclose(f);
  return 0;
}

int main(int argc, char **argv) {
#ifndef LIVE_SHELL_ONLY
  if (argc > 1 && strcmp(argv[1], "--ttys") == 0) return write_ttys();
#else
  (void)argc; (void)argv;
#endif
#ifdef LIVE_SHELL_ONLY
  // the second console terminal of the medium: a root shell, nothing else (gettytab "liveshell")
  setenv("PATH", "/sbin:/bin:/usr/sbin:/usr/bin:/usr/local/sbin:/usr/local/bin", 1);
  shell();
#endif
  setenv("PATH", "/sbin:/bin:/usr/sbin:/usr/bin:/usr/local/sbin:/usr/local/bin", 1);
  if (!getenv("TERM") || !*getenv("TERM")) setenv("TERM", "vt100", 1);
  run({"mount", "-u", "-o", "rw", "/"});
  run({"ifconfig", "lo0", "inet", "127.0.0.1", "netmask", "255.0.0.0", "up"});
  own_terminal();
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = on_int;   // no SA_RESTART: a wait is interrupted and the child told
  sigaction(SIGINT, &sa, nullptr);
  network();
  for (;;) {
    g_int = 0;
    bool unattended = cidata_present();
    if (unattended) puts("\nA drive labelled CIDATA is present: its daemonarchy-install.conf answers every question and the installation starts by itself.\n");
    fflush(stdout);
    // --answers auto: the CIDATA drive when there is one (an unreadable one stops the install: it does not fall back to asking), else the screens
    int rc = run({"daemonarchy-install", "interactive", "--bsddialog", "--answers", "auto", "--medium", "/", "--source", "/usr/local/share/daemonarchy-installer/dist", "--allow-unsigned-dev"});
    if (g_int) shell();
    if (rc == 0 && unattended) {   // nobody is at the console: the machine restarts into the installed system by itself (the firmware boots it first)
      printf("\nINSTALL SUCCEEDED (unattended, answers from the CIDATA drive). Restarting in 10 seconds.\n");
      fflush(stdout);
      sleep(10);
      execlp("reboot", "reboot", (char *)nullptr);
      shell();
    }
    if (rc == 0) {
      printf("\nINSTALL SUCCEEDED. Remove the installation medium, then press Enter to restart.\n");
      fflush(stdout);
      char b[64];
      if (!fgets(b, sizeof b, stdin)) {}
      execlp("reboot", "reboot", (char *)nullptr);
      shell();
    }
    printf("\nINSTALL FAILED: daemonarchy-install exited with status %d. The log is /var/log/daemonarchy-install.log.\n", rc);
    fflush(stdout);
    std::string c = menu("The installation did not finish (status " + std::to_string(rc) + "). Nothing on the disk is a usable system. What now?",
                         {{"retry", "Try the installation again"}, {"network", "Set up the network (wired, Wi-Fi, USB tethering, static address)"},
                          {"shell", "Open a shell"}, {"debug", "Remote debugging: send the failure bundle, then let an agent in"}, {"restart", "Restart the machine"}});
    if (c == "retry") continue;
    if (c == "network") { network(true); continue; }
    if (c == "debug") {
      run({"daemonarchy-debug", "bundle", "--send"});   // the log, trace and inventory of the failed install, to the agent's side when one is paired
      run({"daemonarchy-debug", "listen"});
      continue;
    }
    if (c == "restart") { execlp("reboot", "reboot", (char *)nullptr); }
    shell();
  }
}
