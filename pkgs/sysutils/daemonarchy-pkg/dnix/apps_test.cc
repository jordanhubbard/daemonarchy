// Tests of the application catalog and the installs through it, over the signed test sets of testdata (see gen_fixture.py):
// reading and refusing catalogs, requirements, install, upgrade, remove, search and rollback.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

#include "apps.h"
#include "layout.h"

namespace fs = std::filesystem;
using namespace dnix;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                       \
  do {                                                                    \
    checks++;                                                             \
    if (!(cond)) {                                                        \
      failures++;                                                         \
      fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                     \
  } while (0)

static bool throws(const std::function<void()> &f, const std::string &needle = "") {
  try {
    f();
  } catch (const std::exception &e) {
    if (needle.empty() || std::string(e.what()).find(needle) != std::string::npos) return true;
    fprintf(stderr, "  threw '%s', wanted '%s'\n", e.what(), needle.c_str());
  }
  return false;
}
static std::string slurp(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
static std::string trim(std::string s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}
static bool exists(const std::string &p) {
  struct stat st;
  return lstat(p.c_str(), &st) == 0;
}
static std::string names_of(const std::vector<Installed> &v) {
  std::string s;
  for (auto &i : v) s += (s.empty() ? "" : ",") + i.name + ":" + i.version;
  return s;
}

int main() {
  const char *srcdir = getenv("TEST_SRCDIR");
  std::string testdata = srcdir ? std::string(srcdir) + "/_main/pkgs/sysutils/daemonarchy-pkg/dnix/testdata" : "testdata";
  std::string dist_dir = testdata + "/dist", key = trim(slurp(testdata + "/KEY")), badkey = trim(slurp(testdata + "/BADKEY"));
  std::string S1 = trim(slurp(testdata + "/SET"));
  std::string t = (fs::temp_directory_path() / "dnix-apps-XXXXXX").string();
  std::vector<char> buf(t.begin(), t.end());
  buf.push_back(0);
  if (!mkdtemp(buf.data())) abort();
  std::string tmp = buf.data(), root = tmp + "/root";
  fs::create_directories(root);

  Keys keys = Keys::parse({key});
  Sources src({dist_dir});

  // ---- the catalog
  Catalog c = read_catalog(src, keys, false, "amd64");
  CHECK(c.status == "verified" && c.arch == "amd64" && c.apps.size() == 4);
  CHECK(c.apps[0].name == "app" && c.apps[1].name == "app-ui" && c.apps[2].name == "bootpkg" && c.apps[3].name == "clash");
  CHECK(c.find("app-ui") && c.find("app-ui")->requires_ == std::vector<std::string>{"app"} && c.find("app-ui")->kind == "component");
  CHECK(c.find("app")->size == 1000 && c.find("app")->installed_size == 2000 && c.find("app")->note == "not default");
  CHECK(c.find("nothing") == nullptr);
  std::string text = slurp(dist_dir + "/apps.json");
  CHECK(throws([&] { parse_catalog(text, Keys::parse({badkey}), false, ""); }, "no valid signature"));
  CHECK(parse_catalog(text, Keys::parse({badkey}), true, "").status == "unsigned-dev");
  CHECK(throws([&] { parse_catalog(slurp(dist_dir + "/apps-unsigned.json"), keys, false, ""); }, "no valid signature"));
  CHECK(parse_catalog(slurp(dist_dir + "/apps-unsigned.json"), keys, true, "amd64").status == "unsigned-dev");
  CHECK(throws([&] { parse_catalog(text, keys, false, "aarch64"); }, "is for amd64"));
  std::string forged = text;
  forged.replace(forged.find("\"version\":\"1.0\""), 15, "\"version\":\"9.9\"");   // a signed catalog edited afterwards
  CHECK(throws([&] { parse_catalog(forged, keys, false, ""); }, "no valid signature"));
  CHECK(throws([&] { parse_catalog("{\"format\":\"other\"}", keys, true, ""); }, "not a daemonarchy-apps/1"));
  CHECK(throws([&] { parse_catalog("nonsense", keys, true, ""); }));
  {   // a missing requirement and a cycle are refused
    std::string bad = "{\"apps\":[{\"name\":\"a\",\"requires\":[\"zz\"],\"set\":\"" + S1 + "\"}],\"format\":\"daemonarchy-apps/1\"}";
    CHECK(throws([&] { parse_catalog(bad, keys, true, ""); }, "requires zz"));
    std::string dup = "{\"apps\":[{\"name\":\"a\",\"set\":\"" + S1 + "\"},{\"name\":\"a\",\"set\":\"" + S1 + "\"}],\"format\":\"daemonarchy-apps/1\"}";
    CHECK(throws([&] { parse_catalog(dup, keys, true, ""); }, "twice"));
    std::string badname = "{\"apps\":[{\"name\":\"a b\",\"set\":\"" + S1 + "\"}],\"format\":\"daemonarchy-apps/1\"}";
    CHECK(throws([&] { parse_catalog(badname, keys, true, ""); }, "usable name"));
    std::string badset = "{\"apps\":[{\"name\":\"a\",\"set\":\"xyz\"}],\"format\":\"daemonarchy-apps/1\"}";
    CHECK(throws([&] { parse_catalog(badset, keys, true, ""); }, "set digest"));
  }
  {   // one source with a bad catalog, the next with a good one
    Sources two({testdata + "/nonexistent", dist_dir});
    CHECK(read_catalog(two, keys, false, "").apps.size() == 4);
    Sources none({testdata + "/nonexistent"});
    CHECK(throws([&] { read_catalog(none, keys, false, ""); }, "no source delivered"));
  }

  // ---- search
  {
    auto r = search_apps(c, "app");
    CHECK(r.size() == 2 && r[0]->name == "app" && r[1]->name == "app-ui");     // exact name first, then a prefix
    r = search_apps(c, "window");
    CHECK(r.size() == 1 && r[0]->name == "app-ui");                             // by comment
    CHECK(search_apps(c, "xyzzy").empty());
    CHECK(search_apps(c, "").size() == 4);
    CHECK(search_apps(c, "x11").size() == 1);                                   // by category
    CHECK(search_apps(c, "APP UI").size() == 1);                                // every word, any case
  }

  // ---- installs
  PackageOptions o;
  o.root = root;
  o.keys = keys;
  o.profile = "base";
  std::vector<std::string> logs;
  o.log = [&](const std::string &m) { logs.push_back(m); };
  CHECK(install_set(o, S1, src) == 1);
  CHECK(installed_apps(root).empty());                                           // the system itself is not an app
  CHECK(read_generation(root, 1).sets[0].name == "base" && read_generation(root, 1).sets[0].version == "1.7.0");

  CHECK(throws([&] { install_apps(o, c, {"nothing"}, src); }, "no such app"));
  CHECK(current_generation(root) == 1);

  // the component pulls in the application it requires, requirement first
  CHECK(install_apps(o, c, {"app-ui"}, src) == 3);
  CHECK(names_of(installed_apps(root)) == "app:1.0,app-ui:1.0");
  CHECK(slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app one\n" && exists(root + "/usr/bin/app-ui"));
  CHECK(verify_records(root, root + "/nix/store").empty());
  CHECK(install_apps(o, c, {"app", "app-ui"}, src) == 0);                         // already there: nothing to do
  CHECK(current_generation(root) == 3);

  // refusals leave the system as it was
  CHECK(throws([&] { install_apps(o, c, {"clash"}, src); }, "installed by both"));
  CHECK(throws([&] { install_apps(o, c, {"bootpkg"}, src); }, "boot/"));
  CHECK(current_generation(root) == 3 && names_of(installed_apps(root)) == "app:1.0,app-ui:1.0");
  CHECK(verify_records(root, root + "/nix/store").empty());

  // upgrade through a newer catalog (app 2.0; app-ui is not in it and stays as it is)
  Catalog c2 = parse_catalog(slurp(dist_dir + "/apps2.json"), keys, false, "amd64");
  CHECK(c2.apps.size() == 3 && c2.find("app")->version == "2.0");
  CHECK(throws([&] { install_apps(o, c2, {"app"}, src); }, "upgrade it"));
  CHECK(upgrade_apps(o, c, {}, src) == 0);                                        // the current catalog has nothing newer
  CHECK(upgrade_apps(o, c2, {}, src) == 4);
  CHECK(names_of(installed_apps(root)) == "app-ui:1.0,app:2.0");
  CHECK(slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app two\n" && exists(root + "/usr/share/app/data2") && !exists(root + "/usr/share/app/data"));
  CHECK(upgrade_apps(o, c2, {}, src) == 0);
  CHECK(throws([&] { upgrade_apps(o, c2, {"clash"}, src); }, "is not installed"));
  CHECK(throws([&] { upgrade_apps(o, c2, {"app-ui"}, src); }, "no such app"));
  CHECK(verify_records(root, root + "/nix/store").empty());

  // rollback brings the old version back, names included
  CHECK(rollback(o, 0) == 3);
  CHECK(names_of(installed_apps(root)) == "app:1.0,app-ui:1.0" && slurp(root + "/usr/share/app/data") == "one\n");

  // remove: not what another installed app needs
  CHECK(throws([&] { remove_apps(o, c, {"app"}); }, "requires app"));
  CHECK(throws([&] { remove_apps(o, c, {"clash"}); }, "is not installed"));
  CHECK(remove_apps(o, c, {"app-ui"}) == 2);                                      // back to the generation that had just app
  CHECK(names_of(installed_apps(root)) == "app:1.0" && !exists(root + "/usr/bin/app-ui"));
  CHECK(remove_apps(o, c, {"app"}) == 1);                                         // and back to the system alone
  CHECK(installed_apps(root).empty() && !exists(root + "/usr/bin/app"));
  CHECK(install_apps(o, c, {"app-ui", "app"}, src) == 3);                         // the same sets give the same generation again
  CHECK(remove_apps(o, c, {"app-ui", "app"}) == 1);
  CHECK(verify_records(root, root + "/nix/store").empty());

  force_remove(tmp);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
