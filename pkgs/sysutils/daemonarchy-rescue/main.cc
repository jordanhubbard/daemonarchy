// daemonarchy-rescue: the recovery console. Started by getty on the first console and the serial console (gettytab daemonarchy.Rescue, lo=this
// program, autologin root): when the login works it becomes login(1); when it does not (or `force` is set) it shows the menu.
//
//   daemonarchy-rescue [monitor]            what getty starts (also when invoked as "login")
//   daemonarchy-rescue menu                 the menu, from a shell
//   daemonarchy-rescue generations          list the boot entries (generations)
//   daemonarchy-rescue boot-generation FILE make FILE the default boot entry
//   daemonarchy-rescue bootenvs             list the boot environments
//   daemonarchy-rescue force on|off         show the menu at the next console start even though the login works
//   daemonarchy-rescue setup --target T [--account NAME ...]   the installer's step: start this console from getty in the system under T
//
// Listing is open. Every change goes through the menu, which asks for root's password first (checked here, not through login, because login may be
// what is broken); resetting a password is the exception: it is for a forgotten root password, so the console itself is the authority, as in
// single-user mode on a "secure" console.
#include <signal.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "rescue.h"

extern "C" char *crypt(const char *, const char *);

using namespace rescue;

namespace {

Env env;

void log_line(const std::string &m) {
  try {
    make_dirs(env.path("var/log"));
    FILE *f = fopen(env.path("var/log/daemonarchy-rescue.log").c_str(), "a");
    if (!f) return;
    char ts[32];
    time_t t = time(nullptr);
    strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%SZ", gmtime(&t));
    fprintf(f, "%s %s\n", ts, m.c_str());
    fclose(f);
  } catch (const Error &) {}
}

bool ask(const std::string &prompt, std::string *answer) {
  printf("%s", prompt.c_str());
  fflush(stdout);
  std::string l;
  if (!std::getline(std::cin, l)) return false;
  *answer = trim(l);
  return true;
}

bool confirm(const std::string &prompt) {
  std::string a;
  return ask(prompt + " [y/N] ", &a) && (a == "y" || a == "Y" || a == "yes");
}

bool read_secret(const std::string &prompt, std::string *out) {
  printf("%s", prompt.c_str());
  fflush(stdout);
  termios old{}, quiet{};
  bool tty = isatty(0) && tcgetattr(0, &old) == 0;
  if (tty) { quiet = old; quiet.c_lflag &= ~(tcflag_t)ECHO; tcsetattr(0, TCSANOW, &quiet); }
  std::string l;
  bool ok = (bool)std::getline(std::cin, l);
  if (tty) { tcsetattr(0, TCSANOW, &old); printf("\n"); }
  *out = l;
  return ok;
}

std::string crypt_with(const std::string &plain, const std::string &hash) {
  const char *r = crypt(plain.c_str(), hash.c_str());
  return r ? r : "";
}

bool authenticate() {
  static bool done = false;
  if (done) return true;
  std::string hash;
  for (auto &p : parse_master_passwd(slurp(env.path("etc/master.passwd")))) if (p.name == "root") hash = p.hash;
  if (hash.empty()) { done = true; return true; }   // root has no password: the console is the authority
  if (check_root_password(env, "", crypt_with) == Auth::Locked) {
    puts("root has no usable password (it is locked): choose \"Reset a password\" first.");
    return false;
  }
  for (int i = 0; i < 3; i++) {
    std::string pw;
    if (!read_secret("root password: ", &pw)) return false;
    if (check_root_password(env, pw, crypt_with) == Auth::Ok) { done = true; log_line("rescue: root authenticated"); return true; }
    sleep(1);
    puts("Wrong password.");
  }
  log_line("rescue: authentication failed three times");
  return false;
}

std::string capture(const std::vector<std::string> &argv) {
  std::string o;
  run(argv, "", &o);
  return o;
}

void shell() {
  pid_t pid = fork();
  if (pid == 0) {
    setenv("PATH", "/sbin:/bin:/usr/sbin:/usr/bin:/usr/local/sbin:/usr/local/bin", 1);
    execl("/bin/sh", "sh", "-i", (char *)nullptr);
    _exit(127);
  }
  int st;
  if (pid > 0) waitpid(pid, &st, 0);
  else puts("cannot start /bin/sh");
}

// ---- boot a generation or boot environment

void boot_menu() {
  std::vector<Generation> gens;
  try { gens = list_generations(env); } catch (const Error &e) { printf("Generations: %s\n", e.what()); }
  std::vector<BootEnv> bes = parse_boot_envs(capture({"bectl", "list", "-H"}));
  puts("\nGenerations (boot entries):");
  for (size_t i = 0; i < gens.size(); i++)
    printf("  g%zu. %s  [%s]%s%s%s\n", i + 1, gens[i].title.c_str(), gens[i].file.c_str(), gens[i].is_default ? "  <- default" : "",
           gens[i].interim ? "  (interim loader: reads the boot environment, not this entry)" : "", gens[i].usable ? "" : ("  UNUSABLE: " + gens[i].problem).c_str());
  puts("Boot environments:");
  for (size_t i = 0; i < bes.size(); i++)
    printf("  b%zu. %s%s%s\n", i + 1, bes[i].name.c_str(), bes[i].running() ? "  (running now)" : "", bes[i].next_boot() ? "  <- boots next" : "");
  if (gens.empty() && bes.empty()) { puts("Nothing to boot: no entries and no bectl."); return; }
  std::string c;
  if (!ask("Choose gN or bN (Enter: back): ", &c) || c.size() < 2) return;
  size_t n = (size_t)atoi(c.c_str() + 1);
  if (c[0] == 'g' && n >= 1 && n <= gens.size()) {
    try { select_generation(env, gens[n - 1].file); } catch (const Error &e) { printf("Not changed: %s\n", e.what()); return; }
    log_line("rescue: default boot entry is now " + gens[n - 1].file);
    printf("Default boot entry: %s\n", gens[n - 1].file.c_str());
  } else if (c[0] == 'b' && n >= 1 && n <= bes.size()) {
    const BootEnv &b = bes[n - 1];
    std::string mf = trim(capture({"kenv", "-q", "vfs.root.mountfrom"})), parent = pool_root_of(mf);
    bool permanent = confirm("Make " + b.name + " the permanent boot environment? (No: boot it once)");
    if (!b.running() && !parent.empty()) {
      // a copy of a boot environment still names the original as its root
      std::string mp = trim(capture({"bectl", "mount", b.name}));
      if (mp.empty()) { puts("Could not mount the boot environment to fix its root; not changed."); return; }
      std::string f = mp + "/boot/loader.conf.local";
      try { write_atomic(f, rewrite_mountfrom(slurp(f), parent + "/" + b.name)); } catch (const Error &e) { printf("%s\n", e.what()); }
      run({"bectl", "umount", b.name});
    }
    std::vector<std::string> a{"bectl", "activate"};
    if (!permanent) a.push_back("-t");
    a.push_back(b.name);
    if (run(a) != 0) { puts("bectl activate failed; not changed."); return; }
    log_line("rescue: boot environment " + b.name + (permanent ? " activated" : " activated for the next boot"));
    printf("Boot environment %s %s.\n", b.name.c_str(), permanent ? "is now the boot environment" : "boots once, next time");
  } else return;
  if (confirm("Reboot now?")) { sync(); run({"shutdown", "-r", "now"}); }
}

// ---- reset a password

void reset_password() {
  std::vector<std::string> acc = resettable_accounts(env);
  if (acc.empty()) { puts("No accounts found in /etc/master.passwd."); return; }
  puts("\nAccounts:");
  for (size_t i = 0; i < acc.size(); i++) printf("  %zu. %s\n", i + 1, acc[i].c_str());
  std::string c;
  if (!ask("Choose (Enter: back): ", &c) || c.empty()) return;
  size_t n = (size_t)atoi(c.c_str());
  if (n < 1 || n > acc.size()) return;
  std::string a, b;
  if (!read_secret("New password for " + acc[n - 1] + ": ", &a) || a.empty() || !read_secret("Again: ", &b)) return;
  if (a != b) { puts("The passwords differ; not changed."); return; }
  if (run({"pw", "usermod", acc[n - 1], "-h", "0"}, a + "\n") != 0) { puts("pw failed; the password is not changed."); return; }
  run({"pw", "usermod", acc[n - 1], "-p", "0"});   // no expiry carried over
  log_line("rescue: password reset for " + acc[n - 1]);
  printf("The password of %s is changed.\n", acc[n - 1].c_str());
}

void network() {
  std::string ifs = trim(capture({"ifconfig", "-l"}));
  printf("\nInterfaces: %s\n", ifs.c_str());
  std::string i;
  if (!ask("Bring up with DHCP which interface (Enter: just show addresses): ", &i)) return;
  if (!i.empty()) {
    if (i.find_first_of(" /;&|$`") != std::string::npos) { puts("Not an interface name."); return; }
    if (run({"dhclient", i}) != 0) puts("dhclient did not get an address.");
  }
  run({"ifconfig", "-a", "inet"});
}

void logs() {
  puts("=== rescue log (last 20 lines) ===");
  run({"tail", "-n", "20", env.path("var/log/daemonarchy-rescue.log")});
  puts("=== kernel messages (last 60 lines) ===");
  std::string d = capture({"dmesg", "-a"});
  std::vector<std::string> ls;
  size_t s0 = 0;
  while (s0 < d.size()) { size_t e = d.find('\n', s0); if (e == std::string::npos) e = d.size(); ls.push_back(d.substr(s0, e - s0)); s0 = e + 1; }
  for (size_t i = ls.size() > 60 ? ls.size() - 60 : 0; i < ls.size(); i++) puts(ls[i].c_str());
}

void record_reason(const std::vector<std::string> &why) {
  std::string m = "rescue menu: ";
  for (auto &w : why) m += w + "; ";
  log_line(m);
  try {
    make_dirs(env.path("var/db/daemonarchy/rescue"), 0700);
    write_atomic(env.path("var/db/daemonarchy/rescue/kernel.log"), capture({"dmesg", "-a"}), 0600);
  } catch (const Error &) {}
}

// Returns true when the menu was left to try the login (the caller re-checks); false at end of input.
bool menu(bool show_reason) {
  signal(SIGINT, SIG_IGN);
  for (;;) {
    std::vector<std::string> why = login_problems(env);
    if (show_reason) {
      if (why.empty() && forced(env)) puts("\nThe recovery menu was requested (daemonarchy-rescue force off to stop).");
      for (auto &w : why) printf("\n  Login unavailable: %s", w.c_str());
      puts("");
    }
    puts("Daemonarchy rescue\n"
         "  1. Boot an older generation or boot environment\n"
         "  2. Reset a password\n"
         "  3. Open a root shell\n"
         "  4. Network\n"
         "  5. Remote debugging (daemonarchy-debug listen)\n"
         "  6. View logs\n"
         "  7. Try the login again\n"
         "  8. Reboot");
    std::string c;
    if (!ask("Choose [1-8]: ", &c)) return false;
    if (c == "2") reset_password();
    else if (c == "6") logs();
    else if (c == "7") return true;
    else if (c >= "1" && c <= "8" && c.size() == 1) {
      if (!authenticate()) continue;
      if (c == "1") boot_menu();
      else if (c == "3") { log_line("rescue: root shell"); shell(); }
      else if (c == "4") network();
      else if (c == "5") run({"daemonarchy-debug", "listen"});
      else if (c == "8") { sync(); run({"shutdown", "-r", "now"}); }
    }
  }
}

int monitor() {
  for (;;) {
    std::vector<std::string> why = login_problems(env);
    if (why.empty() && !forced(env)) {
      execl("/usr/bin/login", "login", (char *)nullptr);
      why.push_back(std::string("/usr/bin/login could not be started: ") + strerror(errno));
    }
    record_reason(why);
    if (!menu(true)) { sleep(5); return 1; }   // end of input: getty's session ends and init starts it again
  }
}

int cmd_setup(const std::vector<std::string> &a) {
  std::string target;
  std::vector<std::string> accounts{"root"};
  for (size_t i = 0; i < a.size(); i++) {
    if (a[i] == "--target" && i + 1 < a.size()) target = a[++i];
    else if (a[i] == "--account" && i + 1 < a.size()) accounts.push_back(a[++i]);
    else { fprintf(stderr, "daemonarchy-rescue setup: unknown argument %s\n", a[i].c_str()); return 2; }
  }
  if (target.empty()) { fputs("daemonarchy-rescue setup: --target is required\n", stderr); return 2; }
  Env t;
  t.root = target;
  try { setup_target(t, accounts); } catch (const Error &e) { fprintf(stderr, "daemonarchy-rescue setup: %s\n", e.what()); return 1; }
  printf("recovery console set up in %s (accounts: root%s)\n", target.c_str(), accounts.size() > 1 ? " and the installed users" : "");
  return 0;
}

}  // namespace

