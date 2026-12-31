// Configurator and first-boot acceptance under QEMU/OVMF (slice B of docs/roadmap/installer-port-inventory-20261227.md).
//
//   configurator --image IMAGE.img --work DIR --mode interview|unattended [--disk auto|nda1] [--qemu qemu-system-x86_64]
//
// interview:  the medium is booted read-only (snapshot) with one blank 24 GiB target disk; the interview's screens are answered one by one (keyboard
//             with the live try-out, language, time zone, account, host name, DHCP, disk, swap, confirmation, sources, reports, review).
// unattended: the same medium, a second small disk labelled CIDATA with a daemonarchy-install.conf, and nobody to answer.
// Either way the installed disk is then booted alone and its first boot is read: the welcome on the console, then a login as the new account and
// the files the first boot wrote. Every disk is a file; nothing touches a real disk or a USB device. Needs qemu-system-x86_64, OVMF, mkfs.vfat and
// mtools on the host. Manual, like acceptance (tests/installer-media/BUILD.bazel).
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>
using Clock = std::chrono::steady_clock;
using Argv = std::vector<std::string>;
static const char *CODE = "/usr/share/OVMF/OVMF_CODE_4M.fd", *VARS = "/usr/share/OVMF/OVMF_VARS_4M.fd";
static std::ofstream g_log;
static int g_fail = 0;
static void say(const std::string &m) { std::cout << m << std::endl; if (g_log) g_log << m << std::endl; }
static void check(bool ok, const std::string &what) { say(std::string(ok ? "ok:   " : "FAIL: ") + what); if (!ok) g_fail++; }
[[noreturn]] static void die(const std::string &m) { say("ERROR: " + m); exit(2); }
static int run(const Argv &argv) {
  fflush(nullptr);
  pid_t pid = fork();
  if (pid == 0) {
    int n = open("/dev/null", O_WRONLY); dup2(n, 1); dup2(n, 2);
    std::vector<char *> a; for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str())); a.push_back(nullptr);
    execvp(a[0], a.data()); _exit(127);
  }
  int st = 0; waitpid(pid, &st, 0); return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
static void must(const Argv &a) { if (run(a) != 0) { std::string s; for (auto &x : a) s += x + " "; die("failed: " + s); } }

struct Machine {
  pid_t pid = -1; int fd = -1; std::string buf;
  Machine(const std::string &nvram, const std::vector<std::pair<std::string, bool>> &disks, const std::string &log, const std::string &sock, const std::string &qemu) {
    unlink(sock.c_str());
    Argv a = {qemu, "-machine", "q35", "-accel", "tcg", "-cpu", "Nehalem", "-m", "6144", "-smp", "4",
              "-drive", std::string("if=pflash,format=raw,readonly=on,file=") + CODE, "-drive", "if=pflash,format=raw,file=" + nvram};
    for (size_t i = 0; i < disks.size(); i++)
      a.insert(a.end(), {"-drive", "file=" + disks[i].first + ",format=raw,if=none,id=d" + std::to_string(i) + (disks[i].second ? ",snapshot=on" : ""), "-device", "nvme,drive=d" + std::to_string(i) + ",serial=disk" + std::to_string(i)});
    a.insert(a.end(), {"-netdev", "user,id=n0", "-device", "e1000,netdev=n0", "-display", "none", "-chardev", "socket,id=s0,path=" + sock + ",server=on,wait=off,logfile=" + log, "-serial", "chardev:s0", "-monitor", "none", "-no-reboot"});
    pid = fork();
    if (pid == 0) { int n = open("/dev/null", O_RDWR); dup2(n, 0); dup2(n, 1); dup2(n, 2); std::vector<char *> v; for (auto &s : a) v.push_back(const_cast<char *>(s.c_str())); v.push_back(nullptr); execvp(v[0], v.data()); _exit(127); }
    for (int i = 0; i < 100 && fd < 0; i++) {
      int s = socket(AF_UNIX, SOCK_STREAM, 0); sockaddr_un u{}; u.sun_family = AF_UNIX; strncpy(u.sun_path, sock.c_str(), sizeof u.sun_path - 1);
      if (connect(s, (sockaddr *)&u, sizeof u) == 0) { fd = s; break; }
      close(s); usleep(200000);
    }
    if (fd < 0) die("no serial socket");
    fcntl(fd, F_SETFL, O_NONBLOCK);
  }
  bool alive() { int st; return pid > 0 && waitpid(pid, &st, WNOHANG) == 0; }
  void pump(double secs) {
    auto end = Clock::now() + std::chrono::milliseconds((int)(secs * 1000));
    while (Clock::now() < end) { pollfd p{fd, POLLIN, 0}; if (poll(&p, 1, 100) > 0) { char b[65536]; ssize_t n = read(fd, b, sizeof b); if (n > 0) buf.append(b, (size_t)n); else if (n == 0) return; } }
  }
  void send(const std::string &s, double delay = 1.5) { if (write(fd, s.data(), s.size()) < 0) {} pump(delay); }
  void stop() { if (pid > 0) { kill(pid, SIGTERM); int st; waitpid(pid, &st, 0); pid = -1; } if (fd >= 0) { close(fd); fd = -1; } }
  ~Machine() { stop(); }
};
static std::string rendered(const std::string &raw) {
  static const std::regex esc("\x1b(\\[[0-9;?=]*[A-Za-z]|\\([0B])");
  std::string t; for (char c : raw) if (c != '\r') t += c;
  return std::regex_replace(t, esc, "");
}
static bool found(const std::string &t, const std::string &re, size_t from = 0) { return from <= t.size() && std::regex_search(t.begin() + from, t.end(), std::regex(re)); }

