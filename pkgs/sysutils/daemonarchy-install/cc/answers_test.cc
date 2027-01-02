// answers_test: the unattended install's answers file (daemonarchy-install.conf), the CIDATA drive and the prompter that asks nothing.
#include <cstdio>
#include <map>
#include <set>
#include <sstream>

#include "answers.h"
#include "config.h"
#include "screens.h"

using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
template <class E = std::exception, class F> static bool throws(F f, const std::string &what = "") {
  try { f(); } catch (const E &e) { return what.empty() || has(e.what(), what); }
  return false;
}

static const std::string HASH = "$6$abcdefgh$0123456789ABCDEFabcdef./0123456789ABCDEFabcdef./0123456789ABCDEFabcdef./0123456789ABCDEFabcdef./012";
static HashRun fake_hash(std::vector<std::string> *seen = nullptr) {
  return [seen](const std::vector<std::string> &, const std::string &input) {
    if (seen) seen->push_back(input);
    return HASH + "\n";
  };
}
static Disk disk(const std::string &name, bool medium = false, const std::string &mount = "") {
  Disk d;
  d.name = name; d.size = 100 * GIB; d.is_install_medium = medium;
  if (!mount.empty()) d.partitions.push_back({name + "p1", GIB, "freebsd-ufs", mount});
  return d;
}
static Profile profile(const std::string &id, const std::string &arch, bool def = false) {
  Profile p;
  p.id = id; p.title = id; p.arch = arch; p.is_default = def;
  return p;
}

