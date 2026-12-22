// manifests_test: distribution manifests (manifests.py's tests, ported): trust, tampering, the medium, downloads by digest, specs, the selection flow
// and the unattended configuration path through prepare(), over the signed fixtures of testdata/inst (made by gen_install_fixture.py).
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "frontend.h"

namespace fs = std::filesystem;
using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
static void spit(const std::string &p, const std::string &d) { fs::create_directories(fs::path(p).parent_path()); std::ofstream(p, std::ios::binary | std::ios::trunc) << d; }
static std::string trim(std::string s) { while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); return s; }
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
template <class F> static bool throws(F f, const std::string &needle) {
  try { f(); } catch (const std::exception &e) { if (has(e.what(), needle)) return true; fprintf(stderr, "  threw '%s', wanted '%s'\n", e.what(), needle.c_str()); }
  return false;
}

struct Scripted : Prompter {
  std::deque<std::string> answers;
  std::string said;
  explicit Scripted(std::vector<std::string> a) : answers(a.begin(), a.end()) {}
  std::string next() { if (answers.empty()) throw Cancelled("end of input"); auto s = answers.front(); answers.pop_front(); return s; }
  void say(const std::string &t) override { said += t + "\n"; }
  std::string ask(const std::string &, const std::string &def) override { auto a = next(); return a.empty() ? def : a; }
  std::string password(const std::string &) override { return next(); }
  bool yesno(const std::string &, bool def) override { auto a = next(); return a.empty() ? def : (a[0] == 'y' || a[0] == 'Y'); }
  std::string choose(const std::string &, const std::vector<std::pair<std::string, std::string>> &items) override {
    auto a = next();
    int n = a.empty() ? 1 : atoi(a.c_str());
    if (n < 1 || n > (int)items.size()) throw Cancelled("bad choice");
    return items[(size_t)n - 1].first;
  }
};

static std::string prof(const std::string &name, const std::string &mdigest, const std::string &sdigest, const std::string &arch = "amd64", bool def = false,
                        const std::string &abi = "") {
  return "{\"id\":\"" + name + "-" + arch + "\",\"title\":\"" + name + "\",\"description\":\"d\",\"arch\":\"" + arch + "\",\"set\":\"" + sdigest + "\",\"manifest\":\"" + mdigest +
         "\",\"default\":" + (def ? "true" : "false") + ",\"min_disk_gib\":16,\"min_ram_mib\":2048" + (abi.empty() ? "" : ",\"abi\":\"" + abi + "\"") + "}";
}
static std::string cat(const std::vector<std::string> &ps) {
  std::string s = "{\"format\":\"daemonarchy-profiles/1\",\"profiles\":[";
  for (size_t i = 0; i < ps.size(); i++) s += (i ? "," : "") + ps[i];
  return s + "]}";
}

