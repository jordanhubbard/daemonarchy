// plan_test: the C++ `plan` verb against what the Python engine printed (testdata/plan/*, made by gen_golden.py): text, JSON and the refusals.
#include <dirent.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "cli.h"
#include "plan.h"

using namespace dinst;
static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::string slurp(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
static std::string read_all(FILE *f) {
  fflush(f);
  rewind(f);
  std::string s;
  char b[4096];
  size_t n;
  while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
  return s;
}

int main() {
  const char *srcdir = getenv("TEST_SRCDIR");
  std::string base = (srcdir ? std::string(srcdir) + "/_main/pkgs/sysutils/daemonarchy-install/cc" : ".") + "/testdata/plan";
  std::vector<std::string> cases;
  if (DIR *d = opendir(base.c_str())) {
    while (dirent *e = readdir(d)) if (e->d_name[0] != '.') cases.push_back(e->d_name);
    closedir(d);
  }
  std::sort(cases.begin(), cases.end());
  CHECK(cases.size() >= 15);
  for (auto &c : cases) {
    std::string dir = base + "/" + c;
    std::string arch;
    long ram = 0;
    {
      std::istringstream a(slurp(dir + "/args"));
      a >> arch >> ram;
    }
    for (const char *kind : {"txt", "json"}) {
      FILE *o = tmpfile(), *e = tmpfile();
      std::vector<std::string> args{"--config", dir + "/config.json", "--disks", dir + "/disks.json", "--catalog", dir + "/catalog.json", "--set-info",
                                    dir + "/setinfo.json", "--arch", arch, "--ram-mib", std::to_string(ram)};
      if (std::string(kind) == "json") args.push_back("--json");
      int rc = plan_main(args, o, e);
      std::string out = read_all(o), err = read_all(e);
      fclose(o);
      fclose(e);
      std::string want_out = slurp(dir + "/expected." + kind), want_err = slurp(dir + "/expected." + kind + ".err");
      int want_rc = atoi(slurp(dir + "/expected." + kind + ".rc").c_str());
      size_t at;
      while ((at = err.find(dir)) != std::string::npos) err.replace(at, dir.size(), "DIR");
      bool ok = rc == want_rc && out == want_out && err == want_err;
      if (!ok) fprintf(stderr, "case %s (%s): rc %d want %d\n--- got\n%s%s--- want\n%s%s\n", c.c_str(), kind, rc, want_rc, out.substr(0, 600).c_str(), err.c_str(),
                       want_out.substr(0, 600).c_str(), want_err.c_str());
      CHECK(ok);
    }
  }
  // boot entry rendering: the same bytes the Python writes
  BootEntry en;
  en.profile = "base"; en.generation = 2; en.title = "Base (generation 2)"; en.set_digest = std::string(64, 'a'); en.kernel = "nix/gen-2/kernel";
  en.root = "zroot/ROOT/default"; en.modules = {"nix/gen-2/zfs.ko"}; en.dtb = "nix/gen-2/x.dtb"; en.interim = true; en.env = {{"kern.x", "1"}};
  en.check();
  CHECK(en.path() == "EFI/daemonarchy/entries/base-2.conf");
  CHECK(en.render() == "# daemonarchy-boot-entry/1\nformat daemonarchy-boot-entry/1\ntitle Base (generation 2)\nprofile base\ngeneration 2\nset " + std::string(64, 'a') +
                           "\nkernel nix/gen-2/kernel\nroot zroot/ROOT/default\nmodule nix/gen-2/zfs.ko\ndtb nix/gen-2/x.dtb\nenv kern.x=1\nenv vfs.root.mountfrom=zfs:zroot/ROOT/default\ninterim yes\n");
  en.kernel = "/abs";
  bool threw = false;
  try { en.check(); } catch (const EntryError &) { threw = true; }
  CHECK(threw);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
