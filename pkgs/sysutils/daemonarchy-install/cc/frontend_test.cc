// frontend_test: disk inventory parsing, the unattended `install` verb through real (scratch) sources, and that the
// events the runner emits are understood by the install screen's own model (system/installer-ui/progress_model.h).
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "apply.h"
#include "cli.h"
#include "frontend.h"
#include "job.h"
#include "interview.h"
#include "inventory.h"
#include "system/installer-ui/progress_model.h"

namespace fs = std::filesystem;
using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
static void spit(const std::string &p, const std::string &d) { fs::create_directories(fs::path(p).parent_path()); std::ofstream(p, std::ios::binary | std::ios::trunc) << d; }
static std::string trim(std::string s) { while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); return s; }
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
static std::string read_all(FILE *f) { fflush(f); rewind(f); std::string s; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); return s; }

static const char *GEOM =
    "Geom name: nda0\nProviders:\n1. Name: nda0\n   Mediasize: 1024209543168 (954G)\n   Sectorsize: 512\n   descr: Micron_2500_MTFDKBA1T0QGN\n   ident: 2526515F2B76\n\n"
    "Geom name: da0\nProviders:\n1. Name: da0\n   Mediasize: 31914983424 (30G)\n   Sectorsize: 512\n   descr: SanDisk Cruzer\n   ident: 4C530001\n\n"
    "Geom name: nda1\nProviders:\n1. Name: nda1\n   Mediasize: 512110190592 (477G)\n   Sectorsize: 512\n   descr: Spare disk\n";
static const char *LABELS = "                 Name  Status  Components\ngptid/2fdc2549-aaaa  N/A  nda0p1\n gpt/daemonarchy-efi  N/A  da0p1\n";
static const char *MOUNTS = "/dev/da0p2 on / (ufs, local, read-only)\ndevfs on /dev (devfs)\n/dev/gptid/2fdc2549-aaaa on /boot/efi (msdosfs, local)\n"
                            "tmpfs on /tmp (tmpfs, local)\n/dev/md0 on /mnt/x (ufs, local)\n";
static const char *ZPOOL = "  pool: scratch\n state: ONLINE\nconfig:\n\n\tNAME        STATE     READ WRITE CKSUM\n\tscratch     ONLINE       0     0     0\n"
                           "\t  nda1      ONLINE       0     0     0\n\nerrors: No known data errors\n";

