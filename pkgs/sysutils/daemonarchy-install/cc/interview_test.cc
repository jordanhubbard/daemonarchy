// interview_test: the prompters (plain and the screens), password hashing, and the two interviews, driven by scripted answers.
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <exception>
#include <sstream>

#include "config.h"
#include "interview.h"
#include "screens.h"

using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
template <class F> static bool throws(F f, const std::string &what = "") {
  try { f(); } catch (const std::exception &e) { return what.empty() || has(e.what(), what); }
  return false;
}

template <class F> static bool throws_back(F f) {
  try { f(); } catch (const GoBack &) { return true; } catch (const std::exception &) { return false; }
  return false;
}

// ScreenPrompter on pipes: the keys are written first, the screens are read back.
struct Screens {
  int in_r, in_w, out_r, out_w;
  dtui::Options opt;
  std::unique_ptr<dtui::Terminal> term;
  std::unique_ptr<ScreenPrompter> p;
  explicit Screens(const std::string &keys) {
    int a[2], b[2];
    if (pipe(a) || pipe(b)) abort();
    in_r = a[0]; in_w = a[1]; out_r = b[0]; out_w = b[1];
    if (write(in_w, keys.data(), keys.size()) < 0) abort();
    close(in_w);
    opt.rows = 30; opt.cols = 100; opt.logo_path = "/nonexistent";
    term.reset(new dtui::Terminal(in_r, out_w, opt));
    p.reset(new ScreenPrompter(*term));
  }
  ~Screens() { close(in_r); close(out_r); close(out_w); }
  std::string drawn() {
    std::string s;
    char b[4096];
    ssize_t n;
    fcntl(out_r, F_SETFL, O_NONBLOCK);
    while ((n = read(out_r, b, sizeof b)) > 0) s.append(b, (size_t)n);
    return s;
  }
};

static const std::string HASH = "$6$abcdefgh$0123456789ABCDEFabcdef./0123456789ABCDEFabcdef./0123456789ABCDEFabcdef./0123456789ABCDEFabcdef./012";

static HashRun fake_hash(std::vector<std::string> *seen = nullptr) {
  return [seen](const std::vector<std::string> &argv, const std::string &input) {
    if (seen) { seen->push_back(input); seen->push_back(argv[0] + " " + argv[1] + " " + argv[2] + " " + argv[3]); }
    return HASH + "\n";
  };
}

