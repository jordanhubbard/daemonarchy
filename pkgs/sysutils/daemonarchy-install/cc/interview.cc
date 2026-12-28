#include "interview.h"

#include "inventory.h"
#include "pkgs/sysutils/daemonarchy-first-boot/chime.h"
#include "screens.h"

#include <fcntl.h>
#include <cerrno>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <cstdio>
#include <iostream>
#include <algorithm>
#include <pwd.h>
#include <regex>

namespace dinst {

const char *const PRIVACY =
    "Daemonarchy can help improve the system by filing a GitHub issue when something goes wrong, or when a hardware platform installs\n"
    "well. Nothing is ever sent without your confirmation of each report, and reports are filed with YOUR GitHub account: until you\n"
    "sign in to GitHub they wait in a review queue on this computer. Every report is stripped of personal information first (your\n"
    "name, host name, user names, paths, addresses, serial numbers and the like) and shows only hardware and software identifiers, versions and\n"
    "error details; you can read it before it is sent. You can change these choices at any time.";

namespace {
std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::string lower(std::string s) {
  for (auto &c : s) c = (char)tolower((unsigned char)c);
  return s;
}
bool all_digits(const std::string &s) { return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos; }

std::string console_secret(const std::string &prompt) {
  fputs((prompt + ": ").c_str(), stderr);
  struct termios old, quiet;
  bool tty = tcgetattr(0, &old) == 0;
  if (tty) {
    quiet = old;
    quiet.c_lflag &= ~(tcflag_t)ECHO;
    tcsetattr(0, TCSAFLUSH, &quiet);
  }
  std::string line;
  std::getline(std::cin, line);
  if (tty) tcsetattr(0, TCSAFLUSH, &old);
  fputs("\n", stderr);
  if (std::cin.eof() && line.empty()) throw Cancelled("end of input");
  return line;
}
}  // namespace

int run_capture(const std::vector<std::string> &argv, const std::string *input, std::string *out) {
  int outp[2], inp[2] = {-1, -1};
  if (pipe(outp) != 0) return -1;
  if (input && pipe(inp) != 0) { close(outp[0]); close(outp[1]); return -1; }
  fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    dup2(outp[1], 1);
    close(outp[0]); close(outp[1]);
    if (input) { dup2(inp[0], 0); close(inp[0]); close(inp[1]); }
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(outp[1]);
  if (input) {
    close(inp[0]);
    size_t off = 0;
    while (off < input->size()) {
      ssize_t n = write(inp[1], input->data() + off, input->size() - off);
      if (n <= 0) break;
      off += (size_t)n;
    }
    close(inp[1]);
  }
  char buf[4096];
  ssize_t n;
  std::string got;
  while ((n = read(outp[0], buf, sizeof buf)) > 0) got.append(buf, (size_t)n);
  close(outp[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  if (out) *out = got;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

// bsddialog draws its screen with curses on its standard output, so that must be the terminal; the answer comes back on fd 3 (--output-fd 3,
// in place of the "--stdout" the prompter asks for). Run with the standard output captured, as run_capture does, nothing is ever drawn.
static int run_dialog(const std::vector<std::string> &argv, std::string *out) {
  int p[2];
  if (pipe(p) != 0) return -1;
  fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) { close(p[0]); close(p[1]); return -1; }
  if (pid == 0) {
    close(p[0]);
    if (p[1] != 3) { dup2(p[1], 3); close(p[1]); }
    std::vector<std::string> real;
    for (auto &s : argv) {
      if (s == "--stdout") { real.push_back("--output-fd"); real.push_back("3"); }
      else real.push_back(s);
    }
    std::vector<char *> a;
    for (auto &s : real) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(p[1]);
  char buf[4096];
  ssize_t n;
  std::string got;
  while ((n = read(p[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR)) if (n > 0) got.append(buf, (size_t)n);
  close(p[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  if (out) *out = got;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

// Run argv with the terminal as it is (charm draws on its standard output); its status, 127 when it cannot be run.
static int run_on_terminal(const std::vector<std::string> &argv) {
  fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) return 127;
  if (pid == 0) {
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  int st = 0;
  waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : 127;
}

std::string hash_password(const std::string &password, const HashRun &run) {
  std::vector<std::string> argv = {"openssl", "passwd", "-6", "-stdin"};
  std::string input = password + "\n", h;
  if (run) h = run(argv, input);
  else {
    std::string out;
    if (run_capture(argv, &input, &out) != 0) throw std::runtime_error("openssl passwd failed");
    h = out;
  }
  h = trim(h);
  if (!std::regex_match(h, std::regex("\\$[0-9a-z]+\\$[./A-Za-z0-9$,=+-]+"))) throw std::runtime_error("openssl returned something that is not a crypt hash");
  return h;
}

PlainPrompter::PlainPrompter(std::istream *in, std::ostream *out, Secret secret)
    : in_(in ? in : &std::cin), out_(out ? out : &std::cout), secret_(secret ? secret : Secret(console_secret)) {}

void PlainPrompter::say(const std::string &text) { *out_ << text << "\n"; }

void PlainPrompter::step(int n, int total, const std::string &title) {
  back_ = n > 1;
  *out_ << "\n== " << n << "/" << total << ": " << title << (back_ ? "  (< goes back)" : "") << " ==\n";
}

std::string PlainPrompter::ask(const std::string &prompt, const std::string &def) {
  *out_ << prompt << (def.empty() ? "" : " [" + def + "]") << ": " << std::flush;
  std::string line;
  if (!std::getline(*in_, line)) throw Cancelled("end of input");
  line = trim(line);
  if (back_ && line == "<") throw GoBack();
  return line.empty() ? def : line;
}

std::string PlainPrompter::password(const std::string &prompt) { return secret_(prompt); }

bool PlainPrompter::yesno(const std::string &prompt, bool def) {
  std::string a = lower(ask(prompt + " (" + (def ? "Y/n" : "y/N") + ")"));
  return a.empty() ? def : a[0] == 'y';
}

std::string PlainPrompter::choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) {
  return choose_from(prompt, items, items.empty() ? "" : items[0].first);
}

std::string PlainPrompter::choose_from(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items, const std::string &def) {
  size_t dflt = 0;
  for (size_t n = 0; n < items.size(); n++) {
    say("  " + std::to_string(n + 1) + ". " + items[n].second);
    if (items[n].first == def) dflt = n;
  }
  for (;;) {
    std::string a = ask(prompt, std::to_string(dflt + 1));
    if (all_digits(a) && a.size() < 9 && std::stoi(a) >= 1 && (size_t)std::stoi(a) <= items.size()) return items[(size_t)std::stoi(a) - 1].first;
    say("Choose a number from 1 to " + std::to_string(items.size()) + ".");
  }
}

DialogPrompter::DialogPrompter(std::string binary, Run run)
    : binary_(std::move(binary)), run_(run ? run : Run([](const std::vector<std::string> &argv, std::string *out) { return run_dialog(argv, out); })) {}

void DialogPrompter::step(int n, int total, const std::string &title) {
  back_ = n > 1;
  backtitle_ = "Daemonarchy installer: " + std::to_string(n) + " of " + std::to_string(total) + ", " + title;
}

std::string DialogPrompter::dialog(const std::vector<std::string> &args) {
  std::vector<std::string> argv = {binary_, "--stdout"};
  if (!backtitle_.empty()) argv.insert(argv.end(), {"--backtitle", backtitle_});
  if (back_) argv.insert(argv.end(), {"--cancel-label", "Back"});
  argv.insert(argv.end(), args.begin(), args.end());
  std::string out;
  int rc = run_(argv, &out);
  if (rc == 1 && back_) throw GoBack();       // the Cancel button, labelled Back; Esc (5) still leaves
  if (rc != 0) throw Cancelled("cancelled");
  return trim(out);
}

void DialogPrompter::say(const std::string &text) { dialog({"--msgbox", text, "0", "0"}); }

std::string DialogPrompter::ask(const std::string &prompt, const std::string &def) {
  std::string a = dialog({"--inputbox", prompt, "0", "0", def});
  return a.empty() ? def : a;
}

std::string DialogPrompter::password(const std::string &prompt) { return dialog({"--insecure", "--passwordbox", prompt, "0", "0"}); }

bool DialogPrompter::yesno(const std::string &prompt, bool def) {
  std::vector<std::string> argv = {binary_};
  if (!backtitle_.empty()) argv.insert(argv.end(), {"--backtitle", backtitle_});
  if (!def) argv.push_back("--default-no");
  argv.insert(argv.end(), {"--yesno", prompt, "0", "0"});
  std::string out;
  int rc = run_(argv, &out);
  if (rc == 5) throw Cancelled("cancelled");   // Esc
  return rc == 0;
}

std::string DialogPrompter::choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) {
  return choose_from(prompt, items, "");
}

std::string DialogPrompter::choose_from(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items, const std::string &def) {
  std::vector<std::string> args;
  if (!def.empty()) args = {"--default-item", def};
  // a long list scrolls in twelve rows instead of asking for more than the screen has
  args.insert(args.end(), {"--menu", prompt, "0", "0", std::to_string(std::min<size_t>(items.size(), 12))});
  for (auto &kv : items) { args.push_back(kv.first); args.push_back(kv.second); }
  return dialog(args);
}

CharmPrompter::CharmPrompter(Prompter &inner, std::string binary, Run run)
    : inner_(inner), binary_(std::move(binary)), run_(run ? run : Run(run_on_terminal)) {}

void CharmPrompter::step(int n, int total, const std::string &title) {
  try { run_({binary_, "transition", title}); } catch (const std::exception &) {}
  inner_.step(n, total, title);
}

namespace {

// The new password, asked twice; its strength is shown with the second question and a weak one needs a second look. Three tries.
std::string confirmed_password(Prompter &p, const std::string &who, const HashRun &run, const std::string &account = "") {
  for (int i = 0; i < 3; i++) {
    std::string a = p.password("Password for " + who);
    Strength st = password_strength(a, account);
    std::string b = p.password(a.empty() ? "Again" : "Again (strength: " + st.label + ")");
    if (!a.empty() && a == b) {
      if (st.score <= 1 && !p.yesno("This password is " + st.label + ". " + st.advice + " Use it anyway", false)) continue;
      return hash_password(a, run);
    }
    p.say("The passwords were empty or did not match.");
  }
  throw Cancelled("no password was set");
}

std::string plain_size(int64_t mib) { return mib == 0 ? "none" : mib % 1024 == 0 ? std::to_string(mib / 1024) + " GiB" : std::to_string(mib) + " MiB"; }

bool system_user_exists(const std::string &name) { return getpwnam(name.c_str()) != nullptr; }

std::string system_kenv(const std::string &name) {
  std::string out;
  if (run_capture({"kenv", "-q", name}, nullptr, &out) != 0) return "";
  return trim(out);
}

bool system_console_is_vt() {
  const char *n = isatty(0) ? ttyname(0) : nullptr;
  return n && std::string(n).rfind("/dev/ttyv", 0) == 0;
}

void system_load_keymap(const std::string &map) {
  std::string out;
  run_capture({"kbdcontrol", "-l", map}, nullptr, &out);
}

// Everything the interview collects, kept between screens so Back shows what was answered.
struct Collected {
  std::string keyboard = "us", locale = "en_US.UTF-8", zone, region, user, full_name, hostname, disk;
  std::string password_hash, root_hash, ssh_key;
  bool ssh_enable = false, root_same = true, have_password = false;
  int64_t swap_mib = -1;
  bool static_net = false;
  Json network;
  bool sources = false, report_failures = true, report_success = false;
};

}  // namespace

Json interview(Prompter &p, const std::vector<Disk> &disks, const std::vector<Profile> &profiles, const std::string &arch, const std::vector<std::string> &sources,
               const std::vector<std::string> &trusted_keys, const Profile *chosen, const HashRun &run, const InterviewEnv &env_in) {
  InterviewEnv env = env_in;
  if (!env.user_exists) env.user_exists = system_user_exists;
  if (!env.kenv) env.kenv = system_kenv;
  if (!env.load_keymap) env.load_keymap = system_load_keymap;
  if (!env.console_is_vt) env.console_is_vt = system_console_is_vt;
  if (!env.cue) env.cue = [](const std::string &n) { dfb::play_cue(n); };
  int64_t ram = env.ram;
  if (ram <= 0) {
    try { ram = machine_ram(); } catch (const std::exception &) { ram = 0; }
  }
  if (ram <= 0) ram = 4 * GIB;

  std::vector<Profile> mine;
  for (auto &pr : profiles) if (pr.arch == arch) mine.push_back(pr);
  if (mine.empty()) throw Cancelled("the catalog has no profile for " + arch);
  std::string pid, ptitle;
  if (chosen) { pid = chosen->id; ptitle = chosen->title; }
  else {
    std::vector<std::pair<std::string, std::string>> items;
    for (auto &pr : mine) items.push_back({pr.id, pr.title + ": " + (pr.description.empty() ? pr.id : pr.description)});
    pid = p.choose("Profile", items);
    for (auto &pr : mine) if (pr.id == pid) ptitle = pr.title;
  }
  std::vector<Disk> free_disks;
  for (auto &d : disks) if (!d.in_use() && !d.is_install_medium) free_disks.push_back(d);
  if (free_disks.empty()) throw Cancelled("no disk is free to install on (every disk is mounted, in a pool, or the install medium)");

  Collected a;
  a.hostname = "daemonarchy";
  const int64_t esp_mib = 1024;

  // ---- the screens, each one a function that asks and keeps its answers in `a`
  auto keyboard = [&] {
    std::vector<std::pair<std::string, std::string>> items;
    for (auto &k : keyboards()) items.push_back({k.code, k.label});
    for (;;) {
      a.keyboard = p.choose_from("Keyboard layout", items, a.keyboard);
      const Keyboard *k = find_keyboard(a.keyboard);
      std::string map = k ? keyboard_vt_map(*k, env.keymaps) : "";
      if (map.empty()) { p.say("The console has no keymap for this layout; it stays as it is until the system is installed."); return; }
      if (!env.console_is_vt()) return;                          // a serial line or a remote shell has no console keymap to try
      env.load_keymap(map);                                      // live: the console uses it from now on, so the password is typed on it
      p.ask("Try the layout: type a few letters, digits and symbols here. Nothing is saved", "");
      if (p.yesno("Keep the layout " + k->label, true)) return;
    }
  };
  auto language = [&] {
    std::vector<std::pair<std::string, std::string>> items;
    std::string def = "en_US.UTF-8";
    if (const Keyboard *k = find_keyboard(a.keyboard)) if (!k->locale.empty()) def = k->locale + ".UTF-8";
    for (auto &l : locales()) items.push_back({l.code, l.label + "  " + l.code});
    a.locale = p.choose_from("Language and locale", items, a.locale == "en_US.UTF-8" || a.locale.empty() ? def : a.locale);
  };
  auto timezone = [&] {
    ZoneList z = load_zones(env.zoneinfo);
    std::string guess = a.zone.empty() ? default_zone_for_locale(a.locale) : a.zone;
    std::string gregion = guess.substr(0, guess.find('/'));
    if (guess.find('/') == std::string::npos) gregion = "UTC";
    std::vector<std::pair<std::string, std::string>> regions;
    for (auto &r : z.regions) regions.push_back({r, r == "UTC" ? "UTC (no region)" : r});
    for (;;) {
      std::string region = p.choose_from("Time zone: where are you? (the region)", regions, a.region.empty() ? gregion : a.region);
      if (region == "UTC") { a.region = region; a.zone = "UTC"; return; }
      std::vector<std::pair<std::string, std::string>> zones;
      for (auto &n : z.zones[region]) zones.push_back({n, n.substr(region.size() + 1)});
      try {
        a.zone = p.choose_from("Time zone in " + region, zones, a.zone.rfind(region + "/", 0) == 0 ? a.zone : guess);
        a.region = region;
        return;
      } catch (const GoBack &) {                    // back from the zone list to the region list, not to the previous screen
      }
    }
  };
  auto account = [&] {
    for (;;) {
      a.user = p.ask("Your account name", a.user);
      if (!valid_username(a.user)) p.say("An account name is lower case letters, digits, _ and -, starting with a letter or _, at most 32 characters.");
      else if (reserved_username(a.user) || env.user_exists(a.user)) p.say("The name " + a.user + " is taken by the system. Choose another.");
      else break;
    }
    a.full_name = p.ask("Your full name (optional)", a.full_name);
    a.password_hash = confirmed_password(p, a.user, run, a.user);
    a.root_same = p.yesno("Use the same password for the root account", true);
    a.root_hash = a.root_same ? a.password_hash : confirmed_password(p, "root", run);
    for (;;) {
      a.ssh_key = p.ask("SSH public key for remote login (optional: paste one line, or leave empty)", a.ssh_key);
      if (a.ssh_key.empty() || valid_ssh_public_key(a.ssh_key)) break;
      p.say("That is not a public key line (ssh-ed25519 AAAA... name). A private key must never be pasted here.");
      a.ssh_key.clear();
    }
    a.ssh_enable = p.yesno("Turn on SSH logins (remote access to this computer)", !a.ssh_key.empty());
  };
  auto hostname = [&] {
    std::string def = a.hostname == "daemonarchy" || a.hostname.empty()
                          ? suggest_hostname(a.user, env.kenv("smbios.system.maker"), env.kenv("smbios.system.product"), env.kenv("smbios.system.version"))
                          : a.hostname;
    for (;;) {
      a.hostname = p.ask("Host name", def);
      if (valid_hostname(a.hostname)) return;
      p.say("A host name is letters, digits and - (and dots between names), not starting or ending with -.");
      def = "daemonarchy";
    }
  };
  auto network = [&] {
    a.network = Json();
    a.static_net = !p.yesno("Use DHCP for the network", true);
    if (!a.static_net) return;
    Json net = jobj();
    net.set("mode", jstr("static"));
    net.set("interface", jstr(p.ask("Interface")));
    net.set("address", jstr(p.ask("Address (e.g. 192.0.2.10/24)")));
    net.set("gateway", jstr(p.ask("Gateway")));
    std::vector<std::string> dns;
    std::string line = p.ask("DNS servers (space separated)");
    size_t i = 0;
    while (i < line.size()) {
      while (i < line.size() && isspace((unsigned char)line[i])) i++;
      size_t j = i;
      while (j < line.size() && !isspace((unsigned char)line[j])) j++;
      if (j > i) dns.push_back(line.substr(i, j - i));
      i = j;
    }
    net.set("dns", jarr(dns));
    a.network = net;
  };
  auto disk = [&] {
    std::vector<std::pair<std::string, std::string>> items;
    for (auto &d : free_disks) {
      char sz[32];
      snprintf(sz, sizeof sz, "%.0f", (double)d.size / (double)GIB);
      items.push_back({d.name, d.name + "  " + sz + " GiB  " + d.model});
    }
    for (;;) {
      a.disk = p.choose_from("Install on which WHOLE DISK? Every partition on it, including any other operating system, will be ERASED. The installer makes its own EFI system partition on that disk and puts its boot entry first in the firmware's boot order", items, a.disk);
      const Disk *d = nullptr;
      for (auto &x : free_disks) if (x.name == a.disk) d = &x;
      std::vector<std::pair<std::string, std::string>> sw;
      for (auto &c : swap_choices(ram, d->size, esp_mib)) sw.push_back({std::to_string(c.mib), c.label});
      std::string cur = a.swap_mib >= 0 ? std::to_string(a.swap_mib) : std::to_string(default_swap_mib(ram));
      bool fits = false;
      for (auto &c : sw) if (c.first == cur) fits = true;
      std::string pick = p.choose_from("Swap space on " + a.disk + " (virtual memory the system can use when memory is short)", sw, fits ? cur : sw.back().first);
      a.swap_mib = std::stoll(pick);
      p.say(disk_summary(*d, esp_mib, a.swap_mib, ptitle));
      if (auto n = disk_notices().find(a.disk); n != disk_notices().end()) p.say("Notice: " + n->second);   // e.g. which operating system the disk holds
      std::string typed = p.ask("Type the disk name (" + a.disk + ") to confirm that everything on it will be erased");
      if (typed == a.disk) return;
      p.say("The name did not match. Nothing was changed.");
    }
  };
  auto repository = [&] {
    // One dialog. Yes means: the monorepo goes into /opt/daemonarchy, in a dataset the installer creates for it, and /usr/src and /usr/ports are
    // views of it (symlink trees with shim Makefiles). Where it comes from is not asked: the signed set of the chosen profile when it has one,
    // else a clone of the public repository.
    a.sources = p.yesno("Install daemonarchy sources", false);
  };
  auto reports = [&] {
    p.say(PRIVACY);
    a.report_failures = p.yesno("Offer to file an issue if the installation fails");
    a.report_success = p.yesno("Also offer to file an issue when this hardware installs successfully");
  };
  struct Screen { const char *title; std::function<void()> ask; };
  std::vector<Screen> screens = {{"Keyboard", keyboard}, {"Language", language}, {"Time zone", timezone}, {"Account", account}, {"Host name", hostname},
                                 {"Network", network}, {"Disk", disk}, {"Sources", repository}, {"Reports", reports}};
  const size_t review = screens.size();
  auto summary = [&] {
    std::string t = "Keyboard: " + (find_keyboard(a.keyboard) ? find_keyboard(a.keyboard)->label : a.keyboard) + "\nLanguage: " + a.locale + "\nTime zone: " + a.zone +
                    "\nAccount: " + a.user + (a.full_name.empty() ? "" : " (" + a.full_name + ")") + (a.ssh_key.empty() ? "" : ", ssh key") +
                    "\nRemote login (ssh): " + (a.ssh_enable ? "on" : "off") + "\nHost name: " + a.hostname + "\nNetwork: " + (a.static_net ? "fixed address" : "DHCP") +
                    "\nDisk: " + a.disk + " (erased), swap " + plain_size(a.swap_mib) + "\nInstall: " + ptitle + "\nSources in /opt/daemonarchy: " + (a.sources ? "yes" : "no");
    return t;
  };

  size_t i = 0;
  while (i <= review) {
    p.step((int)i + 1, (int)review + 1, i == review ? "Review" : screens[i].title);
    try {
      if (i < review) { screens[i].ask(); i++; continue; }
      std::vector<std::pair<std::string, std::string>> items = {{"install", "Install now"}};
      for (size_t k = 0; k < review; k++) if (std::string(screens[k].title) != "Reports") items.push_back({std::to_string(k), std::string("Change: ") + screens[k].title});
      std::string pick = p.choose("Review your choices, then install:\n\n" + summary(), items);
      if (pick == "install") { env.cue("commit"); break; }
      i = (size_t)std::stoul(pick);
    } catch (const GoBack &) {
      if (i == 0) throw Cancelled("cancelled");
      i--;
    }
  }

  Json out = jobj();
  out.set("disk", jstr(a.disk));
  out.set("profile", jstr(pid));
  out.set("confirm_erase", jstr(a.disk));
  out.set("hostname", jstr(a.hostname));
  out.set("sources", jarr(sources));
  out.set("trusted_keys", jarr(trusted_keys));
  out.set("timezone", jstr(a.zone));
  out.set("keyboard", jstr(a.keyboard));
  out.set("locale", jstr(a.locale));
  out.set("swap_mib", jint(a.swap_mib));
  out.set("ssh_enable", jbool(a.ssh_enable));
  out.set("root_password_hash", jstr(a.root_hash));
  Json acct = jobj();
  acct.set("name", jstr(a.user));
  acct.set("password_hash", jstr(a.password_hash));
  acct.set("groups", pid.rfind("desktop", 0) == 0 ? jarr({"wheel", "video"}) : jarr({"wheel"}));   // a desktop user reaches the camera (/dev/video*)
  if (!a.full_name.empty()) acct.set("full_name", jstr(a.full_name));
  if (!a.ssh_key.empty()) acct.set("ssh_keys", jarr({a.ssh_key}));
  Json accts; accts.type = Json::Array;
  accts.a.push_back(acct);
  out.set("accounts", accts);
  if (a.static_net) out.set("network", a.network);
  if (a.sources) {
    if (chosen && !chosen->source_set.empty()) out.set("source", jstr("set"));
    else {
      out.set("source", jstr("git"));
      out.set("source_git", jstr(DEFAULT_SOURCE_GIT));
    }
  }
  Json cr = jobj();
  cr.set("install_failures", jbool(a.report_failures));
  cr.set("platform_success", jbool(a.report_success));
  out.set("crash_reporting", cr);
  return out;
}

Json migrate_interview(Prompter &p, const std::vector<std::string> &sources, const std::vector<std::string> &trusted_keys) {
  std::string how = p.choose("Where does the monorepo come from", {{"set", "a signed set from the sources (recommended)"},
                                                                   {"git", "a git clone over the network (not signature-checked)"}});
  Json out = jobj();
  out.set("source", jstr(how));
  out.set("sources", jarr(sources));
  out.set("trusted_keys", jarr(trusted_keys));
  if (how == "git") out.set("source_git", jstr(p.ask("Repository URL (https)")));
  else out.set("source_set", jstr(p.ask("Digest of the source set")));
  return out;
}

}  // namespace dinst