int main() {
  // the 1.6.x answers file, as the documentation showed it
  {
    std::vector<std::string> seen, notes;
    Json j = parse_answers("# an unattended install\ndisk=nda0\nencrypt_installation=false\nkeyboard=us\nusername=tester\npassword=changeme\n"
                           "full_name=\"Daemonarchy User\"\nemail_address=user@example.com\nhostname=daemonarchy\ntimezone=America/Los_Angeles\n"
                           "wifi_ssid=Home\ndisk_snapshot=no\n", &notes, fake_hash(&seen));
    CHECK(j.at("disk").s == "nda0" && j.at("hostname").s == "daemonarchy" && j.at("timezone").s == "America/Los_Angeles" && j.at("keyboard").s == "us");
    CHECK(j.at("accounts").a[0].at("name").s == "tester" && j.at("accounts").a[0].at("full_name").s == "Daemonarchy User");
    CHECK(j.at("accounts").a[0].at("password_hash").s == HASH && j.at("root_password_hash").s == HASH);
    CHECK(seen.size() == 1 && seen[0] == "changeme\n");                 // hashed once; root shares it
    CHECK((notes == std::vector<std::string>{"disk_snapshot", "email_address", "wifi_ssid"}));
    CHECK(!has(j.pretty(), "changeme"));
  }
  // quoting is data: no expansion, no execution
  {
    Json j = parse_answers("username=al\nfull_name=\"Al \\\"B\\\" C\"\npassword_hash=" + HASH + "\n", nullptr, fake_hash());
    CHECK(j.at("accounts").a[0].at("full_name").s == "Al \"B\" C");
    CHECK(parse_answers("username=al\nfull_name=Al\\ B\npassword_hash=" + HASH + "\n").at("accounts").a[0].at("full_name").s == "Al B");     // printf %q style
    CHECK(throws<ConfigError>([] { parse_answers("hostname=a$(touch /tmp/x)b\n"); }) == false);                                          // read as text...
    CHECK(throws<ConfigError>([] { parse_answers("hostname='a$(touch /tmp/x)b'\n"); }) == false);
    CHECK(throws<ConfigError>([] { parse_config(parse_answers("disk=nda0\nprofile=base\nhostname='a$(touch /tmp/x)b'\n")); }, "host name"));  // ...and refused as a name
  }
  // options of the 1.6.x format that map to the new one
  {
    std::string key = "ssh-ed25519 " + std::string(24, 'A') + " a@b";
    Json j = parse_answers("disk=nda0\nusername=al\npassword_hash=" + HASH + "\nroot_password=rootpw12\nssh_key=" + key + "\nssh_enable=true\nlocale=de_DE.UTF-8\nkeyboard=de\n"
                           "swap_mib=0\nnet_mode=static\nnet_if=em0\nnet_addr=192.0.2.5/24\nnet_gw=192.0.2.1\nnet_dns=\"1.1.1.1 9.9.9.9\"\ninstall_src=true\ninstall_ports=false\n"
                           "crash_install_failures=yes\n", nullptr, fake_hash());
    InstallConfig c = parse_config(parse_answers("profile=base\n" + std::string("disk=nda0\nusername=al\npassword_hash=") + HASH + "\nssh_key=" + key +
                                                 "\nssh_enable=true\nlocale=de_DE.UTF-8\nkeyboard=de\nswap_mib=0\nnet_mode=static\nnet_if=em0\nnet_addr=192.0.2.5/24\n"
                                                 "net_gw=192.0.2.1\nnet_dns=\"1.1.1.1 9.9.9.9\"\ninstall_src=true\ncrash_install_failures=yes\n", nullptr, fake_hash()));
    CHECK(c.keyboard == "de-latin1" && c.locale == "de_DE.UTF-8" && c.swap_mib == 0 && c.ssh_enable && c.accounts[0].ssh_keys.size() == 1);
    CHECK(c.network.mode == "static" && c.network.dns.size() == 2 && c.network.interface == "em0" && c.source == "git" && c.crash_reporting.install_failures);
    CHECK(j.at("root_password_hash").s == HASH);
  }
  // refusals say what and why
  {
    CHECK(throws<ConfigError>([] { parse_answers("encrypt_installation=true\n"); }, "encryption is not available"));
    CHECK(throws<ConfigError>([] { parse_answers("install_mode=partition\n"); }, "whole_disk"));
    CHECK(throws<ConfigError>([] { parse_config(parse_answers("disk=nda0\nprofile=base\nnet_mode=wifi\n")); }, "radio"));
    CHECK(throws<ConfigError>([] { parse_config(parse_answers("disk=nda0\nprofile=base\nnet_mode=wifi\nnet_if=iwlwifi0\nwifi_ssid=-x\n")); }, "wifi_ssid"));
    CHECK(throws<ConfigError>([] { parse_config(parse_answers("disk=nda0\nprofile=base\nnet_mode=wifi\nnet_if=iwlwifi0\nwifi_ssid=Home\nwifi_psk=short\n")); }, "wifi_psk"));
    CHECK(throws<ConfigError>([] { parse_answers("flavour=vanilla\n"); }, "unknown key flavour"));
    CHECK(throws<ConfigError>([] { parse_answers("disk=nda0\ndisk=nda1\n"); }, "given twice"));
    CHECK(throws<ConfigError>([] { parse_answers("just some words\n"); }, "line 1"));
    CHECK(throws<ConfigError>([] { parse_answers("swap_mib=lots\n"); }, "swap_mib"));
    CHECK(throws<ConfigError>([] { parse_answers("ssh_enable=maybe\n"); }, "true or false"));
    CHECK(throws<ConfigError>([] { parse_answers("ssh_key=ssh-ed25519 AAAA\n"); }, "needs a username"));
    CHECK(throws<ConfigError>([] { parse_answers("password=x\npassword_hash=y\n"); }, "both"));
    CHECK(throws<ConfigError>([] { parse_answers("hostname='it's'\n"); }, "stray quote"));
  }
  // JSON in the configuration format is taken as it is, and checked
  {
    Json j = parse_answers("{\"disk\":\"nda0\",\"profile\":\"base\",\"hostname\":\"box\"}");
    CHECK(j.at("hostname").s == "box");
    CHECK(throws<ConfigError>([] { parse_answers("{\"disk\":\"/dev/nda0\"}"); }, "disk"));
    CHECK(throws<ConfigError>([] { parse_answers("{\"disk\":"); }, "not valid JSON"));
  }
  // what the machine decides
  {
    std::vector<Disk> disks = {disk("da0", true), disk("nda0"), disk("nda1", false, "/data")};
    std::vector<Profile> profiles = {profile("base-amd64", "amd64", true), profile("desktop-amd64", "amd64"), profile("base-aarch64", "aarch64")};
    Resolved r = resolve_answers(parse_answers("disk=auto\nusername=al\npassword_hash=" + HASH + "\n"), disks, profiles, "amd64");
    CHECK(r.config.at("disk").s == "nda0" && r.config.at("confirm_erase").s == "nda0" && r.config.at("profile").s == "base-amd64" && r.profile.id == "base-amd64");
    CHECK(parse_config(r.config).disk == "nda0");
    // the drive the answers were on, optical and memory disks are never chosen, by auto or by name
    {
      std::vector<Disk> d2 = {disk("cd0"), disk("md1"), disk("nda1"), disk("nda2")};
      Resolved x = resolve_answers(parse_answers("disk=auto\n"), d2, profiles, "amd64", {"nda2"});
      CHECK(x.config.at("disk").s == "nda1");
      CHECK(throws<ConfigError>([&] { resolve_answers(parse_answers("disk=nda2\n"), d2, profiles, "amd64", {"nda2"}); }, "not a free disk"));
      CHECK(throws<ConfigError>([&] { resolve_answers(parse_answers("disk=cd0\n"), d2, profiles, "amd64"); }, "not a free disk"));
    }
    // the groups follow the profile, as in the interview: video for a desktop profile, base unchanged
    {
      std::vector<Profile> pp = {profile("base-amd64", "amd64", true), profile("desktop-amd64", "amd64")};
      std::string acct = "disk=nda0\nusername=al\npassword_hash=" + HASH + "\n";
      Resolved b = resolve_answers(parse_answers(acct), disks, pp, "amd64");
      CHECK(b.config.at("accounts").a[0].at("groups").a.size() == 1 && b.config.at("accounts").a[0].at("groups").a[0].s == "wheel");
      Resolved d = resolve_answers(parse_answers(acct + "profile=desktop-amd64\n"), disks, pp, "amd64");
      auto &g = d.config.at("accounts").a[0].at("groups").a;
      CHECK(g.size() == 2 && g[0].s == "wheel" && g[1].s == "video");
      CHECK(account_groups("desktop-aarch64") == (std::vector<std::string>{"wheel", "video"}) && account_groups("base-amd64") == (std::vector<std::string>{"wheel"}));
    }
    Resolved n = resolve_answers(parse_answers("disk=nda0\nprofile=desktop-amd64\n"), disks, profiles, "amd64");
    CHECK(n.profile.id == "desktop-amd64");
    CHECK(throws<ConfigError>([&] { resolve_answers(parse_answers("disk=da0\n"), disks, profiles, "amd64"); }, "not a free disk"));         // the install medium
    CHECK(throws<ConfigError>([&] { resolve_answers(parse_answers("disk=nda1\n"), disks, profiles, "amd64"); }, "not a free disk"));        // mounted
    CHECK(throws<ConfigError>([&] { resolve_answers(parse_answers("disk=nvme9\n"), disks, profiles, "amd64"); }, "not a free disk"));
    disks.push_back(disk("nda2"));
    CHECK(throws<ConfigError>([&] { resolve_answers(parse_answers("disk=auto\n"), disks, profiles, "amd64"); }, "exactly one free disk; found nda0, nda2"));
    CHECK(throws<ConfigError>([&] { resolve_answers(parse_answers("disk=auto\n"), {disk("da0", true)}, profiles, "amd64"); }, "no disk is free"));
    Profile withset = profile("base-amd64", "amd64", true);
    withset.source_set = "deadbeef";
    Resolved sr = resolve_answers(parse_answers("disk=nda0\ninstall_src=true\n"), disks, {withset}, "amd64");
    CHECK(sr.config.at("source").s == "set" && !sr.config.find("source_git"));
    CHECK(resolve_answers(parse_answers("disk=nda0\ninstall_src=true\n"), disks, profiles, "amd64").config.at("source").s == "git");
    profiles[0].is_default = false;
    CHECK(throws<ConfigError>([&] { resolve_answers(parse_answers("disk=nda0\n"), disks, profiles, "amd64"); }, "no single default"));
  }
  // the CIDATA drive: found by its label, mounted read-only, read, unmounted
  {
    std::vector<std::vector<std::string>> ran;
    std::map<std::string, std::string> files = {{"/mnt/c/daemonarchy-install.conf", "disk=auto\n"}};
    std::set<std::string> nodes = {"/dev/msdosfs/CIDATA"};
    int mount_rc = 0;
    CidataEnv e;
    e.exists = [&](const std::string &p) { return nodes.count(p) > 0; };
    e.run = [&](const std::vector<std::string> &a) { ran.push_back(a); return a[0] == "mount" ? mount_rc : 0; };
    e.read = [&](const std::string &p, std::string *t) { if (!files.count(p)) return false; *t = files[p]; return true; };
    e.make_dir = [] { return std::string("/mnt/c"); };
    bool removed = false;
    e.remove_dir = [&](const std::string &) { removed = true; };
    std::string text;
    CHECK(read_cidata(e, &text) && text == "disk=auto\n" && removed);
    CHECK(ran.size() == 2 && ran[0] == (std::vector<std::string>{"mount", "-t", "msdosfs", "-o", "ro", "/dev/msdosfs/CIDATA", "/mnt/c"}) && ran[1][0] == "umount");
    nodes = {"/dev/iso9660/CIDATA"};
    ran.clear();
    CHECK(read_cidata(e, &text) && ran[0][2] == "cd9660");
    nodes = {"/dev/ufs/CIDATA"};
    ran.clear();
    CHECK(read_cidata(e, &text) && ran[0][2] == "ufs");
    nodes = {"/dev/msdosfs/CIDATA"};
    e.output = [](const std::vector<std::string> &a) { return a.size() == 3 && a[0] == "geom" ? std::string("                     Name  Status  Components\n          msdosfs/CIDATA     N/A  nda2\n  gpt/daemonarchy-efi     N/A  nda1p1\n") : std::string(); };
    std::string where;
    CHECK(read_cidata(e, &text, &where) && where == "nda2");                    // the answers' own disk is known, so it is never the target
    e.output = [](const std::vector<std::string> &) { return std::string("          msdosfs/CIDATA     N/A  nda2p1\n"); };
    CHECK(read_cidata(e, &text, &where) && where == "nda2");                    // a partition names its disk
    e.output = nullptr;
    nodes.clear();
    CHECK(!read_cidata(e, &text));                                               // no drive: not an error
    CHECK(!load_answers_text("auto", &text, e));                                  // auto: then the interview runs
    CHECK(throws<ConfigError>([&] { load_answers_text("cidata", &text, e); }, "no drive"));
    nodes = {"/dev/msdosfs/CIDATA"};
    mount_rc = 1;
    CHECK(throws<ConfigError>([&] { read_cidata(e, &text); }, "cannot mount"));  // a drive that cannot be read must not fall back to asking
    mount_rc = 0;
    files.clear();
    CHECK(throws<ConfigError>([&] { read_cidata(e, &text); }, "no daemonarchy-install.conf"));
    // by path and by URL
    files["/etc/a.conf"] = "hostname=x\n";
    CHECK(load_answers_text("/etc/a.conf", &text, e) && text == "hostname=x\n");
    CHECK(throws<ConfigError>([&] { load_answers_text("/etc/none.conf", &text, e); }, "cannot read"));
    std::string asked;
    HttpGet get = [&](const std::string &u, size_t) { asked = u; return std::string("hostname=y\n"); };
    CHECK(load_answers_text("https://example.test/a.conf", &text, e, get) && text == "hostname=y\n" && asked == "https://example.test/a.conf");
    HttpGet bad = [](const std::string &, size_t) -> std::string { throw std::runtime_error("404"); };
    CHECK(throws<ConfigError>([&] { load_answers_text("http://example.test/a", &text, e, bad); }, "cannot fetch"));
  }
  // the prompter that asks nothing
  {
    std::ostringstream log;
    UnattendedPrompter p(&log);
    p.say("hello");
    CHECK(!p.yesno("Install anyway", true) && has(log.str(), "hello") && has(log.str(), "not confirmed: Install anyway"));
    CHECK(throws<Cancelled>([&] { p.ask("Host name"); }, "the answers do not say: Host name"));
    CHECK(throws<Cancelled>([&] { p.password("Password"); }) && throws<Cancelled>([&] { p.choose("Pick", {}); }));
  }
  fprintf(stderr, "%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
