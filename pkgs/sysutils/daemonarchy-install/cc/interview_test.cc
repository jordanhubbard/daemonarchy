// interview_test: the prompters (plain and bsddialog), password hashing, and the two interviews, driven by scripted answers.
#include <cstdio>
#include <sstream>

#include "config.h"
#include "interview.h"

using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
template <class F> static bool throws(F f, const std::string &what = "") {
  try { f(); } catch (const std::exception &e) { return what.empty() || has(e.what(), what); }
  return false;
}

static const std::string HASH = "$6$abcdefgh$0123456789ABCDEFabcdef./0123456789ABCDEFabcdef./0123456789ABCDEFabcdef./0123456789ABCDEFabcdef./012";

static HashRun fake_hash(std::vector<std::string> *seen = nullptr) {
  return [seen](const std::vector<std::string> &argv, const std::string &input) {
    if (seen) { seen->push_back(input); seen->push_back(argv[0] + " " + argv[1] + " " + argv[2] + " " + argv[3]); }
    return HASH + "\n";
  };
}

// a prompter driven by a list of answers: passwords come from a separate list
struct Plain {
  std::istringstream in;
  std::ostringstream out;
  std::vector<std::string> secrets;
  size_t next = 0;
  PlainPrompter p;
  Plain(const std::string &answers, std::vector<std::string> s = {})
      : in(answers), secrets(std::move(s)), p(&in, &out, [this](const std::string &) { return secrets.at(next++); }) {}
};

static Disk disk(const std::string &name, int64_t gib, bool medium = false, const std::string &mount = "") {
  Disk d;
  d.name = name;
  d.size = gib * GIB;
  d.model = "Model " + name;
  d.is_install_medium = medium;
  if (!mount.empty()) d.partitions.push_back({name + "p1", GIB, "freebsd-ufs", mount});
  return d;
}
static Profile profile(const std::string &id, const std::string &arch, const std::string &desc = "") {
  Profile p;
  p.id = id;
  p.title = id + " title";
  p.arch = arch;
  p.description = desc;
  return p;
}

