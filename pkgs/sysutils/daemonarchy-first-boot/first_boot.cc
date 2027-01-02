#include "first_boot.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <regex>
#include <sstream>

#include "chime.h"
#include "system/common/posix.hpp"

namespace dfb {

namespace {

std::string join(const std::string &root, const std::string &rel) { return (root.empty() || root == "/" ? "" : root) + "/" + rel; }

bool read_file(const std::string &path, std::string *out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}

void make_dirs(const std::string &dir) {
  for (size_t i = 1; i <= dir.size(); i++) if (i == dir.size() || dir[i] == '/') mkdir(dir.substr(0, i).c_str(), 0755);
}

bool write_atomic(const std::string &path, const std::string &data, mode_t mode = 0644) {
  size_t slash = path.rfind('/');
  if (slash != std::string::npos) make_dirs(path.substr(0, slash));
  dposix::WriteOptions opt;
  opt.mode = mode;
  opt.fsync_file = true;
  return dposix::write_file_atomic(path, data, opt);
}

int run_real(const std::vector<std::string> &argv) {
  dposix::ProcessOptions opt;
  opt.stdout_mode = dposix::StreamMode::Discard;
  opt.stderr_mode = dposix::StreamMode::Inherit;
  opt.new_pgroup = false;
  dposix::ProcessResult r = dposix::run_process(argv, opt);
  return (!r.spawn_failed && r.exited) ? r.exit_code : 127;
}

bool plain_word(const std::string &s, const char *extra = "") {
  for (unsigned char c : s) if (!isalnum(c) && !strchr("._-@", c) && !strchr(extra, c)) return false;
  return true;
}

}  // namespace

Env::Env()
    : run(run_real), say([](const std::string &l) { fprintf(stderr, "%s\n", l.c_str()); }), now([] { return time(nullptr); }), cue(play_cue) {}

std::string Answers::render() const {
  return "# Written by the Daemonarchy installer; read once by daemonarchy-first-boot.\nkeymap=" + keymap + "\nxkb_layout=" + xkb_layout + "\nlocale=" + locale +
         "\nuser=" + user + "\nhostname=" + hostname + "\nssh_enable=" + (ssh_enable ? "yes" : "no") + "\n" + (sound.empty() ? "" : "sound=" + sound + "\n");
}

Answers Answers::parse(const std::string &text) {
  Answers a;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "keymap") a.keymap = v;
    else if (k == "xkb_layout") a.xkb_layout = v;
    else if (k == "locale") a.locale = v;
    else if (k == "user") a.user = v;
    else if (k == "hostname") a.hostname = v;
    else if (k == "ssh_enable") a.ssh_enable = v == "yes";
    else if (k == "sound") a.sound = v;
  }
  return a;
}

int clock_save(Env &env) {
  std::string f = join(env.root, CLOCK_FILE);
  make_dirs(f.substr(0, f.rfind('/')));
  int fd = open(f.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
  if (fd >= 0) close(fd);
  struct timespec ts[2] = {{env.now(), 0}, {env.now(), 0}};
  utimensat(AT_FDCWD, f.c_str(), ts, 0);
  return 0;
}

int clock_start(Env &env) {
  struct stat st;
  if (stat(join(env.root, CLOCK_FILE).c_str(), &st) != 0) return clock_save(env);
  time_t now = env.now(), saved = st.st_mtime;
  if (now < saved) {
    // date(1) also writes the hardware clocks: harmless where the firmware ignores them, right where it does not
    if (env.run({"date", "-f", "%s", std::to_string((long long)saved)}) == 0) {
      char buf[64];
      struct tm tm;
      gmtime_r(&saved, &tm);
      strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S UTC", &tm);
      env.say(std::string("Clock was behind the last recorded time; set to ") + buf + ".");
    }
  }
  return 0;
}

bool set_rc_var(const std::string &root, const std::string &name, const std::string &value) {
  std::string path = join(root, "etc/rc.conf.local"), text, out, line;
  read_file(path, &text);
  std::istringstream in(text);
  bool done = false;
  while (std::getline(in, line)) {
    if (line.rfind(name + "=", 0) == 0) { if (!done) out += name + "=\"" + value + "\"\n"; done = true; }
    else out += line + "\n";
  }
  if (!done) out += name + "=\"" + value + "\"\n";
  return write_atomic(path, out);
}

bool set_login_lang(const std::string &root, const std::string &locale) {
  std::string path = join(root, "etc/login.conf"), text;
  if (!read_file(path, &text)) return false;
  std::regex re("(^|\n)([ \t]*:lang=)[^:\n]*(:)");
  if (!std::regex_search(text, re)) return false;
  return write_atomic(path, std::regex_replace(text, re, "$1$2" + locale + "$3", std::regex_constants::format_first_only));   // the default class is the first; the language classes after it keep theirs
}

std::string welcome_text(const Answers &a) {
  std::string t = "\nWelcome to Daemonarchy.\n\n";
  if (!a.user.empty()) t += "Log in as " + a.user + " with the password you chose. That account can become root with su.\n";
  else t += "Log in as root with the password you chose.\n";
  if (a.ssh_enable) t += "Remote login over ssh is on.\n";
  t += "The packages are managed with pkg (a shim over the Nix store); the sources are in /opt/daemonarchy when you chose to install them.\n\n";
  return t;
}

int apply(Env &env) {
  std::string path = join(env.root, ANSWERS_FILE), text;
  if (!read_file(path, &text)) return 0;
  Answers a = Answers::parse(text);
  int failed = 0;
  auto step = [&](const std::string &what, bool ok) {
    if (!ok) { failed++; env.say("first boot: " + what + " failed"); }
  };
  if (!a.keymap.empty()) {
    if (!plain_word(a.keymap)) step("keyboard layout (the name is not a keymap file)", false);
    else {
      step("keyboard layout in rc.conf", set_rc_var(env.root, "keymap", a.keymap));
      env.run({"kbdcontrol", "-l", a.keymap});    // the console in use now; the rc.conf line is for every later boot
    }
  }
  if (!a.locale.empty()) {
    if (!std::regex_match(a.locale, std::regex("[a-z]{2,3}_[A-Z]{2}\\.UTF-8|C\\.UTF-8"))) step("locale (not a UTF-8 locale name)", false);
    else if (set_login_lang(env.root, a.locale)) step("login classes database", env.run({"cap_mkdb", join(env.root, "etc/login.conf")}) == 0);
    else env.say("first boot: /etc/login.conf has no default lang line; the locale " + a.locale + " is left to the login classes");
  }
  if (a.ssh_enable) step("sshd in rc.conf", set_rc_var(env.root, "sshd_enable", "YES"));
  rename(path.c_str(), join(env.root, DONE_FILE).c_str());      // once: a failed step is reported, not retried at every boot
  env.say(welcome_text(a));
  env.cue("welcome");
  return failed;
}

void start(Env &env) {
  struct stat st;
  const bool first = stat(join(env.root, ANSWERS_FILE).c_str(), &st) == 0;
  clock_start(env);
  apply(env);
  if (!first) env.cue("boot");
}

}  // namespace dfb
