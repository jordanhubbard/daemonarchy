// unit_test: configuration, catalog, layout, boot entries and the plan, ported from tests/installer-plan.py (the Python engine's unit tests).
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <set>
#include <fstream>
#include <sstream>

#include "cli.h"
#include "frontend.h"
#include "plan.h"

using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
template <class E = std::exception, class F> static bool throws(F f, const std::string &what = "") {
  try { f(); } catch (const E &e) { return what.empty() || has(e.what(), what); }
  return false;
}
static std::string read_all(FILE *f) { fflush(f); rewind(f); std::string s; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); return s; }
static bool contains(const std::vector<std::string> &v, const std::string &x) { for (auto &s : v) if (s == x) return true; return false; }

static const std::string SET(64, 'a'), HASH = "$6$salt$" + std::string(40, 'x'), PUBKEY = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIexample alice@example";

// a configuration with some fields replaced: `over` is a JSON object text merged over the defaults
static Json config_json(const std::string &over = "{}") {
  Json d = Json::parse("{\"disk\":\"nda0\",\"profile\":\"base\",\"confirm_erase\":\"nda0\",\"hostname\":\"box\",\"timezone\":\"Europe/Berlin\",\"root_password_hash\":\"" + HASH +
                       "\",\"accounts\":[{\"name\":\"alice\",\"password_hash\":\"" + HASH + "\",\"ssh_keys\":[\"" + PUBKEY + "\"],\"groups\":[\"wheel\"]}],"
                       "\"sources\":[\"discover\",\"https://cache.example/dist\"],\"trusted_keys\":[\"daemonarchy-release-1:AAAA+/==\"]}");
  for (auto &kv : Json::parse(over).o) d.set(kv.first, kv.second);
  return d;
}
static InstallConfig cfg(const std::string &over = "{}") { return parse_config(config_json(over)); }

static Json catalog_json() {
  return Json::parse("{\"format\":\"daemonarchy-profiles/1\",\"profiles\":["
                     "{\"id\":\"base\",\"title\":\"Base system\",\"arch\":\"amd64\",\"set\":\"" + SET + "\",\"abi\":\"freebsd16.0-amd64-x\",\"min_disk_gib\":16},"
                     "{\"id\":\"base-arm\",\"title\":\"Base system (arm64)\",\"arch\":\"aarch64\",\"set\":\"" + std::string(64, 'b') + "\",\"abi\":\"freebsd16.0-aarch64-x\"}]}");
}
static Disk disk(const std::string &name = "nda0", int64_t size = 256 * GIB) { Disk d; d.name = name; d.size = size; d.model = "TestDisk"; return d; }
static SetInfo set_info(const std::string &digest = SET, const std::string &arch = "amd64", const std::string &abi = "freebsd16.0-amd64-x", const std::string &sig = "verified",
                        int64_t nar = 3 * GIB, const std::string &name = "base") {
  SetInfo s;
  s.digest = digest; s.name = name; s.version = "1.7.0"; s.paths = 120; s.nar_bytes = nar; s.arch = arch; s.abi = abi; s.signature = sig;
  return s;
}
static Plan make_plan(const InstallConfig &c, const Disk &d, const SetInfo &info, const std::string &arch = "amd64", int64_t ram = 8 * GIB) {
  return build_plan(c, d, parse_catalog(catalog_json()), info, arch, ram);
}
static Plan make_plan() { return make_plan(cfg(), disk(), set_info()); }
static std::map<std::string, const Step *> by_id(const Plan &p) { std::map<std::string, const Step *> m; for (auto &s : p.steps) m[s.id] = &s; return m; }
static std::string pos_of(const Plan &p, const std::string &id) { for (size_t i = 0; i < p.steps.size(); i++) if (p.steps[i].id == id) return std::to_string(i); return "-1"; }
static int idx(const Plan &p, const std::string &id) { return std::stoi(pos_of(p, id)); }