int main(int argc, char **argv) {
  if (const char *r = getenv("DAEMONARCHY_RESCUE_ROOT")) if (*r) env.root = r;
  std::string self = argv[0];
  self = self.substr(self.rfind('/') == std::string::npos ? 0 : self.rfind('/') + 1);
  std::string cmd = self == "login" ? "monitor" : argc > 1 ? argv[1] : "monitor";
  std::vector<std::string> a;
  for (int i = 2; i < argc; i++) a.push_back(argv[i]);
  if (cmd == "monitor") return monitor();
  if (cmd == "setup") return cmd_setup(a);
  if (geteuid() != 0 && cmd != "generations" && cmd != "bootenvs") { fputs("daemonarchy-rescue: run as root\n", stderr); return 1; }
  if (cmd == "menu") { menu(false); return 0; }
  if (cmd == "generations") {
    try {
      for (auto &g : list_generations(env))
        printf("%s\t%s\t%s%s\n", g.file.c_str(), g.title.c_str(), g.is_default ? "default" : "-", g.usable ? "" : ("\tunusable: " + g.problem).c_str());
    } catch (const Error &e) { fprintf(stderr, "%s\n", e.what()); return 1; }
    return 0;
  }
  if (cmd == "boot-generation" && a.size() == 1) {
    try { select_generation(env, a[0]); } catch (const Error &e) { fprintf(stderr, "%s\n", e.what()); return 1; }
    log_line("rescue: default boot entry is now " + a[0]);
    return 0;
  }
  if (cmd == "bootenvs") { fputs(capture({"bectl", "list", "-H"}).c_str(), stdout); return 0; }
  if (cmd == "force" && a.size() == 1 && (a[0] == "on" || a[0] == "off")) {
    try { set_forced(env, a[0] == "on"); } catch (const Error &e) { fprintf(stderr, "%s\n", e.what()); return 1; }
    return 0;
  }
  fputs("usage: daemonarchy-rescue [monitor | menu | generations | boot-generation FILE | bootenvs | force on|off | setup --target T [--account NAME]...]\n", stderr);
  return 2;
}