// a prompter driven by a list of answers: passwords come from a separate list
static const char *g_case = "";
struct Plain {
  std::istringstream in;
  std::ostringstream out;
  std::vector<std::string> secrets;
  size_t next = 0;
  PlainPrompter p;
  Plain(const std::string &answers, std::vector<std::string> s = {})
      : in(answers), secrets(std::move(s)), p(&in, &out, [this](const std::string &) { return secrets.at(next++); }) {}
  ~Plain() {
    if (std::uncaught_exceptions()) fprintf(stderr, "--- case %s: the prompter ran dry; its last output:\n%s\n", g_case, out.str().substr(out.str().size() > 700 ? out.str().size() - 700 : 0).c_str());
  }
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

static int run_all() {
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

  // the screens: answers, defaults, cancellation
  {
    Screens s("answer\r");
    CHECK(s.p->ask("Host", "dflt") == "answer");
    Screens e("\r");
    CHECK(e.p->ask("Host", "dflt") == "dflt");
    Screens w("s3cret\r");
    CHECK(w.p->password("Pw") == "s3cret");
    CHECK(!has(w.drawn(), "s3cret"));
    Screens m("\x1b[B\r");
    CHECK(m.p->choose("Pick", {{"a", "Apple"}, {"b", "Banana"}}) == "b");
    std::string md = m.drawn();
    CHECK(has(md, "Apple") && has(md, "Banana"));
    Screens n("\r");
    n.p->say("hi");
    std::string nd = n.drawn();
    CHECK(has(nd, "hi") && has(nd, "[ OK ]"));
    Screens y("\r");
    CHECK(y.p->yesno("Sure", true));
    Screens yn("\r");
    CHECK(!yn.p->yesno("Sure", false));
    Screens no("n");
    CHECK(!no.p->yesno("Sure", true));
    Screens esc("\x1b");
    CHECK(throws([&] { esc.p->ask("Host"); }, "cancelled"));
    Screens eof("");
    CHECK(throws([&] { eof.p->choose("Pick", {{"a", "A"}}); }, "end of input"));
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

  // the interview: one screen after another
  {
    std::vector<Disk> disks = {disk("da0", 30, true), disk("nda0", 954), disk("nda1", 477, false, "/data")};
    std::vector<Profile> profiles = {profile("base-amd64", "amd64", "Base system"), profile("desktop-amd64", "amd64"), profile("base-aarch64", "aarch64")};
    InterviewEnv env;
    env.zoneinfo = "/nonexistent";                      // the built-in zone list
    env.keymaps = "/nonexistent";                       // no keymap files: the keyboard screen does not preview
    env.console_is_vt = [] { return true; };
    env.ram = 4 * GIB;
    env.user_exists = [](const std::string &n) { return n == "bob"; };
    env.kenv = [](const std::string &) { return std::string(); };
    std::vector<std::string> cues, keymaps;
    env.cue = [&](const std::string &c) { cues.push_back(c); };
    env.set_sound = [](const std::string &) {};
    env.load_keymap = [&](const std::string &m) { keymaps.push_back(m); };
    const std::string GOOD = "correct horse battery";
    Profile chosen = profile("base-amd64", "amd64");
    chosen.title = "Daemonarchy Base";
    // Enter takes the default everywhere: keyboard us, locale, zone, account alice, root = same password, no ssh key, host name, DHCP, the disk, the
    // recommended swap, the typed disk name, no sources, no reports, install now
    const std::string ENTERS = "\n\n\n\nalice\n\n\n\n\n\n\n\n\nnda0\n\n\n\n\n";
    g_case = "t";
    Plain t(ENTERS, {GOOD, GOOD});
    Json j = interview(t.p, disks, profiles, "amd64", {"https://a.example/dist"}, {"k:abc"}, &chosen, fake_hash(), env);
    CHECK(j.at("profile").s == "base-amd64" && j.at("disk").s == "nda0" && j.at("confirm_erase").s == "nda0");
    CHECK(j.at("keyboard").s == "us" && j.at("locale").s == "en_US.UTF-8" && j.at("timezone").s == "America/New_York");
    CHECK(j.at("hostname").s == "alice-daemonarchy" && j.at("swap_mib").i == 4096 && !j.at("ssh_enable").b);
    CHECK(j.at("root_password_hash").s == HASH && j.at("accounts").a.size() == 1 && j.at("accounts").a[0].at("name").s == "alice");
    CHECK(j.at("accounts").a[0].at("groups").a.size() == 1 && j.at("accounts").a[0].at("groups").a[0].s == "wheel" && !j.at("accounts").a[0].find("ssh_keys"));
    CHECK(!j.find("network") && !j.find("source"));
    CHECK(j.at("crash_reporting").at("install_failures").b == false && j.at("sources").a.size() == 1 && j.at("trusted_keys").a[0].s == "k:abc");
    CHECK(std::count(cues.begin(), cues.end(), "commit") == 1 && cues.back() == "commit");                      // the install was confirmed: one cue
    std::string o = t.out.str();
    CHECK(has(o, "1/10: Keyboard") && has(o, "7/10: Disk") && has(o, "10/10: Review") && has(o, "ERASED") && has(o, "nda0: 954 GiB"));
    CHECK(has(o, "Disk nda0") && !has(o, "da0  30") && !has(o, "nda1  477") && has(o, "Time zone: where are you?") && has(o, "swap space of 4 GiB"));
    CHECK(has(o, "Daemonarchy Base on the remaining"));
    InstallConfig c = parse_config(j);               // what the interview returns is a valid configuration
    CHECK(c.disk == "nda0" && c.accounts.size() == 1 && c.root_password_hash == HASH && c.keyboard == "us" && c.swap_mib == 4096);
    CHECK(!has(j.pretty(), GOOD));                   // never a plain password in the answers

    // choices: German keyboard, Berlin, own root password, an ssh key, static network, sources, reports, no swap
    size_t de = 0;
    for (size_t k = 0; k < keyboards().size(); k++) if (keyboards()[k].code == "de-latin1") de = k + 1;
    const std::string KEY = "ssh-ed25519 " + std::string(24, 'A') + " alice@laptop";
    g_case = "u";
    Plain u(std::to_string(de) + "\n\n6\n3\nalice\nAlice A\nn\nnot a key\n" + KEY + "\n\nbox\nn\neth0\n192.0.2.10/24\n192.0.2.1\n1.1.1.1 9.9.9.9\n1\n1\nnda0\ny\ny\ny\n\n",
            {GOOD, GOOD, "rootpw is long enough", "rootpw is long enough"});
    Json k = interview(u.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env);
    CHECK(k.at("keyboard").s == "de-latin1" && k.at("locale").s == "de_DE.UTF-8" && k.at("timezone").s == "Europe/Berlin");   // the layout suggests the language
    CHECK(k.at("accounts").a[0].at("full_name").s == "Alice A" && k.at("accounts").a[0].at("ssh_keys").a[0].s == KEY && k.at("ssh_enable").b);
    CHECK(has(u.out.str(), "not a public key line"));
    CHECK(k.at("hostname").s == "box" && k.at("swap_mib").i == 0 && k.at("network").at("mode").s == "static" && k.at("network").at("dns").a.size() == 2);
    CHECK(k.at("source").s == "git" && k.at("source_git").s == DEFAULT_SOURCE_GIT && k.at("crash_reporting").at("platform_success").b);
    CHECK(has(u.out.str(), "Install daemonarchy sources") && !has(u.out.str(), "Digest of the source set") && !has(u.out.str(), "Repository URL"));
    CHECK(parse_config(k).swap_mib == 0 && parse_config(k).accounts[0].ssh_keys.size() == 1);

    // Back: "<" at the account name returns to the zone screen, the answers stay as the defaults
    g_case = "bk";
    Plain bk("\n\n\n\n<\n\n\nalice\n\n\n\n\n\n\n\n\nnda0\n\n\n\n\n\n", {GOOD, GOOD});
    Json l = interview(bk.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env);
    CHECK(l.at("accounts").a[0].at("name").s == "alice" && has(bk.out.str(), "4/10: Account") && has(bk.out.str(), "3/10: Time zone"));
    size_t first = bk.out.str().find("3/10: Time zone");
    CHECK(bk.out.str().find("3/10: Time zone", first + 1) != std::string::npos);      // the zone screen was shown twice

    // the account screen refuses what the system would: a bad name, a reserved name, a name that exists
    g_case = "nm";
    Plain nm("\n\n\n\nBad Name\nroot\nbob\nalice\n\n\n\n\n\n\n\n\nnda0\n\n\n\n\n", {GOOD, GOOD});
    Json m = interview(nm.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env);
    CHECK(m.at("accounts").a[0].at("name").s == "alice" && has(nm.out.str(), "lower case letters") && has(nm.out.str(), "The name root is taken") && has(nm.out.str(), "The name bob is taken"));

    // a weak password needs a second look; the strength is in the question
    std::vector<std::string> asked;
    g_case = "wk";
    Plain wk("\n\n\n\nalice\n\nn\n\n\n\n\n\n\n\nnda0\n\n\n\n\n\n", {"changeme", "changeme", GOOD, GOOD});
    Json w = interview(wk.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env);
    CHECK(has(wk.out.str(), "This password is very weak") && has(wk.out.str(), "common word") && !has(wk.out.str(), "Password for root"));
    CHECK(w.at("accounts").a[0].at("password_hash").s == HASH);
    // a weak password the person insists on is accepted
    g_case = "ok";
    Plain ok("\n\n\n\nalice\n\ny\n\n\n\n\n\n\n\nnda0\n\n\n\n\n\n", {"changeme", "changeme"});
    CHECK(interview(ok.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env).at("accounts").a[0].at("password_hash").s == HASH);

    // the disk name is typed again until it matches
    g_case = "ty";
    Plain ty("\n\n\n\nalice\n\n\n\n\n\n\n\n\nnda1\n\n\nnda0\n\n\n\n\n", {GOOD, GOOD});
    CHECK(interview(ty.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env).at("disk").s == "nda0" && has(ty.out.str(), "did not match"));

    // the review can send you back to any screen: Change: Host name (item 6), answer again, and the later screens are asked again
    cues.clear();
    g_case = "rv";
    Plain rv(ENTERS.substr(0, ENTERS.size() - 1) + "6\nrenamed\n\n\n\nnda0\n\n\n\n\n", {GOOD, GOOD});
    Json rj = interview(rv.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env);
    CHECK(rj.at("hostname").s == "renamed" && has(rv.out.str(), "6. Change: Host name") && std::count(cues.begin(), cues.end(), "commit") == 1);

    // the keyboard preview: a layout with a keymap file is loaded live and kept or chosen again
    std::string kdir = "/tmp/interview_test_vt." + std::to_string(getpid());
    mkdir(kdir.c_str(), 0755);
    std::ofstream(kdir + "/de.kbd") << "x";
    env.keymaps = kdir;
    keymaps.clear();
    g_case = "pv";
    Plain pv(std::to_string(de) + "\ntest\nn\n" + std::to_string(de) + "\ntest\ny\n\n\n\nalice\n\n\n\n\n\n\n\n\nnda0\n\n\n\n\n\n", {GOOD, GOOD});
    Json pj = interview(pv.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env);
    CHECK(keymaps.size() == 2 && keymaps[0] == "de.kbd" && pj.at("keyboard").s == "de-latin1" && has(pv.out.str(), "Keep the layout German"));
    unlink((kdir + "/de.kbd").c_str());
    rmdir(kdir.c_str());

    // a console that is not a vt (serial, ssh) has no keymap to try: the layout is only recorded
    {
      std::string vdir = "/tmp/interview_test_vt2." + std::to_string(getpid());
      mkdir(vdir.c_str(), 0755);
      std::ofstream(vdir + "/de.kbd") << "x";
      InterviewEnv e2 = env;
      e2.keymaps = vdir;
      e2.console_is_vt = [] { return false; };
      keymaps.clear();
      g_case = "serial";
      Plain sr(std::to_string(de) + "\n" + ENTERS.substr(1), {GOOD, GOOD});
      CHECK(interview(sr.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), e2).at("keyboard").s == "de-latin1" && keymaps.empty() && !has(sr.out.str(), "Try the layout"));
      unlink((vdir + "/de.kbd").c_str());
      rmdir(vdir.c_str());
    }

    // the profile menu when nothing is chosen, a signed source set, refusals
    g_case = "pm";
    Plain pm("2\n" + ENTERS, {GOOD, GOOD});
    CHECK(interview(pm.p, disks, profiles, "amd64", {}, {}, nullptr, fake_hash(), env).at("profile").s == "desktop-amd64");
    Profile withset = profile("base-amd64", "amd64");
    withset.source_set = "deadbeef";
    g_case = "w2";
    Plain w2("\n\n\n\nalice\n\n\n\n\n\n\n\n\nnda0\ny\n\n\n\n", {GOOD, GOOD});
    CHECK(interview(w2.p, disks, profiles, "amd64", {}, {}, &withset, fake_hash(), env).at("source").s == "set");
    Plain nodisk("1\n");
    CHECK(throws([&] { interview(nodisk.p, {disk("da0", 30, true)}, profiles, "amd64", {}, {}, nullptr, fake_hash(), env); }, "no disk is free"));
    Plain noprof("");
    CHECK(throws([&] { interview(noprof.p, disks, {profile("x-aarch64", "aarch64")}, "amd64", {}, {}, nullptr, fake_hash(), env); }, "no profile for amd64"));
    Plain badpw("\n\n\n\nalice\n\n", {"a", "b", "c", "d", "e", "f"});
    CHECK(throws([&] { interview(badpw.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env); }, "no password was set"));
    Plain empty("\n\n\n\nalice\n\n", {"", "", "", "", "", ""});
    CHECK(throws([&] { interview(empty.p, disks, profiles, "amd64", {}, {}, &chosen, fake_hash(), env); }, "no password was set"));
  }

  // the screens of the interview: title, Back, the preselected item, long menus
  {
    Screens s("\r");
    s.p->step(1, 10, "Keyboard");
    CHECK(s.p->choose_from("Pick", {{"a", "A"}, {"b", "B"}}, "b") == "b");
    CHECK(has(s.drawn(), "Daemonarchy installer: step 1 of 10, Keyboard"));
    Screens first("\x1b");
    first.p->step(1, 10, "Keyboard");
    CHECK(throws([&] { first.p->ask("x"); }, "cancelled"));    // the first screen has no Back: Esc ends the interview
    Screens second("\x1b");
    second.p->step(2, 10, "Language");
    CHECK(throws_back([&] { second.p->ask("x"); }));
    Screens left("\x1b[D");
    left.p->step(2, 10, "Language");
    CHECK(throws_back([&] { left.p->choose("Pick", {{"a", "A"}}); }));
    Screens answer_no("n");
    answer_no.p->step(2, 10, "Language");
    CHECK(!answer_no.p->yesno("sure"));                                    // No is an answer, not Back
    std::vector<std::pair<std::string, std::string>> many;
    for (int n = 0; n < 46; n++) many.push_back({std::to_string(n), "item"});
    std::string keys;
    for (int n = 0; n < 20; n++) keys += "\x1b[B";
    Screens big(keys + "\r");
    CHECK(big.p->choose_from("Pick", many, "") == "20");                    // it scrolls
  }

  // the console prompter's header and Back, and the charm skin
  {
    Plain t("<\nx\n<\n");
    t.p.step(1, 3, "One");
    CHECK(has(t.out.str(), "== 1/3: One ==") && !has(t.out.str(), "goes back"));
    t.p.step(2, 3, "Two");
    CHECK(has(t.out.str(), "== 2/3: Two  (< goes back) =="));
    CHECK(throws_back([&] { t.p.ask("q"); }));
    CHECK(t.p.ask("q") == "x");
    Plain dflt("\n");
    CHECK(dflt.p.choose_from("Pick", {{"a", "A"}, {"b", "B"}}, "b") == "b" && has(dflt.out.str(), "Pick [2]"));       // Enter takes the preselected one
    std::vector<std::vector<std::string>> ran;
    int status = 0;
    std::ostringstream out2;
    std::istringstream in2("\n");
    PlainPrompter inner(&in2, &out2);
    CharmPrompter cp(inner, "charm_cli", [&](const std::vector<std::string> &argv) { ran.push_back(argv); return status; });
    cp.step(3, 10, "Time zone");
    CHECK(ran.size() == 1 && ran[0] == (std::vector<std::string>{"charm_cli", "transition", "Time zone"}) && has(out2.str(), "3/10: Time zone"));
    status = 127;                                                          // no charm on this image: the interview goes on unchanged
    cp.step(4, 10, "Account");
    CHECK(has(out2.str(), "4/10: Account") && cp.yesno("ok", true));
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

int main() {
  try {
    return run_all();
  } catch (const std::exception &e) {   // a screen that ran out of scripted answers says which
    fprintf(stderr, "uncaught: %s (after %d checks)\n", e.what(), checks);
    return 2;
  }
}
