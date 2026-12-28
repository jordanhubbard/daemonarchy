// screens_test: the models behind the configurator's screens, one group per screen.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <set>

#include "screens.h"

using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }

static void touch(const std::string &path) {
  std::string d = path.substr(0, path.rfind('/'));
  std::string cmd;
  for (size_t i = 1; i < d.size(); i++) if (d[i] == '/') mkdir(d.substr(0, i).c_str(), 0755);
  mkdir(d.c_str(), 0755);
  std::ofstream(path) << "x";
}

static Strength st(const std::string &s, const std::string &who = "") { return password_strength(s, who); }

int main() {
  // keyboard screen
  {
    std::set<std::string> codes;
    for (auto &k : keyboards()) { CHECK(codes.insert(k.code).second); CHECK(!k.label.empty() && !k.xkb_layout.empty()); }
    CHECK(keyboards().front().code == "us");                               // English (US) is first: it is the preselected default
    CHECK(find_keyboard("de-latin1") && find_keyboard("de") == find_keyboard("de-latin1"));   // the 1.6.x code
    CHECK(find_keyboard("german") == find_keyboard("de") && find_keyboard("German"));
    CHECK(find_keyboard("dvorak")->xkb_variant == "dvorak" && find_keyboard("fr_CH")->xkb_layout == "ch");
    CHECK(!find_keyboard("klingon"));
    std::string dir = "/tmp/screens_test_vt." + std::to_string(getpid());
    touch(dir + "/de.kbd");
    CHECK(keyboard_vt_map(*find_keyboard("de"), dir) == "de.kbd");
    CHECK(keyboard_vt_map(*find_keyboard("fr"), dir) == "");                // no such file here: the console stays as it is
    CHECK(keyboard_vt_map(*find_keyboard("ge"), dir) == "");                // FreeBSD has no Georgian keymap
    unlink((dir + "/de.kbd").c_str());
    rmdir(dir.c_str());
  }
  // locale screen
  {
    CHECK(valid_locale("en_US.UTF-8") && valid_locale("C.UTF-8") && !valid_locale("en_US") && !valid_locale("../x") && !valid_locale("en_US.UTF-8;rm"));
    for (auto &l : locales()) CHECK(valid_locale(l.code));
    for (auto &k : keyboards()) if (!k.locale.empty()) {
      bool found = false;
      for (auto &l : locales()) if (l.code == k.locale + ".UTF-8") found = true;
      CHECK(found);                                                          // every layout's suggested locale is on the list
    }
    CHECK(default_zone_for_locale("de_DE.UTF-8") == "Europe/Berlin" && default_zone_for_locale("C.UTF-8") == "UTC");
  }
  // time zone screen
  {
    std::string root = "/tmp/screens_test_zi." + std::to_string(getpid());
    for (const char *z : {"Europe/Berlin", "Europe/London", "America/Argentina/Buenos_Aires", "America/New_York", "Asia/Tokyo", "posix/Europe/Berlin", "UTC", "zone.tab"})
      touch(root + "/" + z);
    ZoneList z = load_zones(root);
    CHECK((z.regions == std::vector<std::string>{"America", "Asia", "Europe", "UTC"}));
    CHECK((z.zones["Europe"] == std::vector<std::string>{"Europe/Berlin", "Europe/London"}));
    CHECK(z.zones["America"].size() == 2 && z.zones["America"][0] == "America/Argentina/Buenos_Aires");
    CHECK(z.zones["UTC"].size() == 1 && z.zones["UTC"][0] == "UTC");
    ZoneList b = load_zones("/nonexistent");                                 // no zoneinfo: the built-in list
    CHECK(!b.regions.empty() && b.regions.back() == "UTC" && has(b.zones["Europe"][0], "Europe/"));
    std::string cmd = "rm -rf " + root;
    if (system(cmd.c_str())) {}
  }
  // account screen: names, password strength, ssh key
  {
    CHECK(valid_username("alice") && valid_username("_svc-1") && !valid_username("Alice") && !valid_username("1abc") && !valid_username("") && !valid_username("a b"));
    CHECK(!valid_username(std::string(33, 'a')) && valid_username(std::string(32, 'a')));
    CHECK(reserved_username("root") && reserved_username("sshd") && !reserved_username("alice"));
    CHECK(st("").score == 0 && st("abc").score == 0);
    CHECK(st("changeme").score == 0 && has(st("changeme").advice, "common"));
    CHECK(st("alice1234!", "alice").score == 0);             // contains the account name
    CHECK(st("aaaaaaaaaaaa").score <= 1);
    CHECK(st("devpass1").score == 2 && st("devpass1").label == "fair");   // what the acceptance case types is accepted
    CHECK(st("correct horse battery staple").score == 4 && st("correct horse battery staple").advice.empty());
    CHECK(st(std::string("Tr0ub") + "4dor&3").score >= 3);
    const std::string blob(24, 'A'), key = "ssh-ed25519 " + blob + " alice@laptop";
    CHECK(valid_ssh_public_key(key) && valid_ssh_public_key("ssh-rsa " + blob + " c"));
    CHECK(!valid_ssh_public_key(std::string("-----BEGIN OPENSSH PRIVATE ") + "KEY-----") && !valid_ssh_public_key("ssh-ed25519") && !valid_ssh_public_key("ssh-ed25519 !!!"));
    CHECK(!valid_ssh_public_key(key + "\nssh-rsa AAAA") && !valid_ssh_public_key("hello world"));
  }
  // host name screen
  {
    CHECK(valid_hostname("daemonarchy") && valid_hostname("a.b-c.example") && !valid_hostname("-a") && !valid_hostname("a_b") && !valid_hostname(""));
    CHECK(suggest_hostname("dhh", "Dell Inc.", "XPS 14 9440") == "dhh-dell-xps14");
    CHECK(suggest_hostname("dhh", "LENOVO", "21KC003FUS", "ThinkPad X1 Carbon Gen 11") == "dhh-lenovo-thinkpadx1");
    CHECK(suggest_hostname("dhh", "HP", "HP EliteBook 840 G10 Notebook PC") == "dhh-hp-elitebook840");
    CHECK(suggest_hostname("dhh", "QEMU", "Standard PC (Q35 + ICH9, 2009)") == "dhh-vm");
    CHECK(suggest_hostname("dhh", "ASUSTeK COMPUTER INC.", "Zenbook (UX3402)") == "dhh-asus-zenbook");
    CHECK(suggest_hostname("dhh", "To Be Filled By O.E.M.", "To Be Filled By O.E.M.") == "dhh-daemonarchy");   // nothing usable from the board
    CHECK(suggest_hostname("", "", "") == "daemonarchy");
  }
  // swap screen
  {
    CHECK(default_swap_mib(1 * GIB) == 2048 && default_swap_mib(4 * GIB) == 4096 && default_swap_mib(64 * GIB) == 8192);
    auto c = swap_choices(4 * GIB, 100 * GIB, 1024);
    CHECK(c.front().mib == 0 && c.front().label == "No swap");
    bool rec = false;
    for (auto &x : c) if (x.mib == 4096 && has(x.label, "recommended")) rec = true;
    CHECK(rec);
    auto small = swap_choices(4 * GIB, 12 * GIB, 1024);                       // 12 GiB disk: 1 GiB ESP + 8 GiB floor leaves 3 GiB
    CHECK(small.size() == 2 && small[0].mib == 0 && small[1].mib == 2048);
    CHECK(swap_choices(4 * GIB, 5 * GIB, 1024).size() == 1);
  }
  // disk screen: the plain-words summary
  {
    Disk d;
    d.name = "nda0"; d.size = 954 * GIB; d.model = "Samsung SSD";
    d.partitions.push_back({"nda0p1", 260 * MIB, "efi", ""});
    d.partitions.push_back({"nda0p2", 500 * GIB, "ms-basic-data", ""});
    std::string s = disk_summary(d, 1024, 4096, "Daemonarchy Base");
    CHECK(has(s, "nda0: 954 GiB, Samsung SSD") && has(s, "nda0p2  500 GiB  ms-basic-data") && has(s, "ERASED") && has(s, "boot partition of 1024 MiB"));
    CHECK(has(s, "swap space of 4 GiB") && has(s, "Daemonarchy Base on the remaining 949 GiB"));
    Disk e;
    e.name = "da1"; e.size = 64 * GIB;
    std::string n = disk_summary(e, 1024, 0, "X");
    CHECK(has(n, "no partitions now") && !has(n, "swap space"));
  }
  fprintf(stderr, "%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