int main() {
  const char *srcdir = getenv("TEST_SRCDIR");
  std::string base = (srcdir ? std::string(srcdir) + "/_main/pkgs/sysutils/daemonarchy-install/cc" : ".") + "/testdata/inst";
  std::string tmp = (fs::temp_directory_path() / "dinst-man-XXXXXX").string();
  std::vector<char> buf(tmp.begin(), tmp.end());
  buf.push_back(0);
  if (!mkdtemp(buf.data())) abort();
  tmp = buf.data();
  std::string KEY = trim(slurp(base + "/KEY")), MD = trim(slurp(base + "/man/DIGEST")), EVIL = trim(slurp(base + "/man/EVIL_DIGEST"));
  auto man = [&](const std::string &fn) { return slurp(base + "/man/" + fn); };
  std::vector<std::string> trusted{KEY};
  const std::string ABI = Json::parse(slurp(base + "/good/info.json")).at("abi").s;

  // ---- parse: signed, unsigned, untrusted, tampered
  {
    Manifest ok = parse_manifest(man("desktop.signed.json"), "file", "x", trusted);
    CHECK(ok.trust() == "signed" && ok.name == "desktop" && ok.title == "Desktop" && !ok.needs_confirmation());
    Manifest un = parse_manifest(man("desktop.json"), "file", "x", trusted);
    CHECK(un.trust() == "unsigned" && un.needs_confirmation() && has(un.summary(), "[NOT SIGNED]") && has(un.summary(), "16 GiB disk, 2048 MiB memory"));
    CHECK(parse_manifest(man("desktop.otherkey.json"), "file", "x", trusted).trust() == "unsigned");
    CHECK(throws([&] { parse_manifest(man("desktop.tampered.json"), "file", "x", trusted); }, "changed after signing"));
    CHECK(throws([&] { parse_manifest(man("desktop.badsig.json"), "file", "x", trusted); }, "changed after signing"));   // a trusted name, another key
    CHECK(ok.digest == MD && un.digest == MD);                  // the digest ignores the signatures, and is the Python one
    CHECK(parse_manifest(man("desktop.json"), "download", "x", {}, MD).digest == MD);
    CHECK(throws([&] { parse_manifest(man("evil.json"), "download", "x", {}, MD); }, "it was changed"));
    for (auto &c : std::vector<std::pair<std::string, std::string>>{
             {"not json", "not JSON"}, {"[]", "expected format"}, {"{\"format\":\"x\"}", "expected format"},
             {"{\"format\":\"daemonarchy-manifest/1\",\"name\":\"Bad Name\",\"title\":\"T\"}", "needs a name"},
             {"{\"format\":\"daemonarchy-manifest/1\",\"name\":\"d\",\"title\":\"\"}", "needs a title"},
             {"{\"format\":\"daemonarchy-manifest/1\",\"name\":\"d\",\"title\":\"T\",\"arches\":[\"sparc\"]}", "arches"},
             {"{\"format\":\"daemonarchy-manifest/1\",\"name\":\"d\",\"title\":\"T\",\"typo\":1}", "unknown key typo"}})
      CHECK(throws([&] { parse_manifest(c.first, "file", "x", {}); }, c.second));
  }

  // ---- bind
  {
    Manifest m = parse_manifest(man("desktop.json"), "file", "x", trusted);
    SetInfo s;
    s.manifest = MD; s.signature = "verified";
    bind_manifest(m, s);
    CHECK(m.bound && m.trust() == "bound-by-set" && !m.needs_confirmation());
    Manifest m2 = parse_manifest(man("desktop.json"), "file", "x", trusted);
    s.signature = "unsigned-dev";
    bind_manifest(m2, s);
    CHECK(!m2.bound && m2.needs_confirmation());                 // an unsigned set does not bind
    s.manifest = "ee" + std::string(62, 'e');
    CHECK(throws([&] { bind_manifest(m2, s); }, "not the"));     // a set made from another manifest is refused
    s.manifest = "";
    s.signature = "verified";
    Manifest m3 = parse_manifest(man("desktop.json"), "file", "x", trusted);
    bind_manifest(m3, s);
    CHECK(!m3.bound);                                            // a set without a manifest does not bind
  }

  // ---- the medium
  {
    std::string medium = tmp + "/medium";
    CHECK(Media(medium, trusted).profiles.empty() && Media(medium, trusted).by_digest.empty());
    spit(medium + "/" + MEDIA_DIR + "/desktop.json", man("desktop.signed.json"));
    spit(medium + "/" + MEDIA_DIR + "/catalog.json", cat({prof("desktop", MD, std::string(64, 'a'))}));
    Media m(medium, trusted);
    CHECK(m.profiles.size() == 1 && m.by_digest.count(MD) && m.by_name.count("desktop") && m.problems.empty());
    spit(medium + "/" + MEDIA_DIR + "/broken.json", "not json");
    spit(medium + "/" + MEDIA_DIR + "/tampered.json", man("desktop.tampered.json"));
    Media m2(medium, trusted);
    CHECK(m2.problems.size() == 2 && m2.by_name.size() == 1);    // bad files are reported, never used
  }

  // ---- fetch by digest: the medium, then the sources; failures; a tampered download; the catalog
  {
    std::string src = tmp + "/src", medium = tmp + "/m2";
    spit(src + "/manifests/" + MD + ".json", man("desktop.json"));
    Media empty(medium, trusted);
    CHECK(fetch_manifest(MD, empty, {src}, trusted).origin == "download");
    spit(medium + "/" + MEDIA_DIR + "/desktop.json", man("desktop.signed.json"));
    CHECK(fetch_manifest(MD, Media(medium, trusted), {src}, trusted).origin == "media");
    CHECK(throws([&] { fetch_manifest("zz", empty, {src}, trusted); }, "bad manifest digest"));
    CHECK(throws([&] { fetch_manifest(MD, empty, {}, trusted); }, "no source to download"));
    CHECK(throws([&] { fetch_manifest(EVIL, empty, {src}, trusted); }, "cannot download manifest"));
    spit(src + "/manifests/" + MD + ".json", man("evil.json"));
    CHECK(throws([&] { fetch_manifest(MD, empty, {src}, trusted); }, "cannot download manifest"));
    CHECK(throws([&] { fetch_catalog({src}); }, "cannot download a catalog"));
    spit(src + "/catalog.json", cat({prof("desktop", MD, std::string(64, 'a'))}));
    CHECK(fetch_catalog({src}).size() == 1);
    fs::remove(src + "/catalog.json");
    spit(src + "/profiles.json", cat({prof("desktop", MD, std::string(64, 'a'))}));
    CHECK(fetch_catalog({src}).size() == 1);
  }

  // ---- specs: digest, name, path, URL
  {
    std::string medium = tmp + "/m3", src = tmp + "/src3";
    spit(medium + "/" + MEDIA_DIR + "/desktop.json", man("desktop.signed.json"));
    spit(src + "/manifests/" + MD + ".json", man("desktop.json"));
    Media media(medium, trusted);
    CHECK(manifest_from_spec(MD, media, {src}, trusted).digest == MD);
    CHECK(manifest_from_spec("desktop", media, {}, trusted).origin == "media");
    spit(tmp + "/file.json", man("desktop.json"));
    CHECK(manifest_from_spec(tmp + "/file.json", media, {}, trusted).origin == "file");
    CHECK(manifest_from_spec("https://x.invalid/m.json", media, {}, trusted, [&](const std::string &, size_t) { return man("desktop.json"); }).origin == "download");
    CHECK(throws([&] { manifest_from_spec("nope", media, {}, trusted); }, "no manifest named 'nope'"));
    CHECK(throws([&] { manifest_from_spec(tmp + "/missing.json", media, {}, trusted); }, "cannot read manifest"));
    CHECK(throws([&] { manifest_from_spec("https://x.invalid/m.json", media, {}, trusted, [](const std::string &, size_t) -> std::string { throw ManifestError("down"); }); }, "down"));
  }

  // ---- selection
  {
    auto P = [&](const std::string &n, const std::string &arch, bool d) { return parse_catalog(Json::parse(cat({prof(n, MD, std::string(64, 'a'), arch, d)}))).at(0); };
    Profile a = P("a", "amd64", false), b = P("b", "amd64", true), c = P("c", "amd64", false), x = P("x", "aarch64", false);
    CHECK(default_profile({a}, "amd64") && default_profile({a}, "amd64")->id == "a-amd64");     // one profile: it
    CHECK(default_profile({a, b}, "amd64")->id == "b-amd64");                                     // one default: it
    CHECK(!default_profile({a, c}, "amd64") && !default_profile({x}, "amd64"));
    Media none(tmp + "/nomedia", trusted);
    CHECK(throws([&] { Scripted p({}); choose_profile(p, none, "amd64", {}, trusted, false); }, "no distribution for amd64"));
    CHECK(profile_for({a}, "amd64", nullptr, "a").id == "a-amd64");                              // by name: a-amd64
    CHECK(profile_for({a, x}, "aarch64", nullptr, "", MD).id == "x-aarch64");                    // by digest, for the architecture
    CHECK(throws([&] { profile_for({a, b}, "amd64", nullptr, "", MD); }, "several profile"));
    CHECK(throws([&] { profile_for({a}, "aarch64", nullptr, "", MD); }, "no profile"));
    // the flow through the medium's catalog
    std::string medium = tmp + "/sel";
    spit(medium + "/" + MEDIA_DIR + "/catalog.json", cat({prof("a", MD, std::string(64, 'a')), prof("b", MD, std::string(64, 'a'), "amd64", true)}));
    Media media(medium, trusted);
    { Scripted p({"n"}); auto r = choose_profile(p, media, "amd64", {}, trusted); CHECK(r.first.id == "b-amd64" && has(p.said, "(the default)")); }   // the default is used...
    { Scripted p({"y", "1"}); auto r = choose_profile(p, media, "amd64", {}, trusted, false); CHECK(r.first.id == "a-amd64"); }                           // ...unless the user asks for another
    spit(medium + "/" + MEDIA_DIR + "/catalog.json", cat({prof("a", MD, std::string(64, 'a')), prof("c", MD, std::string(64, 'a'))}));
    Media media2(medium, trusted);
    { Scripted p({"2"}); auto r = choose_profile(p, media2, "amd64", {}, trusted, false); CHECK(r.first.id == "c-amd64"); }                              // no default: pick
    // no media catalog: download
    std::string src = tmp + "/selsrc";
    spit(src + "/catalog.json", cat({prof("d", MD, std::string(64, 'a'))}));
    { Scripted p({"1"}); auto r = choose_profile(p, none, "amd64", {src}, trusted); CHECK(r.first.id == "d-amd64" && r.second.size() == 1); }
    // by path when there is no source
    spit(tmp + "/cat.json", cat({prof("e", MD, std::string(64, 'a'))}));
    { Scripted p({"1", tmp + "/cat.json"}); auto r = choose_profile(p, none, "amd64", {}, trusted); CHECK(r.first.id == "e-amd64"); }
    // a failed download returns to the menu
    { Scripted p({"3", "1"}); auto r = choose_profile(p, media2, "amd64", {tmp + "/nosuch"}, trusted); CHECK(r.first.id == "a-amd64" && has(p.said, "Download failed")); }
  }

  // ---- confirm
  {
    Manifest un = parse_manifest(man("desktop.json"), "file", "x", trusted);
    CHECK(confirm_manifest(un, nullptr, true));
    CHECK(throws([&] { confirm_manifest(un, nullptr, false); }, "confirm_unverified_manifest"));
    Scripted no({"n"}), yes({"y"});
    CHECK(throws([&] { confirm_manifest(un, &no, false); }, "was not confirmed") && has(no.said, "WARNING"));
    CHECK(confirm_manifest(un, &yes, false));
    Manifest sg = parse_manifest(man("desktop.signed.json"), "file", "x", trusted);
    CHECK(confirm_manifest(sg, nullptr, false));
  }

  // ---- prepare: the unattended path end to end with a signed set
  {
    auto world = [&](const std::string &name, const std::string &variant, bool allow_dev, const std::string &manifest_file, std::string *dir) {
      *dir = tmp + "/" + name;
      std::string d = *dir, dg = trim(slurp(base + "/" + variant + "/DIGEST"));
      fs::create_directories(d + "/src/manifests");
      fs::copy(base + "/" + variant + "/dist", d + "/dist", fs::copy_options::recursive);
      spit(d + "/src/catalog.json", cat({prof("desktop", MD, dg, "amd64", false, ABI)}));
      spit(d + "/src/manifests/" + MD + ".json", man(manifest_file));
      InstallConfig c;
      c.disk = "nda0"; c.profile = "desktop-amd64"; c.confirm_erase = "nda0"; c.sources = {d + "/src", d + "/dist"}; c.trusted_keys = {KEY}; c.allow_unsigned_dev = allow_dev;
      return c;
    };
    auto prep = [&](InstallConfig c, const std::string &d, PrepareOptions o = {}) {
      Disk disk;
      disk.name = "nda0";
      disk.size = 32 * GIB;
      o.altroot = d + "/target";
      o.medium = d + "/medium";
      return prepare(c, {disk}, "amd64", 8 * GIB, o);
    };
    std::string d;
    InstallConfig c = world("p1", "man-bound", false, "desktop.json", &d);
    Plan p = prep(c, d);
    CHECK(has(p.summary.at("manifest").s, "(download, bound-by-set)") && p.warnings.empty());
    for (auto &s : p.steps) if (s.name == "write-config") CHECK(s.params.at("record").at("manifest").s == MD && s.params.at("record").at("profile").s == "desktop-amd64");
    // the profile found from the manifest, and the default when the config names none
    for (const std::string &spec : {MD, std::string("https://x.invalid/m.json")}) {
      InstallConfig c2 = c;
      c2.profile = "";
      c2.manifest = spec;
      PrepareOptions o;
      o.get = [&](const std::string &, size_t) { return man("desktop.json"); };
      CHECK(prep(c2, d, o).profile.id == "desktop-amd64");
    }
    { InstallConfig c3 = c; c3.profile = ""; CHECK(prep(c3, d).profile.id == "desktop-amd64"); }
    // the medium's catalog and manifest
    { InstallConfig c4 = c; c4.sources = {d + "/dist"};
      spit(d + "/medium/" + MEDIA_DIR + "/desktop.json", man("desktop.json"));
      spit(d + "/medium/" + MEDIA_DIR + "/catalog.json", slurp(d + "/src/catalog.json"));
      CHECK(has(prep(c4, d).summary.at("manifest").s, "(media, bound-by-set)")); }
    // a set that names another manifest is refused
    { std::string d2; InstallConfig c5 = world("p2", "man-other", false, "desktop.json", &d2); CHECK(throws([&] { prep(c5, d2); }, "that was shown")); }
    // an unsigned set needs the development switch, and the manifest a confirmation
    { std::string d3; InstallConfig c6 = world("p3", "man-dev", true, "desktop.json", &d3);
      CHECK(throws([&] { prep(c6, d3); }, "confirm_unverified_manifest"));
      c6.confirm_unverified_manifest = true;
      Plan q = prep(c6, d3);
      bool notsigned = false, dev = false;
      for (auto &w : q.warnings) { if (has(w, "not signed")) notsigned = true; if (has(w, "DEVELOPMENT INSTALL")) dev = true; }
      CHECK(notsigned && dev); }
    { std::string d4; InstallConfig c7 = world("p4", "man-dev", true, "desktop.signed.json", &d4); CHECK(has(prep(c7, d4).summary.at("manifest").s, "signed")); }
    // a tampered or missing manifest download refuses the install
    { std::string d5; InstallConfig c8 = world("p5", "man-bound", false, "evil.json", &d5); CHECK(throws([&] { prep(c8, d5); }, "cannot download manifest")); }
    { std::string d6; InstallConfig c9 = world("p6", "man-bound", false, "desktop.json", &d6); fs::remove(d6 + "/src/manifests/" + MD + ".json");
      CHECK(throws([&] { prep(c9, d6); }, "cannot download manifest")); }
    // a manifest that is not the catalog's
    { std::string d7; InstallConfig c10 = world("p7", "man-bound", false, "desktop.json", &d7); c10.manifest = base + "/man/evil.json";
      CHECK(throws([&] { prep(c10, d7); }, "not the one the catalog names")); }
    // an older catalog without manifests still installs
    { std::string d8; InstallConfig c11 = world("p8", "man-bound", false, "desktop.json", &d8);
      spit(d8 + "/src/catalog.json", cat({"{\"id\":\"desktop-amd64\",\"title\":\"Desktop\",\"arch\":\"amd64\",\"set\":\"" + trim(slurp(base + "/man-bound/DIGEST")) + "\",\"abi\":\"" + ABI + "\"}"}));
      Plan q = prep(c11, d8);
      CHECK(q.summary.find("manifest") == nullptr); }
  }

  std::error_code ec;
  for (auto &e : fs::recursive_directory_iterator(tmp, fs::directory_options::skip_permission_denied, ec))
    if (fs::is_directory(e.symlink_status(ec))) fs::permissions(e.path(), fs::perms::owner_all, fs::perm_options::add, ec);
  fs::remove_all(tmp, ec);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