int main() {
  // plain prompter
  {
    Plain t("\nhello\n\ny\nn\n\n");
    CHECK(t.p.ask("Name", "dflt") == "dflt");
    CHECK(t.p.ask("Name", "dflt") == "hello");
    CHECK(t.p.yesno("Q", true) == true);          // empty: default
    CHECK(t.p.yesno("Q", false) == true);         // y
    CHECK(t.p.yesno("Q", true) == false);         // n
    CHECK(has(t.out.str(), "Name [dflt]: ") && has(t.out.str(), "Q (Y/n)") && has(t.out.str(), "Q (y/N)"));
  }
  {
    Plain t("x\n9\n0\n2\n");
    std::string k = t.p.choose("Pick", {{"a", "Apple"}, {"b", "Banana"}});
    CHECK(k == "b" && has(t.out.str(), "1. Apple") && has(t.out.str(), "Choose a number from 1 to 2."));
    Plain d("\n");
    CHECK(d.p.choose("Pick", {{"a", "Apple"}, {"b", "Banana"}}) == "a");      // default 1
    Plain e("");
    CHECK(throws([&] { e.p.ask("x"); }, "end of input"));
    Plain s("", {"pw"});
    CHECK(s.p.password("Password") == "pw");
  }

  // bsddialog: the arguments and cancellation
  {
    std::vector<std::vector<std::string>> calls;
    int rc = 0;
    std::string reply = "answer\n";
    DialogPrompter d("bsddialog", [&](const std::vector<std::string> &argv, std::string *out) { calls.push_back(argv); *out = reply; return rc; });
    CHECK(d.ask("Host", "dflt") == "answer");
    CHECK(calls.back() == (std::vector<std::string>{"bsddialog", "--stdout", "--inputbox", "Host", "0", "0", "dflt"}));
    reply = "";
    CHECK(d.ask("Host", "dflt") == "dflt");
    reply = "s3cret\n";
    CHECK(d.password("Pw") == "s3cret");
    CHECK(calls.back() == (std::vector<std::string>{"bsddialog", "--stdout", "--insecure", "--passwordbox", "Pw", "0", "0"}));
    reply = "b\n";
    CHECK(d.choose("Pick", {{"a", "Apple"}, {"b", "Banana"}}) == "b");
    CHECK(calls.back() == (std::vector<std::string>{"bsddialog", "--stdout", "--menu", "Pick", "0", "0", "2", "a", "Apple", "b", "Banana"}));
    d.say("hi");
    CHECK(calls.back() == (std::vector<std::string>{"bsddialog", "--stdout", "--msgbox", "hi", "0", "0"}));
    CHECK(d.yesno("Sure", true) && calls.back() == (std::vector<std::string>{"bsddialog", "--yesno", "Sure", "0", "0"}));
    d.yesno("Sure", false);
    CHECK(calls.back() == (std::vector<std::string>{"bsddialog", "--default-no", "--yesno", "Sure", "0", "0"}));
    rc = 1;
    CHECK(!d.yesno("Sure", true));
    CHECK(throws([&] { d.ask("Host"); }, "cancelled"));
    CHECK(throws([&] { d.choose("Pick", {{"a", "A"}}); }, "cancelled"));
  }

  // password hashing: the password is on stdin only
  {
    std::vector<std::string> seen;
    CHECK(hash_password("hunter2", fake_hash(&seen)) == HASH);
    CHECK(seen[0] == "hunter2\n" && seen[1] == "openssl passwd -6 -stdin");
    CHECK(throws([] { hash_password("x", [](const std::vector<std::string> &, const std::string &) { return std::string("plain\n"); }); }, "not a crypt hash"));
    std::string out;
    std::string in = "x\n";
    if (run_capture({"cat"}, &in, &out) == 0) CHECK(out == "x\n");
    CHECK(run_capture({"sh", "-c", "exit 3"}, nullptr, &out) == 3);
    CHECK(run_capture({"/nonexistent/binary"}, nullptr, &out) == 127);
    std::string real;
    if (run_capture({"openssl", "version"}, nullptr, &real) == 0) {
      std::string h = hash_password("hunter2");
      CHECK(h.rfind("$6$", 0) == 0 && h.find("hunter2") == std::string::npos);
    }
  }

  // the interview
  {
    std::vector<Disk> disks = {disk("da0", 30, true), disk("nda0", 954), disk("nda1", 477, false, "/data")};
    std::vector<Profile> profiles = {profile("base-amd64", "amd64", "Base system"), profile("desktop-amd64", "amd64"), profile("base-aarch64", "aarch64")};
    // profile 2, the only free disk, typed confirmation, host, user, tz, DHCP, no source, privacy answers
    Plain t("2\n1\nnda0\nhost1\nalice\nEurope/Berlin\n\n\ny\nn\n", {"rootpw", "rootpw", "alicepw", "alicepw"});
    Json j = interview(t.p, disks, profiles, "amd64", {"https://a.example/dist"}, {"k:abc"}, nullptr, fake_hash());
    CHECK(j.at("profile").s == "desktop-amd64" && j.at("disk").s == "nda0" && j.at("confirm_erase").s == "nda0");
    CHECK(j.at("hostname").s == "host1" && j.at("timezone").s == "Europe/Berlin" && j.at("root_password_hash").s == HASH);
    CHECK(j.at("accounts").a.size() == 1 && j.at("accounts").a[0].at("name").s == "alice" && j.at("accounts").a[0].at("groups").a.size() == 2 && j.at("accounts").a[0].at("groups").a[0].s == "wheel" && j.at("accounts").a[0].at("groups").a[1].s == "video");
    CHECK(!j.find("network") && !j.find("source"));
    CHECK(j.at("crash_reporting").at("install_failures").b == true && j.at("crash_reporting").at("platform_success").b == false);
    CHECK(j.at("sources").a.size() == 1 && j.at("trusted_keys").a[0].s == "k:abc");
    CHECK(has(t.out.str(), "ERASED") && has(t.out.str(), "Base system") && !has(t.out.str(), "da0  30") && !has(t.out.str(), "nda1  477"));
    InstallConfig c = parse_config(j);               // what the interview returns is a valid configuration
    CHECK(c.disk == "nda0" && c.accounts.size() == 1 && c.root_password_hash == HASH);
    CHECK(!has(j.pretty(), "rootpw") && !has(j.pretty(), "alicepw"));      // never a plain password in the answers

    // chosen profile (the menu is not shown), static network, "Install daemonarchy sources" answered yes (one dialog, nothing asked after it), no extra account
    Profile chosen = profile("base-amd64", "amd64");
    Plain u("1\nnda0\nh\n\nUTC\nn\neth0\n192.0.2.10/24\n192.0.2.1\n1.1.1.1 9.9.9.9\ny\nn\nn\n", {"p", "p"});
    Json k = interview(u.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash());
    CHECK(k.at("profile").s == "base-amd64" && !k.find("accounts"));
    CHECK(k.at("network").at("mode").s == "static" && k.at("network").at("dns").a.size() == 2 && k.at("network").at("gateway").s == "192.0.2.1");
    CHECK(k.at("source").s == "git" && k.at("source_git").s == DEFAULT_SOURCE_GIT);   // no signed set in the profile: the public repository
    CHECK(has(u.out.str(), "Install daemonarchy sources") && !has(u.out.str(), "Digest of the source set") && !has(u.out.str(), "Repository URL"));

    // without a profile that names a signed source set the answer is the public repository: there is nothing more to ask
    Plain v("1\n1\nnda0\nh\n\nUTC\ny\ny\nn\nn\n", {"p", "p"});
    Json s1 = interview(v.p, disks, profiles, "amd64", {}, {}, nullptr, fake_hash());
    CHECK(s1.at("source").s == "git" && s1.at("source_git").s == DEFAULT_SOURCE_GIT && !s1.find("source_set"));
    Profile withset = profile("base-amd64", "amd64");
    withset.source_set = "deadbeef";
    Plain w("1\nnda0\nh\n\nUTC\ny\ny\nn\nn\n", {"p", "p"});
    Json s2 = interview(w.p, disks, profiles, "amd64", {}, {}, &withset, fake_hash());
    CHECK(s2.at("source").s == "set" && !s2.find("source_set"));

    // refusals
    Plain nodisk("1\n");
    CHECK(throws([&] { interview(nodisk.p, {disk("da0", 30, true)}, profiles, "amd64", {}, {}, nullptr, fake_hash()); }, "no disk is free"));
    Plain noprof("");
    CHECK(throws([&] { interview(noprof.p, disks, {profile("x-aarch64", "aarch64")}, "amd64", {}, {}, nullptr, fake_hash()); }, "no profile for amd64"));
    Plain badpw("1\n1\nnda0\nh\n\nUTC\n", {"a", "b", "c", "d", "e", "f"});
    CHECK(throws([&] { interview(badpw.p, disks, profiles, "amd64", {}, {}, nullptr, fake_hash()); }, "no password was set"));
    Plain empty("1\n1\nnda0\nh\n\nUTC\n", {"", "", "", "", "", ""});
    CHECK(throws([&] { interview(empty.p, disks, profiles, "amd64", {}, {}, nullptr, fake_hash()); }, "no password was set"));
  }

  // the migration interview
  {
    Plain t("2\nhttps://git.example/r\n");
    Json j = migrate_interview(t.p, {"s"}, {"k:1"});
    CHECK(j.at("source").s == "git" && j.at("source_git").s == "https://git.example/r" && !j.find("source_set") && j.at("sources").a.size() == 1);
    Plain u("1\nabc\n");
    Json k = migrate_interview(u.p, {}, {});
    CHECK(k.at("source").s == "set" && k.at("source_set").s == "abc");
  }

  fprintf(stderr, "%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
