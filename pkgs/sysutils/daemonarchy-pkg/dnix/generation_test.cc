// Tests of generations and the package operations: install, upgrade, remove, rollback, gc, refusals and compatibility with a
// generation made by the Python installer. Sets come from testdata (made and signed by the Python reference packer).
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

#include "dist.h"
#include "generation.h"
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
static std::string mode_of(const std::string &p) {
  struct stat st;
  if (lstat(p.c_str(), &st) != 0) return "missing";
  char b[16];
  snprintf(b, sizeof b, "%o", (unsigned)(st.st_mode & 07777));
  return b;
}
static int count_entries(const std::string &dir) {
  int n = 0;
  std::error_code ec;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) n++;
  return n;
}

static std::string testdata;

static std::string tmpdir() {
  std::string t = (fs::temp_directory_path() / "dnix-gen-XXXXXX").string();
  std::vector<char> buf(t.begin(), t.end());
  buf.push_back(0);
  if (!mkdtemp(buf.data())) abort();
  return buf.data();
}

static std::string digest_of(const char *name) { return trim(slurp(testdata + "/" + name)); }

int main() {
  const char *src = getenv("TEST_SRCDIR");
  testdata = src ? std::string(src) + "/_main/pkgs/sysutils/daemonarchy-pkg/dnix/testdata" : "testdata";
  std::string dist_dir = testdata + "/dist", key = trim(slurp(testdata + "/KEY")), badkey = trim(slurp(testdata + "/BADKEY"));
  std::string S1 = digest_of("SET"), S2 = digest_of("SET2"), S3 = digest_of("SET3"), S4 = digest_of("SET4"), S5 = digest_of("SET5");
  std::string tmp = tmpdir(), root = tmp + "/root";
  fs::create_directories(root);
  Sources src_({dist_dir});

  PackageOptions o;
  o.root = root;
  o.keys = Keys::parse({key});
  o.profile = "base";
  std::vector<std::string> logs;
  o.log = [&](const std::string &m) { logs.push_back(m); };

  // 1. the system itself
  CHECK(install_set(o, S1, src_) == 1);
  CHECK(current_generation(root) == 1 && generation_numbers(root) == std::vector<int>{1});
  CHECK(mode_of(root + "/usr/bin/foo") == "4755");
  CHECK(fs::read_symlink(root + "/nix/var/nix/profiles/system") == "system-1-link");
  Generation g1 = read_generation(root, 1);
  CHECK(g1.profile == "base" && g1.sets.size() == 1 && g1.sets[0].digest == S1 && g1.paths().size() == 3);
  std::string g1dir = root + "/nix/store/" + g1.target.substr(g1.target.rfind('/') + 1);
  CHECK(trim(slurp(g1dir + "/nix-support/set-digest")) == S1);          // what the installer's boot entry names
  CHECK(mode_of(g1dir) == "555" && mode_of(g1dir + "/nix-support/paths") == "444");
  CHECK(verify_records(root, root + "/nix/store").empty());
  CHECK(throws([&] { install_set(o, S1, src_); }, "already part"));

  // 2. an application set on top; it shares the library package with the system
  CHECK(install_set(o, S2, src_) == 2);
  CHECK(current_generation(root) == 2);
  Generation g2 = read_generation(root, 2);
  CHECK(g2.sets.size() == 2 && g2.sets[0].digest == S1 && g2.sets[1].digest == S2 && g2.paths().size() == 4);
  CHECK(slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app one\n" && mode_of(root + "/usr/bin/app") == "555");
  CHECK(slurp(root + "/usr/share/app/data") == "one\n");
  CHECK(mode_of(root + "/usr/bin/foo") == "4755");                       // the system is untouched
  CHECK(verify_records(root, root + "/nix/store").empty());
  Records rec = read_records(root);
  CHECK(rec.closure.size() == 4 && rec.sets.size() == 2 && rec.files.size() == 4);
  CHECK(read_generation(root, 1).paths().size() == 3);                  // the earlier generation is unchanged

  // 3. upgrade the application: same destination, new content, a file that goes, a file that arrives
  CHECK(upgrade_set(o, S2, S3, src_) == 3);
  CHECK(slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app two\n");
  CHECK(!exists(root + "/usr/share/app/data") && slurp(root + "/usr/share/app/data2") == "two\n");
  CHECK(verify_records(root, root + "/nix/store").empty());

  // 4. rollback: to the previous generation, then to the first, then forward again by number
  CHECK(rollback(o, 0) == 2);
  CHECK(slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app one\n" && exists(root + "/usr/share/app/data") && !exists(root + "/usr/share/app/data2"));
  CHECK(current_generation(root) == 2 && verify_records(root, root + "/nix/store").empty());
  CHECK(rollback(o, 1) == 1);
  CHECK(!exists(root + "/usr/bin/app") && !exists(root + "/usr/share/app/data") && mode_of(root + "/usr/bin/foo") == "4755");
  CHECK(verify_records(root, root + "/nix/store").empty() && read_records(root).files.size() == 2);
  CHECK(throws([&] { rollback(o, 1); }, "already current"));
  CHECK(throws([&] { rollback(o, 0); }, "no earlier"));
  CHECK(throws([&] { rollback(o, 9); }, "no generation 9"));
  CHECK(rollback(o, 3) == 3);
  CHECK(slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app two\n" && verify_records(root, root + "/nix/store").empty());

  // 5. remove: the system without the application is generation 1 again (same sets, same profile)
  CHECK(remove_set(o, S3) == 1);
  CHECK(!exists(root + "/usr/bin/app") && current_generation(root) == 1);
  CHECK(throws([&] { remove_set(o, S3); }, "not part"));
  CHECK(throws([&] { remove_set(o, S1); }, "only set"));
  CHECK(install_set(o, S2, src_) == 2);                                   // the same sets as before: the same generation
  CHECK(throws([&] { remove_set(o, S1); }, "first set"));
  CHECK(throws([&] { upgrade_set(o, S1, S3, src_); }, "first set"));

  // 6. refusals leave everything as it was and make no generation
  size_t before_gens = generation_numbers(root).size();
  int before_cur = current_generation(root);
  CHECK(throws([&] { install_set(o, S5, src_); }, "installed by both"));      // claims a file the system owns
  CHECK(throws([&] { install_set(o, S4, src_); }, "below boot/"));            // would change the boot chain
  CHECK(generation_numbers(root).size() == before_gens && current_generation(root) == before_cur);
  CHECK(mode_of(root + "/usr/bin/foo") == "4755" && slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app one\n");
  CHECK(verify_records(root, root + "/nix/store").empty());
  {
    PackageOptions bad = o;
    bad.keys = Keys::parse({badkey});
    CHECK(throws([&] { install_set(bad, S3, src_); }, "no valid signature"));
    CHECK(generation_numbers(root).size() == before_gens);
  }
  {   // a development set without a trusted signature is accepted only when asked
    PackageOptions dev = o;
    dev.keys = Keys();
    CHECK(throws([&] { upgrade_set(dev, S2, S3, src_); }, "no valid signature"));
    dev.allow_unsigned_dev = true;
    CHECK(upgrade_set(dev, S2, S3, src_) == 3);
    CHECK(slurp(root + "/usr/bin/app") == "#!/bin/sh\necho app two\n");
  }

  // 7. gc keeps the newest generations and the current one, and every store path they need
  int store_before = count_entries(root + "/nix/store");
  CHECK(rollback(o, 1) == 1);
  GcResult gc = collect_garbage(o, 1);
  CHECK(gc.generations_removed == 2 && generation_numbers(root) == std::vector<int>{1});
  CHECK(gc.paths_removed >= 3 && count_entries(root + "/nix/store") < store_before);
  CHECK(verify_records(root, root + "/nix/store").empty() && mode_of(root + "/usr/bin/foo") == "4755");
  CHECK(throws([&] { rollback(o, 2); }, "no generation 2"));
  CHECK(install_set(o, S2, src_) == 2);                                   // the packages come back by unpacking again

  // 8. a generation made by the Python installer (no `sets` file) is read as one set
  {
    std::string r2 = tmp + "/pyroot";
    std::string name = "0123456789abcdfghijklmnpqrsvwxyz-daemonarchy-system-base";
    fs::create_directories(r2 + "/nix/store/" + name + "/nix-support");
    fs::create_directories(r2 + "/nix/var/nix/profiles");
    std::ofstream(r2 + "/nix/store/" + name + "/nix-support/set-digest") << S1 << "\n";
    std::ofstream(r2 + "/nix/store/" + name + "/nix-support/profile") << "base\n";
    std::ofstream(r2 + "/nix/store/" + name + "/nix-support/paths") << "/nix/store/aaaa-one\n/nix/store/bbbb-two\n";
    fs::create_symlink("/nix/store/" + name, r2 + "/nix/var/nix/profiles/system-1-link");
    fs::create_symlink("system-1-link", r2 + "/nix/var/nix/profiles/system");
    Generation g = read_generation(r2, 1);
    CHECK(current_generation(r2) == 1 && g.sets.size() == 1 && g.sets[0].digest == S1 && g.sets[0].bases.size() == 2 && g.profile == "base");
    PackageOptions po;
    po.root = r2;
    po.keys = o.keys;
    po.log = nullptr;
    CHECK(throws([&] { collect_garbage(po, 1); }, "") == false);          // nothing to collect, nothing to refuse
    CHECK(throws([&] { remove_set(po, S1); }, "only set"));
    fs::remove_all(r2 + "/nix/var/nix/profiles");
    CHECK(throws([&] { collect_garbage(po, 1); }, "no generation"));        // a store with no generation is not garbage
    CHECK(fs::exists(r2 + "/nix/store/" + name));
  }

  force_remove(tmp);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
