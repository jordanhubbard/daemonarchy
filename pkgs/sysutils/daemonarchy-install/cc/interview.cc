#include "interview.h"

#include <fcntl.h>
#include <cerrno>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <cstdio>
#include <iostream>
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

std::string PlainPrompter::ask(const std::string &prompt, const std::string &def) {
  *out_ << prompt << (def.empty() ? "" : " [" + def + "]") << ": " << std::flush;
  std::string line;
  if (!std::getline(*in_, line)) throw Cancelled("end of input");
  line = trim(line);
  return line.empty() ? def : line;
}

std::string PlainPrompter::password(const std::string &prompt) { return secret_(prompt); }

bool PlainPrompter::yesno(const std::string &prompt, bool def) {
  std::string a = lower(ask(prompt + " (" + (def ? "Y/n" : "y/N") + ")"));
  return a.empty() ? def : a[0] == 'y';
}

std::string PlainPrompter::choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) {
  for (size_t n = 0; n < items.size(); n++) say("  " + std::to_string(n + 1) + ". " + items[n].second);
  for (;;) {
    std::string a = ask(prompt, "1");
    if (all_digits(a) && a.size() < 9 && std::stoi(a) >= 1 && (size_t)std::stoi(a) <= items.size()) return items[(size_t)std::stoi(a) - 1].first;
    say("Choose a number from 1 to " + std::to_string(items.size()) + ".");
  }
}

DialogPrompter::DialogPrompter(std::string binary, Run run)
    : binary_(std::move(binary)), run_(run ? run : Run([](const std::vector<std::string> &argv, std::string *out) { return run_dialog(argv, out); })) {}

std::string DialogPrompter::dialog(const std::vector<std::string> &args) {
  std::vector<std::string> argv = {binary_, "--stdout"};
  argv.insert(argv.end(), args.begin(), args.end());
  std::string out;
  if (run_(argv, &out) != 0) throw Cancelled("cancelled");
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
  if (!def) argv.push_back("--default-no");
  argv.insert(argv.end(), {"--yesno", prompt, "0", "0"});
  std::string out;
  return run_(argv, &out) == 0;
}

std::string DialogPrompter::choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &items) {
  std::vector<std::string> args = {"--menu", prompt, "0", "0", std::to_string(items.size())};
  for (auto &kv : items) { args.push_back(kv.first); args.push_back(kv.second); }
  return dialog(args);
}

namespace {
std::string confirmed_password(Prompter &p, const std::string &who, const HashRun &run) {
  for (int i = 0; i < 3; i++) {
    std::string a = p.password("Password for " + who), b = p.password("Again");
    if (!a.empty() && a == b) return hash_password(a, run);
    p.say("The passwords were empty or did not match.");
  }
  throw Cancelled("no password was set");
}
}  // namespace

Json interview(Prompter &p, const std::vector<Disk> &disks, const std::vector<Profile> &profiles, const std::string &arch, const std::vector<std::string> &sources,
               const std::vector<std::string> &trusted_keys, const Profile *chosen, const HashRun &run) {
  std::vector<Profile> mine;
  for (auto &pr : profiles) if (pr.arch == arch) mine.push_back(pr);
  if (mine.empty()) throw Cancelled("the catalog has no profile for " + arch);
  std::string pid;
  if (chosen) pid = chosen->id;
  else {
    std::vector<std::pair<std::string, std::string>> items;
    for (auto &pr : mine) items.push_back({pr.id, pr.title + ": " + (pr.description.empty() ? pr.id : pr.description)});
    pid = p.choose("Profile", items);
  }
  std::vector<std::pair<std::string, std::string>> free;
  for (auto &d : disks) {
    if (d.in_use() || d.is_install_medium) continue;
    char sz[32];
    snprintf(sz, sizeof sz, "%.0f", (double)d.size / (double)GIB);
    free.push_back({d.name, d.name + "  " + sz + " GiB  " + d.model});
  }
  if (free.empty()) throw Cancelled("no disk is free to install on (every disk is mounted, in a pool, or the install medium)");
  std::string disk = p.choose("Install on which WHOLE DISK? Every partition on it, including any other operating system, will be ERASED. The installer makes its own EFI system partition on that disk and puts its boot entry first in the firmware's boot order", free);
  std::string typed = p.ask("Type the disk name (" + disk + ") to confirm that everything on it will be erased");
  std::string host = p.ask("Host name", "daemonarchy");
  std::string user = p.ask("Your account name");
  Json out = jobj();
  out.set("disk", jstr(disk));
  out.set("profile", jstr(pid));
  out.set("confirm_erase", jstr(typed));
  out.set("hostname", jstr(host));
  out.set("sources", jarr(sources));
  out.set("trusted_keys", jarr(trusted_keys));
  out.set("timezone", jstr(p.ask("Time zone", "UTC")));
  out.set("root_password_hash", jstr(confirmed_password(p, "root", run)));
  if (!user.empty()) {
    Json acct = jobj();
    acct.set("name", jstr(user));
    acct.set("password_hash", jstr(confirmed_password(p, user, run)));
    acct.set("groups", jarr({"wheel"}));
    Json accts; accts.type = Json::Array;
    accts.a.push_back(acct);
    out.set("accounts", accts);
  }
  if (!p.yesno("Use DHCP for the network", true)) {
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
    out.set("network", net);
  }
  // One dialog. Yes means: the monorepo goes into /opt/daemonarchy, in a dataset the installer creates for it, and /usr/src and /usr/ports are
  // views of it (symlink trees with shim Makefiles). Where it comes from is not asked: the signed set of the chosen profile when it has one,
  // else a clone of the public repository.
  if (p.yesno("Install daemonarchy sources", false)) {
    if (chosen && !chosen->source_set.empty()) {
      out.set("source", jstr("set"));
    } else {
      out.set("source", jstr("git"));
      out.set("source_git", jstr(DEFAULT_SOURCE_GIT));
    }
  }
  p.say(PRIVACY);
  Json cr = jobj();
  cr.set("install_failures", jbool(p.yesno("Offer to file an issue if the installation fails")));
  cr.set("platform_success", jbool(p.yesno("Also offer to file an issue when this hardware installs successfully")));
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
