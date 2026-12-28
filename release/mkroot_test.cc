#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "release/mkroot.h"

namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::cerr << __LINE__ << ": " #c "\n"; ++failures; } } while (0)

static void put(const fs::path &p, const std::string &t) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << t;
}

int main() {
  fs::path d = fs::temp_directory_path() / ("mkroot_test_" + std::to_string(::getpid()));
  fs::remove_all(d);
  put(d / "store/aaa-app/usr/bin/app", "x");
  put(d / "store/aaa-app/usr/bin/su", "y");
  put(d / "store/aaa-app/nix-support/install-manifest",
      "f 0555 0555 usr/bin/app\nf 0555 4755 usr/bin/su\no root wheel usr/bin/su\nh usr/bin/app2 usr/bin/app\ns usr/bin/alias app\nd 0700 root\n");
  put(d / "tree/a/b.txt", "t");
  mkroot::Root r;
  r.add_store((d / "store").string());
  r.add_tree("usr/share/x", (d / "tree").string());
  r.add_file("etc/fstab", (d / "tree/a/b.txt").string(), 0644);
  std::string s = r.spec();
  CHECK(s.rfind("#mtree\n", 0) == 0);
  CHECK(s.find("./usr/bin/su type=file uid=0 gid=0 mode=4755") != std::string::npos);
  CHECK(s.find("./usr/bin/app2 type=file") != std::string::npos);
  CHECK(s.find("./usr/bin/alias type=link link=app") != std::string::npos);
  CHECK(s.find("./usr type=dir") != std::string::npos);
  CHECK(s.find("./root type=dir uid=0 gid=0 mode=0700") != std::string::npos);
  CHECK(s.find("./usr/share/x/a/b.txt type=file") != std::string::npos);
  CHECK(s == r.spec());                          // deterministic
  CHECK(s.find("./usr ") < s.find("./usr/bin "));  // parents first
  r.add_file("usr/share/man/man1/[.1.gz", (d / "tree/a/b.txt").string(), 0444);
  CHECK(r.spec().find("./usr/share/man/man1/\\133.1.gz type=file") != std::string::npos);   // mtree escapes
  fs::path st = d / "stage";
  r.stage(st.string());
  CHECK(fs::exists(st / "usr/bin/app") && fs::exists(st / "usr/bin/app2") && fs::is_symlink(st / "usr/bin/alias") && fs::is_directory(st / "root"));
  bool threw = false;
  try { mkroot::Root().add_file("/abs", "x", 0644); } catch (...) { threw = true; }
  CHECK(threw);
  threw = false;
  try { mkroot::id_of("nosuchuser"); } catch (...) { threw = true; }
  CHECK(threw);
  fs::remove_all(d);
  return failures ? 1 : 0;
}
