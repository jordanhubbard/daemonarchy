// first_boot_test: the first-boot steps run against a scratch root with a recording Env.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <sstream>

#include "chime.h"
#include "first_boot.h"

using namespace dfb;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
static std::string slurp(const std::string &p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }
static void put(const std::string &p, const std::string &d) {
  for (size_t i = 1; i < p.size(); i++) if (p[i] == '/') mkdir(p.substr(0, i).c_str(), 0755);
  std::ofstream(p) << d;
}

int main() {
  std::string root = "/tmp/first_boot_test." + std::to_string(getpid());
  std::vector<std::vector<std::string>> cmds;
  std::string said, cues;
  time_t clock_now = 2000000000;
  auto mk = [&] {
    Env e;
    e.root = root;
    e.run = [&](const std::vector<std::string> &a) { cmds.push_back(a); return 0; };
    e.say = [&](const std::string &l) { said += l + "\n"; };
    e.now = [&] { return clock_now; };
    e.cue = [&](const std::string &c) { cues += c + " "; };
    return e;
  };
  // the answers file round trip; no quoting, no expansion
  {
    Answers a;
    a.keymap = "de.kbd"; a.xkb_layout = "de"; a.locale = "de_DE.UTF-8"; a.user = "alice"; a.hostname = "box"; a.ssh_enable = true;
    Answers b = Answers::parse(a.render());
    CHECK(b.keymap == "de.kbd" && b.xkb_layout == "de" && b.locale == "de_DE.UTF-8" && b.user == "alice" && b.hostname == "box" && b.ssh_enable);
    CHECK(!Answers::parse("keymap=x\nssh_enable=no\nbogus\n# c\n").ssh_enable);
    CHECK(Answers::parse("user=$(echo hi)\n").user == "$(echo hi)");        // data, never run
  }
  // rc.conf.local edits replace, never duplicate
  {
    put(root + "/etc/rc.conf.local", "hostname=\"h\"\nkeymap=\"us.kbd\"\nzfs_enable=\"YES\"\n");
    CHECK(set_rc_var(root, "keymap", "de.kbd") && set_rc_var(root, "sshd_enable", "YES"));
    std::string t = slurp(root + "/etc/rc.conf.local");
    CHECK(t == "hostname=\"h\"\nkeymap=\"de.kbd\"\nzfs_enable=\"YES\"\nsshd_enable=\"YES\"\n");
  }
  // login.conf: only the lang line changes
  {
    put(root + "/etc/login.conf", "default:\\\n\t:charset=UTF-8:\\\n\t:lang=C.UTF-8:\\\n\t:umask=022:\nrussian:\\\n\t:lang=ru_RU.UTF-8:\\\n\t:tc=default:\n");
    CHECK(set_login_lang(root, "de_DE.UTF-8"));
    CHECK(slurp(root + "/etc/login.conf") == "default:\\\n\t:charset=UTF-8:\\\n\t:lang=de_DE.UTF-8:\\\n\t:umask=022:\nrussian:\\\n\t:lang=ru_RU.UTF-8:\\\n\t:tc=default:\n");   // only the default class
    put(root + "/etc/nolang", "default:\\\n\t:umask=022:\n");
    CHECK(!set_login_lang(root + "/nowhere", "de_DE.UTF-8"));
  }
  // clock: records at first start, moves a clock that is behind
  {
    Env e = mk();
    cmds.clear();
    clock_start(e);                                                           // no record yet: one is made
    struct stat st;
    CHECK(stat((root + "/" + CLOCK_FILE).c_str(), &st) == 0 && st.st_mtime == 2000000000 && cmds.empty());
    clock_now = 1000;                                                         // January 1970 again
    said.clear();
    clock_start(e);
    CHECK(cmds.size() == 1 && cmds[0] == (std::vector<std::string>{"date", "-f", "%s", "2000000000"}));
    CHECK(has(said, "Clock was behind the last recorded time"));
    clock_now = 2000000100;
    cmds.clear();
    clock_start(e);
    CHECK(cmds.empty());                                                      // ahead of the record: left alone
    clock_save(e);
    CHECK(stat((root + "/" + CLOCK_FILE).c_str(), &st) == 0 && st.st_mtime == 2000000100);
  }
  // apply: once, in order, failures counted
  {
    Env e = mk();
    cmds.clear();
    said.clear();
    CHECK(apply(e) == 0 && said.empty());                                     // no answers file: nothing happens
    Answers a;
    a.keymap = "de.kbd"; a.locale = "de_DE.UTF-8"; a.user = "alice"; a.ssh_enable = true;
    put(root + "/" + ANSWERS_FILE, a.render());
    CHECK(apply(e) == 0);
    CHECK(has(slurp(root + "/etc/rc.conf.local"), "sshd_enable=\"YES\"") && has(slurp(root + "/etc/rc.conf.local"), "keymap=\"de.kbd\""));
    CHECK(cmds.size() == 2 && cmds[0][0] == "kbdcontrol" && cmds[0][2] == "de.kbd" && cmds[1][0] == "cap_mkdb" && cmds[1][1] == root + "/etc/login.conf");
    CHECK(has(said, "Welcome to Daemonarchy") && has(said, "Log in as alice") && has(said, "Remote login over ssh is on"));
    struct stat st;
    CHECK(stat((root + "/" + ANSWERS_FILE).c_str(), &st) != 0 && stat((root + "/" + DONE_FILE).c_str(), &st) == 0);
    cmds.clear();
    said.clear();
    CHECK(apply(e) == 0 && cmds.empty() && said.empty());                     // the second boot does nothing
    Answers bad;
    bad.keymap = "../../etc/motd"; bad.locale = "xx";
    put(root + "/" + ANSWERS_FILE, bad.render());
    CHECK(apply(e) == 2 && cmds.empty() && has(said, "not a keymap file") && has(said, "not a UTF-8 locale"));
  }
  // start: the first boot greets (through apply's welcome), every later one plays the boot chime; the sound choice round-trips
  {
    Env e = mk();
    Answers a;
    a.sound = "quiet";
    CHECK(Answers::parse(a.render()).sound == "quiet" && Answers::parse(Answers().render()).sound.empty());
    put(root + "/" + ANSWERS_FILE, a.render());
    cues.clear();
    start(e);
    CHECK(cues == "welcome ");
    cues.clear();
    start(e);
    CHECK(cues == "boot ");
  }
  set_sound("nonsense");                                                      // ignored, never throws
  play_cue("welcome");                                                        // the shared call exists and does not fail
  std::string cmd = "rm -rf " + root;
  if (system(cmd.c_str())) {}
  fprintf(stderr, "%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