int main() {
  // ---- configuration
  {
    InstallConfig c = cfg();
    CHECK(c.keyboard == "us" && c.locale == "en_US.UTF-8" && !c.ssh_enable);
    CHECK(cfg("{\"keyboard\":\"de\"}").keyboard == "de-latin1" && cfg("{\"keyboard\":\"German\"}").keyboard == "de-latin1");   // legacy code and label become the code
    CHECK(cfg("{\"locale\":\"de_DE.UTF-8\",\"ssh_enable\":true,\"swap_mib\":0}").ssh_enable);
    CHECK(throws([] { cfg("{\"keyboard\":\"klingon\"}"); }, "keyboard") && throws([] { cfg("{\"locale\":\"en_US\"}"); }, "locale"));
    CHECK(throws([] { cfg("{\"swap_mib\":70000}"); }, "swap_mib") && throws([] { cfg("{\"ssh_enable\":\"yes\"}"); }, "ssh_enable"));
    CHECK(cfg("{\"keyboard\":\"fr\"}").redacted().at("keyboard").s == "fr-latin1");
    CHECK(c.pool == "zroot" && c.boot_environment == "default" && c.esp_mib == 1024 && c.swap_mib == 4096);
    CHECK(!c.crash_reporting.install_failures && !c.crash_reporting.platform_success && c.accounts[0].name == "alice");
    struct { const char *over, *word; } bad[] = {
        {"{\"disk\":\"/dev/nda0\"}", "disk"}, {"{\"hostname\":\"bad host\"}", "hostname"}, {"{\"root_password_hash\":\"hunter2\"}", "root_password_hash"},
        {"{\"pool\":\"mirror\"}", "pool"}, {"{\"esp_mib\":100}", "esp_mib"}, {"{\"compression\":\"gzip\"}", "compression"}, {"{\"timezone\":\"../etc\"}", "timezone"},
        {"{\"surprise\":1}", "surprise"}, {"{\"sources\":[\"ftp://x\"]}", "sources"}, {"{\"trusted_keys\":[\"nokey\"]}", "trusted_keys"},
        {"{\"accounts\":[{\"name\":\"root\"}]}", "accounts"}, {"{\"accounts\":[{\"name\":\"Bad Name\"}]}", "accounts"},
        {"{\"accounts\":[{\"name\":\"a\",\"password_hash\":\"plain\"}]}", "password_hash"},
        {"{\"accounts\":[{\"name\":\"a\",\"ssh_keys\":[\"-----BEGIN OPENSSH PRIVATE KEY-----\"]}]}", "ssh_keys"},
        {"{\"accounts\":[{\"name\":\"a\"},{\"name\":\"a\"}]}", "duplicate"}, {"{\"network\":{\"mode\":\"static\"}}", "static"},
        {"{\"crash_reporting\":{\"x\":true}}", "crash_reporting"}};
    for (auto &b : bad) {
      bool ok = throws<ConfigError>([&] { cfg(b.over); }, b.word);
      if (!ok) fprintf(stderr, "no refusal naming %s for %s\n", b.word, b.over);
      CHECK(ok);
    }
    std::string shown = c.redacted().canonical();
    CHECK(!has(shown, HASH) && has(shown, "<set>"));
    std::string tmp = std::string("/tmp/dinst-unit-") + std::to_string(getpid()) + ".json";
    { std::ofstream(tmp) << "{nope"; }
    CHECK(throws<ConfigError>([&] { load_config(tmp); }) || throws([&] { load_config(tmp); }));
    remove(tmp.c_str());
  }

  // ---- catalog
  {
    auto profiles = parse_catalog(catalog_json());
    CHECK(select_profile(profiles, "base", "amd64").min_disk == 16 * GIB);
    CHECK(throws<CatalogError>([&] { select_profile(profiles, "base", "aarch64"); }, "amd64"));
    CHECK(throws<CatalogError>([&] { select_profile(profiles, "nope", "amd64"); }, "base"));
    Json bad = catalog_json();
    bad.o.clear();
    for (const char *t : {"{\"format\":\"daemonarchy-profiles/1\",\"profiles\":[{\"id\":\"a\",\"arch\":\"amd64\",\"set\":\"xyz\"}]}", "{\"format\":\"other\"}",
                          "{\"format\":\"daemonarchy-profiles/1\",\"profiles\":[{\"id\":\"a\",\"arch\":\"i386\",\"set\":\"AAAA\"}]}"})
      CHECK(throws<CatalogError>([&] { parse_catalog(Json::parse(t)); }) || throws([&] { parse_catalog(Json::parse(t)); }));
    std::string dup = "{\"format\":\"daemonarchy-profiles/1\",\"profiles\":[{\"id\":\"a\",\"arch\":\"amd64\",\"set\":\"" + SET + "\"},{\"id\":\"a\",\"arch\":\"amd64\",\"set\":\"" + SET + "\"}]}";
    CHECK(throws([&] { parse_catalog(Json::parse(dup)); }));
    Json sm = Json::parse("{\"kind\":\"set\",\"name\":\"base\",\"version\":\"1\",\"paths\":[\"p1\",\"p2\"]}");
    std::map<std::string, Json> pm = {{"p1", Json::parse("{\"narSize\":10,\"abi\":\"x\"}")}, {"p2", Json::parse("{\"narSize\":32,\"abi\":\"x\"}")}};
    SetInfo info = make_set_info(SET, sm, pm, "amd64", "verified");
    CHECK(info.paths == 2 && info.nar_bytes == 42 && info.abi == "x");
    pm["p2"] = Json::parse("{\"narSize\":32,\"abi\":\"y\"}");
    CHECK(throws([&] { make_set_info(SET, sm, pm, "amd64"); }));
    CHECK(throws([&] { make_set_info(SET, sm, {{"p1", pm["p1"]}}, "amd64"); }));
  }

  // ---- layout
  {
    auto lay = [&](const Disk &d = disk(), const std::string &over = "{}") { return plan_layout(cfg(over), d, 16 * GIB); };
    Layout with_swap = lay(), no_swap = lay(disk(), "{\"swap_mib\":0}");
    auto shape = [](const Layout &l) { std::string s; for (auto &p : l.partitions) s += std::to_string(p.index) + ":" + p.type + " "; return s; };
    CHECK(shape(with_swap) == "1:efi 2:freebsd-swap 3:freebsd-zfs " && shape(no_swap) == "1:efi 3:freebsd-zfs ");
    CHECK(!has(shape(with_swap), "freebsd-boot"));
    std::map<std::string, Dataset> ds;
    for (auto &d : with_swap.datasets) ds[d.name] = d;
    CHECK(!ds["nix"].in_boot_environment && ds["ROOT/default"].in_boot_environment && ds["ROOT/default"].mountpoint == "/" && ds["ROOT/default"].canmount == "noauto");
    Disk medium = disk(); medium.is_install_medium = true;
    Disk mounted = disk(); mounted.partitions.push_back({"nda0p2", GIB, "freebsd-zfs", "/mnt/data"});
    CHECK(throws<LayoutError>([&] { lay(medium); }, "medium"));
    CHECK(throws<LayoutError>([&] { lay(mounted); }, "mounted"));
    CHECK(throws<LayoutError>([&] { lay(disk("nda0", 10 * GIB)); }, "at least"));
    CHECK(throws<LayoutError>([&] { lay(disk(), "{\"confirm_erase\":\"\"}"); }, "confirm_erase"));
    CHECK(throws<LayoutError>([&] { lay(disk(), "{\"confirm_erase\":\"nda1\"}"); }, "confirm_erase"));
    CHECK(throws<LayoutError>([&] { lay(disk("nda0", 17 * GIB), "{\"esp_mib\":4096,\"swap_mib\":8192}"); }, "pool"));
    CHECK(throws<LayoutError>([&] { lay(disk("nda1")); }, "names nda0"));
    Disk removable = disk(); removable.removable = true;
    bool w1 = false, w2 = false;
    for (auto &w : lay(removable).warnings) w1 = w1 || has(w, "removable");
    for (auto &w : lay(disk("nda0", 40 * GIB), "{\"swap_mib\":20480}").warnings) w2 = w2 || has(w, "swap");
    CHECK(w1 && w2);
  }

  // ---- boot entries
  {
    auto entry = [&] {
      BootEntry e;
      e.profile = "base"; e.generation = 2; e.title = "Base (generation 2)"; e.set_digest = SET; e.kernel = "nix/gen-2/kernel"; e.root = "zroot/ROOT/default";
      e.modules = {"nix/gen-2/zfs.ko", "nix/gen-2/opensolaris.ko"}; e.env = {{"console", "efi,comconsole"}};
      return e;
    };
    BootEntry e = entry();
    e.dtb = "nix/gen-2/board.dtb"; e.interim = true;
    std::string text = e.render();
    CHECK(has(text, "env vfs.root.mountfrom=zfs:zroot/ROOT/default"));
    CHECK(parse_boot_entry(text).render() == text && parse_boot_entry(text).dtb == e.dtb && parse_boot_entry(text).interim);
    CHECK(e.name() == "base-2.conf" && e.path() == "EFI/daemonarchy/entries/base-2.conf");
    BootEntry c = entry();
    c.env = {{"vfs.root.mountfrom", "zfs:zroot/ROOT/other"}};
    CHECK(parse_boot_entry(c.render()).render() == c.render() && has(c.render(), "zfs:zroot/ROOT/other") && !has(c.render(), "zfs:zroot/ROOT/default"));
    std::vector<std::function<void(BootEntry &)>> mut = {
        [](BootEntry &x) { x.kernel = "/abs/kernel"; }, [](BootEntry &x) { x.kernel = "../up"; }, [](BootEntry &x) { x.title = "two\nlines"; },
        [](BootEntry &x) { x.generation = 0; }, [](BootEntry &x) { x.set_digest = "short"; }, [](BootEntry &x) { x.root = "zroot"; },
        [](BootEntry &x) { x.modules = {"a b"}; }, [](BootEntry &x) { x.env = {{"bad name", "x"}}; }, [](BootEntry &x) { x.profile = "Bad"; }};
    for (auto &m : mut) { BootEntry x = entry(); m(x); CHECK(throws<EntryError>([&] { x.check(); })); }
    auto replace = [](std::string s, const std::string &a, const std::string &b) { size_t i = s.find(a); if (i != std::string::npos) s.replace(i, a.size(), b); return s; };
    std::string t = entry().render();
    for (const std::string &bad : {replace(t, "format daemonarchy-boot-entry/1", "format x/2"), t + "kernel again\n", t + "bogus line\n", replace(t, "root zroot/ROOT/default\n", "")})
      CHECK(throws<EntryError>([&] { parse_boot_entry(bad); }));
  }

  // ---- the plan
  {
    Plan p = make_plan();
    const char *pairs[][2] = {{"preflight", "capacity"}, {"capacity", "gpart-destroy"}, {"gpart-create", "pool"}, {"pool", "mount-root"}, {"mount-root", "esp-mount"},
                              {"esp-mount", "fetch-set"}, {"fetch-set", "unpack-set"}, {"unpack-set", "layout-files"}, {"layout-files", "generation"},
                              {"generation", "boot-entry"}, {"boot-entry", "configure"}, {"accounts", "rescue"}, {"rescue", "verify"}, {"verify", "esp-unmount"}, {"esp-unmount", "pool-export"}};
    for (auto &pr : pairs) CHECK(idx(p, pr[0]) >= 0 && idx(p, pr[0]) < idx(p, pr[1]));
    std::set<std::string> ids;
    for (auto &s : p.steps) ids.insert(s.id);
    CHECK(ids.size() == p.steps.size());
    const std::vector<std::string> order = {"start", "disk", "fetch", "install", "loader", "config", "user", "finish"};
    int last = -1;
    bool sorted = true;
    for (auto &s : p.steps) {
      int at = (int)(std::find(order.begin(), order.end(), s.phase) - order.begin());
      sorted = sorted && at >= last;
      last = at;
    }
    CHECK(sorted);
    CHECK(p.summary.at("destructive").a.size() == 2 && p.summary.at("destructive").a[0].s == "capacity" && p.summary.at("destructive").a[1].s == "gpart-destroy");
    for (auto &s : p.steps) {
      if (s.destructive) CHECK(s.phase == "disk");
      if (s.kind == "exec") CHECK(!s.argv.empty());
      else CHECK(!s.name.empty() && s.argv.empty());
    }
    auto by = by_id(p);
    auto &a1 = by["gpart-add-1"]->argv;
    CHECK((std::vector<std::string>(a1.begin(), a1.begin() + 8) == std::vector<std::string>{"gpart", "add", "-i", "1", "-t", "efi", "-a", "1m"}) && contains(a1, "1024m"));
    CHECK(by["gpart-add-3"]->argv.back() == "nda0" && !contains(by["gpart-add-3"]->argv, "-s"));
    auto &pa = by["pool"]->argv;
    CHECK(pa[pa.size() - 2] == "zroot" && pa.back() == "/dev/nda0p3" && contains(pa, "altroot=/mnt"));
    auto &ba = by["bootfs"]->argv;
    CHECK(ba[ba.size() - 2] == "bootfs=zroot/ROOT/default" && ba.back() == "zroot" && by["zfs-nix"]->argv.back() == "zroot/nix");
    // datasets are mounted one by one
    std::vector<std::string> mounted;
    for (auto &s : p.steps) {
      CHECK(!(s.argv == std::vector<std::string>{"zfs", "mount", "-a"}));
      for (auto &u : s.undo) CHECK(!(u == std::vector<std::string>{"zfs", "unmount", "-a"}));
      if (s.argv.size() == 3 && s.argv[0] == "zfs" && s.argv[1] == "mount") mounted.push_back(s.argv[2]);
    }
    CHECK(!mounted.empty() && mounted[0] == "zroot/ROOT/default");
    std::vector<std::string> rest(mounted.begin() + 1, mounted.end());
    std::sort(rest.begin(), rest.end());
    CHECK((rest == std::vector<std::string>{"zroot/home", "zroot/nix", "zroot/tmp", "zroot/var/log", "zroot/var/tmp"}));
    // undo returns the target to clean
    std::vector<std::vector<std::string>> undo;
    for (auto it = p.steps.rbegin(); it != p.steps.rend(); ++it) for (auto &u : it->undo) undo.push_back(u);
    auto at = [&](const std::vector<std::string> &c) { return (int)(std::find(undo.begin(), undo.end(), c) - undo.begin()); };
    std::vector<std::string> zd = {"zpool", "destroy", "-f", "zroot"};
    CHECK(at(zd) < (int)undo.size() && undo.back() == (std::vector<std::string>{"gpart", "destroy", "-F", "nda0"}) && at({"umount", "/mnt/boot/efi"}) < at(zd));
    // boot entry parameters
    BootEntry be = parse_boot_entry(by["boot-entry"]->params.at("entry").s);
    CHECK(be.interim && be.root == "zroot/ROOT/default" && be.generation == 1);
    CHECK(by["interim-loader"]->params.at("dest").s == "/mnt/boot/efi/EFI/BOOT/BOOTX64.EFI");
    Plan arm = make_plan(cfg("{\"profile\":\"base-arm\"}"), disk(), set_info(std::string(64, 'b'), "aarch64", "freebsd16.0-aarch64-x"), "aarch64");
    CHECK(has(by_id(arm)["interim-loader"]->params.at("dest").s, "BOOTAA64.EFI"));
  }
  {   // refusals
    struct { std::function<void()> f; const char *word; } r[] = {
        {[] { make_plan(cfg(), disk(), set_info(), "i386"); }, "unsupported"},
        {[] { make_plan(cfg(), disk(), set_info(), "amd64", 512 * MIB); }, "memory"},
        {[] { make_plan(cfg(), disk(), set_info(std::string(64, 'c'))); }, "catalog"},
        {[] { make_plan(cfg(), disk(), set_info(SET, "aarch64")); }, "aarch64"},
        {[] { make_plan(cfg(), disk(), set_info(SET, "amd64", "freebsd15.0-amd64-x")); }, "ABI"},
        {[] { make_plan(cfg(), disk(), set_info(SET, "amd64", "freebsd16.0-amd64-x", "unverified")); }, "signature"},
        {[] { make_plan(cfg(), disk(), set_info(SET, "amd64", "freebsd16.0-amd64-x", "unsigned-dev")); }, "allow_unsigned_dev"},
        {[] { make_plan(cfg(), disk(), set_info(SET, "amd64", "freebsd16.0-amd64-x", "verified", 200 * GIB)); }, "pool needs"},
        {[] { make_plan(cfg(), disk("nda0", 8 * GIB), set_info()); }, "at least"}};
    for (auto &x : r) { bool ok = throws<PlanError>(x.f, x.word); if (!ok) fprintf(stderr, "no PlanError naming %s\n", x.word); CHECK(ok); }
    Plan dev = make_plan(cfg("{\"allow_unsigned_dev\":true}"), disk(), set_info(SET, "amd64", "freebsd16.0-amd64-x", "unsigned-dev"));
    bool d = false;
    for (auto &w : dev.warnings) d = d || has(w, "DEVELOPMENT");
    CHECK(d && dev.summary.at("set_signature").s == "unsigned-dev");
    bool partial = false, plain = false;
    for (auto &w : make_plan(cfg(), disk(), set_info(SET, "amd64", "freebsd16.0-amd64-x", "verified", 3 * GIB, "base-partial")).warnings) partial = partial || has(w, "PARTIAL");
    for (auto &w : make_plan().warnings) plain = plain || has(w, "PARTIAL");
    CHECK(partial && !plain);
    // a set that leaves packages out for their licence says so in the plan, and names them
    SetInfo lic = set_info();
    lic.withheld = {"hash-nvidia-driver-595", "hash-nvidia-kmod-595"};
    bool withheld = false, none = false;
    for (auto &w : make_plan(cfg(), disk(), lic).warnings) withheld = withheld || (has(w, "NOT on this medium") && has(w, "nvidia-kmod-595") && has(w, "your own source"));
    for (auto &w : make_plan().warnings) none = none || has(w, "NOT on this medium");
    CHECK(withheld && !none);
    // the manifest the catalog names must be the one the set was made from
    std::string md(64, 'c');
    Json cj = catalog_json();
    cj.o.clear();
    cj = Json::parse("{\"format\":\"daemonarchy-profiles/1\",\"profiles\":[{\"id\":\"base\",\"title\":\"Base\",\"arch\":\"amd64\",\"set\":\"" + SET + "\",\"abi\":\"freebsd16.0-amd64-x\",\"min_disk_gib\":16,\"manifest\":\"" + md + "\"}]}");
    auto with_manifest = [&](const std::string &m) { SetInfo si = set_info(); si.manifest = m; return build_plan(cfg(), disk(), parse_catalog(cj), si, "amd64", 8 * GIB); };
    Plan ok = with_manifest(md);
    const Json &rec = by_id(ok)["configure"]->params.at("record");
    CHECK(rec.at("manifest").s == md && rec.at("set").s == SET);
    for (const std::string &bad : {std::string(), std::string(64, 'e')}) CHECK(throws<PlanError>([&] { with_manifest(bad); }, "not made from the manifest"));
    // crash choices are stored, not filed
    Plan cp = make_plan(cfg("{\"crash_reporting\":{\"install_failures\":true}}"), disk(), set_info());
    const Json &cs = by_id(cp)["crash-settings"]->params;
    CHECK(cs.at("install_failures").b == true && cs.at("platform_success").b == false);
  }

  // ---- rendering and the verb
  {
    Plan p = make_plan();
    for (const std::string &out : {plan_text(p), plan_json(p)}) CHECK(!has(out, HASH) && !has(out, PUBKEY));
    std::string text = plan_text(p);
    CHECK(has(text, "dry run: nothing has been changed") && has(text, "! "));
    CHECK(Json::parse(plan_json(p)).at("summary").at("destructive").a[0].s == "capacity");
    std::string t = std::string("/tmp/dinst-unit-d-") + std::to_string(getpid());
    system(("mkdir -p " + t).c_str());
    auto spit = [&](const std::string &n, const std::string &d) { std::ofstream(t + "/" + n) << d; };
    auto run = [&](const std::string &over, const std::string &sig, std::vector<std::string> extra, std::string *out, std::string *err) {
      spit("c.json", config_json(over).canonical());
      spit("d.json", "{\"disks\":[{\"name\":\"nda0\",\"size\":" + std::to_string(256 * GIB) + "}]}");
      spit("cat.json", catalog_json().canonical());
      spit("s.json", "{\"digest\":\"" + SET + "\",\"name\":\"base\",\"version\":\"1.7.0\",\"paths\":120,\"nar_bytes\":" + std::to_string(3 * GIB) +
                         ",\"arch\":\"amd64\",\"abi\":\"freebsd16.0-amd64-x\",\"signature\":\"" + sig + "\"}");
      std::vector<std::string> a = {"--config", t + "/c.json", "--disks", t + "/d.json", "--catalog", t + "/cat.json", "--set-info", t + "/s.json", "--arch", "amd64", "--ram-mib", "8192"};
      a.insert(a.end(), extra.begin(), extra.end());
      FILE *o = tmpfile(), *e = tmpfile();
      int rc = plan_main(a, o, e);
      *out = read_all(o); *err = read_all(e);
      fclose(o); fclose(e);
      return rc;
    };
    std::string out, err;
    CHECK(run("{}", "verified", {}, &out, &err) == 0 && has(out, "Install plan"));
    CHECK(run("{}", "verified", {"--json"}, &out, &err) == 0 && Json::parse(out).at("disk").s == "nda0");
    CHECK(run("{}", "unverified", {}, &out, &err) == 2 && out.empty() && has(err, "install refused"));
    CHECK(run("{\"hostname\":\"bad host\"}", "verified", {}, &out, &err) == 2 && has(err, "hostname"));
    system(("rm -rf " + t).c_str());
  }

  fprintf(stderr, "%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