int main() {
  // ---- inventory
  {
    auto disks = build_inventory(parse_geom_disks(GEOM), parse_label_status(LABELS), parse_mounts(MOUNTS), parse_zpool_devices(ZPOOL));
    std::map<std::string, Disk> by;
    for (auto &d : disks.first) by[d.name] = d;
    CHECK(by.size() == 3 && by["nda0"].size == 1024209543168LL && by["nda0"].model == "Micron_2500_MTFDKBA1T0QGN");
    CHECK(by["nda0"].in_use() && !by["nda0"].is_install_medium);     // /boot/efi through its gptid label
    CHECK(by["da0"].is_install_medium && by["da0"].in_use());         // root is da0p2
    CHECK(by["nda1"].in_use());                                        // an imported pool lives on it
    CHECK(disks.second.empty());
    auto u = build_inventory({{"nda0", 1, ""}}, {}, {{"diskid/WEIRD", "/x"}}, {});
    CHECK(u.second == std::vector<std::string>({"diskid/WEIRD"}));
    auto free_disks = build_inventory(parse_geom_disks(GEOM), {}, {}, {});
    bool all_free = true;
    for (auto &d : free_disks.first) if (d.in_use() || d.is_install_medium) all_free = false;
    CHECK(all_free);
    CHECK(parse_zpool_devices(ZPOOL) == std::vector<std::string>({"nda1"}));
  }

  // ---- the unattended verb over real sources
  const char *srcdir = getenv("TEST_SRCDIR");
  std::string base = (srcdir ? std::string(srcdir) + "/_main/pkgs/sysutils/daemonarchy-install/cc" : ".") + "/testdata/inst";
  std::string tmp = (fs::temp_directory_path() / "dinst-front-XXXXXX").string();
  std::vector<char> buf(tmp.begin(), tmp.end());
  buf.push_back(0);
  if (!mkdtemp(buf.data())) abort();
  tmp = buf.data();
  std::string KEY = trim(slurp(base + "/KEY")), digest = trim(slurp(base + "/good/DIGEST")), udigest = trim(slurp(base + "/unsigned-set/DIGEST"));
  const char *HASH = "$6$salt$yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy";
  std::string abi = Json::parse(slurp(base + "/good/info.json")).at("abi").s;

  auto files = [&](const std::string &name, const std::string &variant, const std::string &dg, Json over) {
    std::string d = tmp + "/" + name;
    fs::create_directories(d);
    fs::copy(base + "/" + variant + "/dist", d + "/dist", fs::copy_options::recursive);
    Json c = jobj();
    c.set("disk", jstr("nda0")); c.set("profile", jstr("base")); c.set("confirm_erase", jstr("nda0")); c.set("hostname", jstr("box"));
    c.set("root_password_hash", jstr(HASH)); c.set("sources", jarr({d + "/dist"})); c.set("trusted_keys", jarr({KEY}));
    for (auto &kv : over.o) c.set(kv.first, kv.second);
    spit(d + "/config.json", c.canonical());
    spit(d + "/disks.json", "{\"disks\":[{\"name\":\"nda0\",\"size\":" + std::to_string(17LL * GIB) + "}]}");
    spit(d + "/catalog.json", "{\"format\":\"daemonarchy-profiles/1\",\"profiles\":[{\"id\":\"base\",\"title\":\"Base\",\"arch\":\"amd64\",\"set\":\"" + dg + "\",\"abi\":\"" + abi +
                                  "\",\"min_disk_gib\":16}]}");
    return d;
  };
  auto invoke = [&](const std::string &d, std::vector<std::string> extra, bool with_catalog, std::string *out, std::string *err) {
    std::vector<std::string> a{"--config", d + "/config.json", "--disks", d + "/disks.json", "--arch", "amd64", "--ram-mib", "8192", "--altroot", d + "/target"};
    if (with_catalog) { a.push_back("--catalog"); a.push_back(d + "/catalog.json"); }
    a.insert(a.end(), extra.begin(), extra.end());
    FILE *o = tmpfile(), *e = tmpfile();
    int rc = install_main(a, o, e);
    *out = read_all(o);
    *err = read_all(e);
    fclose(o);
    fclose(e);
    return rc;
  };
  std::string out, err;
  {
    std::string d = files("dry", "good", digest, jobj());
    int rc0 = invoke(d, {"--dry-run"}, true, &out, &err);
    if (rc0) fprintf(stderr, "rc=%d err=%s\n", rc0, err.c_str());
    CHECK(rc0 == 0 && err.empty());
    CHECK(has(out, "Install plan (dry run") && has(out, "(verified)") && !has(out, HASH));
  }
  {   // the licence of a set: the packages it leaves out are read from its (signed) manifest; anything odd is ignored
    Json sm = Json::parse("{\"kind\":\"set\",\"name\":\"base\",\"version\":\"1\",\"paths\":[],\"license\":{\"withheld\":[{\"ref\":\"port:x11/nvidia-driver\",\"name\":\"abc-nvidia-driver-595\"},"
                          "{\"name\":\"bad name; rm\"},{\"ref\":\"x\"},7],\"no_sell\":[\"port:x11/nvidia-driver\"]}}");
    SetInfo si = make_set_info(std::string(64, 'a'), sm, {}, "amd64", "verified");
    CHECK(si.withheld == std::vector<std::string>({"abc-nvidia-driver-595"}));
    CHECK(make_set_info(std::string(64, 'a'), Json::parse("{\"kind\":\"set\",\"name\":\"b\",\"version\":\"1\",\"paths\":[]}"), {}, "amd64", "verified").withheld.empty());
  }
  {   // the catalog from a source
    std::string d = files("catsrc", "good", digest, jobj());
    fs::copy_file(d + "/catalog.json", d + "/dist/profiles.json");
    CHECK(invoke(d, {"--dry-run"}, false, &out, &err) == 0);
  }
  {   // interactive: scripted answers on standard input, real password hashing through openssl, the answers saved at 0600
    std::string probe;
    std::string d = files("inter", "good", digest, jobj());
    // profile, keyboard, language, region, zone, account, full name, the password twice (from standard input), root the same, no ssh key, ssh off, host name,
    // DHCP, the disk, the swap, the typed disk name, no sources, no reports, install
    std::string answers = "1\n\n\n\n\nalice\n\ncorrect horse battery\ncorrect horse battery\n\n\n\nbox\n\n\n\nnda0\n\n\n\n\n";
    spit(d + "/answers", answers);
    std::vector<std::string> a{"--disks", d + "/disks.json", "--arch", "amd64", "--ram-mib", "8192", "--altroot", d + "/target", "--catalog", d + "/catalog.json",
                               "--source", d + "/dist", "--trusted-key", KEY, "--save-config", d + "/saved.json", "--dry-run"};
    FILE *o = tmpfile(), *e = tmpfile();
    FILE *in = freopen((d + "/answers").c_str(), "r", stdin);
    int rc = in ? interactive_main(a, o, e) : -1;
    std::string iout = read_all(o), ierr = read_all(e);
    fclose(o); fclose(e);
    if (run_capture({"openssl", "version"}, nullptr, &probe) != 0) {
      fprintf(stderr, "SKIP: interactive (no openssl to hash the passwords; rc=%d)\n", rc);
    } else {
      if (rc) fprintf(stderr, "interactive rc=%d err=%s\n", rc, ierr.c_str());
      CHECK(rc == 0 && has(iout, "Install plan (dry run") && has(iout, "(verified)") && !has(iout, "correct horse"));
      std::string saved = slurp(d + "/saved.json");
      CHECK(has(saved, "\"root_password_hash\": \"$6$") && !has(saved, "correct horse"));
      struct stat st;
      CHECK(stat((d + "/saved.json").c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
      InstallConfig c = parse_config(Json::parse(saved));
      CHECK(c.disk == "nda0" && c.accounts.size() == 1 && c.accounts[0].name == "alice");
    }
    // unattended: the answers file says everything, nothing is read from standard input, the plan is the same
    {
      spit(d + "/daemonarchy-install.conf", std::string("disk=auto\nprofile=base\nusername=alice\npassword_hash=") + HASH + "\nhostname=unattended-box\ntimezone=Europe/Berlin\n"
                                            "keyboard=de\nlocale=de_DE.UTF-8\nswap_mib=2048\nssh_enable=true\nwifi_ssid=Home\n");
      std::vector<std::string> ua{"--disks", d + "/disks.json", "--arch", "amd64", "--ram-mib", "8192", "--altroot", d + "/target", "--catalog", d + "/catalog.json",
                                  "--source", d + "/dist", "--trusted-key", KEY, "--save-config", d + "/saved-unattended.json", "--dry-run", "--answers", d + "/daemonarchy-install.conf"};
      FILE *uo = tmpfile(), *ue = tmpfile();
      FILE *uin = freopen("/dev/null", "r", stdin);
      std::cin.clear();
      int urc = uin ? interactive_main(ua, uo, ue) : -1;
      std::string uout = read_all(uo), uerr = read_all(ue);
      fclose(uo); fclose(ue);
      if (urc) fprintf(stderr, "unattended rc=%d err=%s\n", urc, uerr.c_str());
      CHECK(urc == 0 && has(uout, "Install plan (dry run") && has(uout, "write-first-boot") && has(uerr, "wifi_ssid is read and ignored"));
      InstallConfig uc = parse_config(Json::parse(slurp(d + "/saved-unattended.json")));
      CHECK(uc.disk == "nda0" && uc.confirm_erase == "nda0" && uc.hostname == "unattended-box" && uc.keyboard == "de-latin1" && uc.swap_mib == 2048 && uc.ssh_enable);
      CHECK(uc.accounts.size() == 1 && uc.root_password_hash == HASH);
      // an answers file that is wrong or incomplete ends the install before anything is planned
      spit(d + "/bad.conf", "disk=nda9\nprofile=base\n");
      std::vector<std::string> bad(ua);
      bad.back() = d + "/bad.conf";
      FILE *bo = tmpfile(), *be = tmpfile();
      int brc = interactive_main(bad, bo, be);
      std::string berr = read_all(be);
      fclose(bo); fclose(be);
      CHECK(brc == 2 && has(berr, "nda9 is not a free disk"));
      std::vector<std::string> missing(ua);
      missing.back() = d + "/no-such-file";
      FILE *mo = tmpfile(), *me = tmpfile();
      int mrc = interactive_main(missing, mo, me);
      std::string merr = read_all(me);
      fclose(mo); fclose(me);
      CHECK(mrc == 2 && has(merr, "cannot read"));
    }
    // end of input is a cancellation, nothing planned
    spit(d + "/short", "1\n");
    FILE *o2 = tmpfile(), *e2 = tmpfile();
    FILE *in2 = freopen((d + "/short").c_str(), "r", stdin);
    int rc2 = in2 ? interactive_main(a, o2, e2) : -1;
    std::string out2 = read_all(o2), err2 = read_all(e2);
    fclose(o2); fclose(e2);
    CHECK(rc2 == 3 && out2.empty() && has(err2, "cancelled"));
    CHECK(interactive_main({"--config", "x"}, stdout, stderr) == 64);
    // not a dry run: the install is submitted as a farmd job from the saved answers; nothing runs in this process
    if (run_capture({"openssl", "version"}, nullptr, &probe) == 0) {
      struct Rec : JobBackend {
        std::vector<std::string> *sub; std::string *key;
        std::vector<Attempt> attempts(const std::string &) override { return {}; }
        std::string submit(const std::string &kind, const std::vector<std::string> &args, const std::string &job, int) override { *sub = args; *key = job + "/" + kind; return "t1"; }
        Attached attach(const std::string &) override { Attached a; a.outcome = Attached::Finished; a.exit_code = 0; return a; }
      };
      std::vector<std::string> sub, argv_job;
      std::string key;
      set_backend_override([&] { auto r = std::make_unique<Rec>(); r->sub = &sub; r->key = &key; return std::unique_ptr<JobBackend>(std::move(r)); });
      std::vector<std::string> b;
      for (auto &x : a) if (x != "--dry-run") b.push_back(x);
      b.insert(b.end(), {"--job", "t-inst"});
      FILE *o3 = tmpfile(), *e3 = tmpfile();
      std::cin.clear();   // the earlier short read left it at end of input
      FILE *in3 = freopen((d + "/answers").c_str(), "r", stdin);
      int rc3 = in3 ? interactive_main(b, o3, e3) : -1;
      std::string out3 = read_all(o3), err3 = read_all(e3);
      fclose(o3); fclose(e3);
      set_backend_override(nullptr);
      if (rc3) fprintf(stderr, "interactive job rc=%d err=%s\n", rc3, err3.c_str());
      CHECK(rc3 == 0 && key == "t-inst/dinst-install" && has(out3, "Installing") && has(out3, "whole disk is erased"));
      CHECK(sub.size() >= 3 && sub[0] == "install" && sub[1] == "--config" && sub[2] == d + "/saved.json");
      CHECK(std::find(sub.begin(), sub.end(), "--altroot") != sub.end() && std::find(sub.begin(), sub.end(), "--dry-run") == sub.end());
      CHECK(!fs::exists(d + "/target/etc"));
    }
  }
  {   // refusals exit 2 and say why
    Json o = jobj();
    o.set("trusted_keys", jarr({"someone-else:" + KEY.substr(KEY.find(':') + 1)}));   // another name for the same key: not trusted by name
    std::string d = files("refuse", "good", digest, o);
    CHECK(invoke(d, {"--dry-run"}, true, &out, &err) == 2 && out.empty() && has(err, "signature"));
    Json h = jobj();
    h.set("hostname", jstr("bad host"));
    std::string d2 = files("refuse2", "good", digest, h);
    CHECK(invoke(d2, {"--dry-run"}, true, &out, &err) == 2 && has(err, "hostname"));
  }
  {   // an unverified set is refused while planning: nothing ran
    std::string d = files("failed", "unsigned-set", udigest, jobj());
    CHECK(invoke(d, {}, true, &out, &err) == 2);
    CHECK(!fs::exists(d + "/target/nix"));
  }

  // ---- the events of a run are understood by the install screen's own model
  {
    std::string d = files("events", "good", digest, jobj());
    InstallConfig cfg = load_config(d + "/config.json");
    Json cat = Json::parse(slurp(d + "/catalog.json"));
    Disk disk;
    disk.name = "nda0";
    disk.size = 17 * GIB;
    SetInfo info = set_info_from_json(Json::parse(slurp(base + "/good/info.json")));
    Plan plan = build_plan(cfg, disk, parse_catalog(cat), info, "amd64", 8 * GIB, d + "/target");
    fs::create_directories(d + "/dev");
    { std::ofstream f(d + "/dev/nda0", std::ios::binary); f.seekp(17LL * GIB - 1); f.put('\0'); }
    fs::create_directories(d + "/medium/boot");
    spit(d + "/medium/boot/loader.efi", "MZ");
    FILE *ev = tmpfile();
    Context c;
    c.config = &cfg;
    c.events = ev;
    c.dev_root = d + "/dev";
    c.medium_root = d + "/medium";
    c.machine = "amd64";
    c.exec = [](const std::vector<std::string> &argv, const std::string *) {
      if (argv.size() > 2 && argv[0] == "mkdir") fs::create_directories(argv[2]);
      if (argv.size() > 3 && argv[0] == "pw" && std::find(argv.begin(), argv.end(), "useradd") != argv.end()) {
        std::string t = argv[2], n = argv[std::find(argv.begin(), argv.end(), "-n") - argv.begin() + 1];
        fs::create_directories(t + "/etc");
        std::ofstream(t + "/etc/master.passwd", std::ios::app) << n << ":*:" << getuid() << ":" << getgid() << "::0:0:" << n << ":/home/" << n << ":/bin/sh\n";
      }
    };
    Runner(c).run(plan);
    dainstall::Progress state;
    std::vector<std::string> phases;
    std::optional<dainstall::Meter> last_meter;
    std::istringstream in(read_all(ev));
    std::string line;
    bool progress_line = false;
    while (std::getline(in, line)) {
      state.line(line);
      if (phases.empty() || phases.back() != state.phase) phases.push_back(state.phase);
      if (state.phase == "install" && state.meter) last_meter = state.meter;
      if (line.rfind("@@progress ", 0) == 0) progress_line = true;
    }
    CHECK(!state.failed && state.warning.empty());
    CHECK(state.target_disk == "nda0" && state.target_pool == "zroot");
    CHECK(phases == std::vector<std::string>({"start", "disk", "fetch", "install", "loader", "config", "user", "finish"}));
    CHECK(state.plan && state.plan->packages == 3);
    CHECK(last_meter && last_meter->label == "Unpacking" && last_meter->current == last_meter->total);   // the counter reached its total
    CHECK(progress_line);
    fclose(ev);
  }

  std::error_code ec;
  for (auto &e : fs::recursive_directory_iterator(tmp, fs::directory_options::skip_permission_denied, ec))
    if (fs::is_directory(e.symlink_status(ec))) fs::permissions(e.path(), fs::perms::owner_all, fs::perm_options::add, ec);
  fs::remove_all(tmp, ec);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