// wait until `re` shows after `mark` in the console text; returns the new mark (end of text) or npos on timeout
// Patterns are short: the screens wrap long text at the screen's width, so a phrase can be split across two lines.
static size_t wait_after(Machine &m, size_t mark, const std::string &re, double timeout, std::string *snippet = nullptr) {
  auto start = Clock::now(), end = start + std::chrono::milliseconds((long long)(timeout * 1000));
  while (Clock::now() < end && m.alive()) {
    m.pump(1.0);
    std::string t = rendered(m.buf);
    if (found(t, re, std::min(mark, t.size()))) { if (snippet) *snippet = t.substr(std::min(mark, t.size())); return t.size(); }
  }
  say("gave up on '" + re + "' after " + std::to_string(std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - start).count()) + " s, machine " + (m.alive() ? "alive" : "gone"));
  return std::string::npos;
}

int main(int argc, char **argv) {
  std::string image, work, mode = "interview", qemu = "qemu-system-x86_64", disk_answer = "auto";
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--image") image = argv[++i]; else if (a == "--work") work = argv[++i]; else if (a == "--mode") mode = argv[++i]; else if (a == "--qemu") qemu = argv[++i]; else if (a == "--disk") disk_answer = argv[++i];   // disk= of the answers file: auto, or a name
  }
  if (image.empty() || work.empty()) die("usage: drv --image IMG --work DIR --mode interview|unattended");
  must({"rm", "-rf", work}); must({"mkdir", "-p", work});
  g_log.open(work + "/drv.log");
  std::string nv = work + "/vars.fd", target = work + "/target.img", cidata = work + "/cidata.img";
  must({"cp", VARS, nv});
  must({"truncate", "-s", "24G", target});
  std::vector<std::pair<std::string, bool>> disks = {{image, true}, {target, false}};
  const std::string PW = "correct horse battery";
  if (mode == "unattended") {
    must({"truncate", "-s", "16M", cidata});
    must({"mkfs.vfat", "-F", "12", "-n", "CIDATA", cidata});
    std::ofstream(work + "/daemonarchy-install.conf") << "disk=" << disk_answer << "\nusername=tester\npassword=" << PW << "\nhostname=cibox\nkeyboard=de\nlocale=de_DE.UTF-8\ntimezone=Europe/Berlin\nswap_mib=2048\nssh_enable=true\nwifi_ssid=Ignored\n";
    must({"mcopy", "-i", cidata, work + "/daemonarchy-install.conf", "::/daemonarchy-install.conf"});
    disks.push_back({cidata, false});
  }
  {
    Machine m(nv, disks, work + "/stage1.log", work + "/s1.sock", qemu);
    size_t mark = 0;
    std::string snip;
    auto step = [&](const std::string &name, const std::string &re, const std::string &keys, double delay = 2.5, double timeout = 900) {
      size_t n = wait_after(m, mark, re, timeout, &snip);
      if (n == std::string::npos) { say("FAIL: no screen matching '" + re + "' for step " + name); say(rendered(m.buf).substr(rendered(m.buf).size() > 1500 ? rendered(m.buf).size() - 1500 : 0)); exit(1); }
      say("ok: screen '" + name + "'");
      mark = n;
      if (!keys.empty()) m.send(keys, delay);
    };
    const std::string ENTER = "\r", DOWN = "\x1bOB";
    if (mode == "interview") {
      step("welcome", "Press Enter to begin", ENTER);
      step("profile", "Using Daemonarchy Base|Daemonarchy Base", ENTER);
      step("unsigned notice", "NOT SIGNED", ENTER);
      step("keyboard", "Keyboard layout", DOWN + DOWN + DOWN + DOWN + DOWN + ENTER);   // five down from English (US); the choice is read back from the saved answers
      // no "Try the layout" screen: the serial console is not a vt(4) console, so the live try-out is not offered (it is the laptop's check)
      step("language", "Language and locale", ENTER);
      step("region", "Time zone: where are you", ENTER);
      step("zone", "Time zone in", ENTER);
      step("account", "Your account name", "tester\r");
      step("fullname", "Your full name", "Test User\r");
      step("password", "Password for tester", PW + "\r");
      step("again", "Again", PW + "\r");
      step("root same", "Use the same password", ENTER);
      step("ssh key", "SSH public key", ENTER);
      step("ssh on", "Turn on SSH logins", ENTER);
      step("hostname", "Host name", ENTER);   // the suggestion: the account and the machine (QEMU is "vm"): tester-vm
      step("dhcp", "Use DHCP", ENTER);
      step("disk", "WHOLE DISK", ENTER);
      step("swap", "Swap space on", ENTER);
      step("summary", "Disk [a-z0-9]+: ", ENTER);
      step("confirm", "Type the disk name \\((\\w+)\\)", "");
      std::smatch sm; std::string t = rendered(m.buf);
      std::regex r("Type the disk name \\((\\w+)\\)"); std::string disk = "nda1";
      for (std::sregex_iterator it(t.begin(), t.end(), r), e; it != e; ++it) disk = (*it)[1];
      m.send(disk + "\r", 2.5);
      step("sources", "Install daemonarchy", ENTER);
      step("privacy", "Daemonarchy can help", ENTER);
      step("reports", "Offer to file", ENTER);
      step("reports2", "Also offer", ENTER);
      step("review", "Review your", ENTER);
      step("done", "Daemonarchy was installed", ENTER, 2.5, 3600);   // the installer's own success screen
    }
    if (mode == "unattended") {
      // The live session does not pass --answers yet (slice A's file), so leave it with Ctrl-C (it gives a shell) and run the installer as it will be run.
      step("profile", "Using Daemonarchy Base|Daemonarchy Base", "\x03", 3);
      m.send("\r", 3);
      m.send("daemonarchy-install interactive --answers cidata --medium / --source /usr/local/share/daemonarchy-installer/dist --allow-unsigned-dev; echo END-$?\r", 5);
    }
    // the install runs; the success screen and the line the live session reads
    size_t n = wait_after(m, mark, "INSTALL SUCCEEDED|INSTALL FAILED", 3600, &snip);
    if (n == std::string::npos) { say("FAIL: the installer did not finish"); return 1; }
    if (found(snip, "INSTALL FAILED")) { say("FAIL: INSTALL FAILED"); say(snip.substr(snip.size() > 3000 ? snip.size() - 3000 : 0)); return 1; }
    say("ok: INSTALL SUCCEEDED");
    // the screens' text, for the record
    std::ofstream(work + "/stage1.rendered") << rendered(m.buf);
  }
  // stage 2: the installed disk alone; its first boot
  {
    Machine m(nv, {{target, false}}, work + "/stage2.log", work + "/s2.sock", qemu);
    std::string snip;
    size_t n = wait_after(m, 0, "login:", 1500, &snip);
    if (n == std::string::npos) { say("FAIL: the installed system did not reach a login prompt"); std::ofstream(work + "/stage2.rendered") << rendered(m.buf); return 1; }
    say("ok: login prompt");
    std::string boot = rendered(m.buf);
    std::ofstream(work + "/stage2.rendered") << boot;
    check(found(boot, "Welcome to Daemonarchy"), "the first-boot welcome is on the console");
    m.send("tester\r", 2); m.send(PW + "\r", 4);
    m.send("echo MARK1; hostname; grep -h . /etc/rc.conf.local; grep -h lang= /etc/login.conf; ls -l /var/db/daemonarchy; echo MARK2\r", 4);
    m.pump(6);
    std::string t = rendered(m.buf);
    say("---- session ----");
    size_t a = t.rfind("MARK1");
    std::string out = a == std::string::npos ? "" : t.substr(a);
    say(out.empty() ? "(no output)" : out);
    check(found(out, mode == "unattended" ? "cibox" : "tester-vm"), "the host name is the one asked for (unattended) or the suggested one (interview)");
    // the interview leaves ssh at its default (off, no key was given); the answers file asks for it
    check(found(out, "sshd_enable=\"YES\"") == (mode == "unattended"), mode == "unattended" ? "ssh was turned on at the first boot, as the answers asked" : "ssh stayed off, the screen's default");
    if (mode == "interview") check(found(out, "keymap=\"be.kbd\""), "the layout picked on the keyboard screen (five down from English (US): Belgian) is the console keymap");
    check(found(out, "daemonarchy_first_boot_enable=\"YES\""), "the first-boot service is enabled");
    check(found(out, "first-boot.done"), "the answers were consumed (first-boot.done exists)");
    if (mode == "unattended") {
      check(found(out, "keymap=\"de.kbd\""), "the keyboard layout from the answers file is the console keymap");
      check(found(out, "lang=de_DE.UTF-8"), "the locale from the answers file is in the login classes");
    }
  }
  say(g_fail ? "RESULT: FAIL" : "RESULT: PASS");
  return g_fail ? 1 : 0;
}
