// Unit tests of the rescue library in a scratch tree: generations, boot environments, the login check, password check, setup.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "rescue.h"

using namespace rescue;
static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::string entry(int n, const std::string &kernel) {
  return "# daemonarchy-boot-entry/1\nformat daemonarchy-boot-entry/1\ntitle Base (generation " + std::to_string(n) + ")\nprofile base\ngeneration " + std::to_string(n) +
         "\nset " + std::string(64, 'a') + "\nkernel " + kernel + "\nroot zroot/ROOT/default\nenv vfs.root.mountfrom=zfs:zroot/ROOT/default\n";
}
static void put(const Env &e, const std::string &rel, const std::string &t, unsigned mode = 0644) {
  std::string p = e.path(rel);
  make_dirs(p.substr(0, p.rfind('/')));
  write_atomic(p, t, mode);
}

int main() {
  char tmpl[] = "/tmp/rescue_test.XXXXXX";
  Env e;
  e.root = mkdtemp(tmpl);

  // generations
  put(e, "boot/efi/EFI/daemonarchy/entries/base-1.conf", entry(1, "nix/gen-1/kernel"));
  put(e, "boot/efi/EFI/daemonarchy/entries/base-2.conf", entry(2, "nix/gen-2/kernel"));
  put(e, "boot/efi/EFI/daemonarchy/entries/base-3.conf", "garbage\n");
  put(e, "boot/efi/nix/gen-1/kernel", "k1");
  put(e, "boot/efi/EFI/daemonarchy/default", "base-2.conf\n");
  auto g = list_generations(e);
  CHECK(g.size() == 3);
  CHECK(g[0].number == 2 && g[0].is_default && !g[0].usable);   // gen 2's kernel is not on the ESP
  CHECK(g[0].problem.find("kernel is not on the ESP") != std::string::npos);
  CHECK(g[1].number == 1 && g[1].usable && !g[1].is_default);
  CHECK(g[2].usable == false);
  bool threw = false;
  try { select_generation(e, "base-2.conf"); } catch (const Error &) { threw = true; }
  CHECK(threw);
  CHECK(trim(slurp(e.path("boot/efi/EFI/daemonarchy/default"))) == "base-2.conf");   // unchanged after the refusal
  select_generation(e, "base-1.conf");
  CHECK(slurp(e.path("boot/efi/EFI/daemonarchy/default")) == "base-1.conf\n");
  threw = false;
  try { select_generation(e, "../x.conf"); } catch (const Error &) { threw = true; }
  CHECK(threw);
  Env empty; empty.root = e.root + "/none";
  threw = false;
  try { list_generations(empty); } catch (const Error &) { threw = true; }
  CHECK(threw);

  // boot environments
  auto bes = parse_boot_envs("default\tNR\t/\t1G\t2026-12-27 10:00\nold\t-\t-\t10M\t2026-12-20 09:00\n");
  CHECK(bes.size() == 2 && bes[0].running() && bes[0].next_boot() && !bes[1].running() && bes[1].name == "old");
  CHECK(pool_root_of("zfs:zroot/ROOT/default") == "zroot/ROOT" && pool_root_of("ufs:/dev/ada0p2").empty());
  CHECK(rewrite_mountfrom("zfs_load=\"YES\"\nvfs.root.mountfrom=\"zfs:zroot/ROOT/default\"\n", "zroot/ROOT/old") ==
        "zfs_load=\"YES\"\nvfs.root.mountfrom=\"zfs:zroot/ROOT/old\"\n");
  CHECK(rewrite_mountfrom("a=1\n", "p/ROOT/x") == "a=1\nvfs.root.mountfrom=\"zfs:p/ROOT/x\"\n");

  // the login check
  CHECK(login_problems(e).size() >= 4);
  put(e, "usr/bin/login", "#!/bin/sh\n", 0755);
  put(e, "etc/pam.d/login", "auth required pam_unix.so\n");
  put(e, "bin/sh", "#!/bin/sh\n", 0755);
  put(e, "etc/pwd.db", "x");
  put(e, "etc/master.passwd", "root:$6$salt$abc:0:0::0:0:Charlie &:/root:/bin/sh\nalice:*:1001:1001::0:0:Alice:/home/alice:/bin/sh\nbob::1002:1002::0:0:Bob:/home/bob:/bin/sh\n");
  CHECK(login_problems(e).empty());
  chmod(e.path("usr/bin/login").c_str(), 0644);
  CHECK(login_problems(e).size() == 1);
  chmod(e.path("usr/bin/login").c_str(), 0755);
  CHECK(!forced(e));
  set_forced(e, true);
  CHECK(forced(e));
  set_forced(e, false);
  CHECK(!forced(e));

  // passwords: the crypt function is a stand-in that "hashes" by appending
  CryptFn fake = [](const std::string &p, const std::string &h) { return p == "secret" ? h : "$6$salt$other"; };
  CHECK(check_root_password(e, "secret", fake) == Auth::Ok);
  CHECK(check_root_password(e, "nope", fake) == Auth::Wrong);
  put(e, "etc/master.passwd", "root:*:0:0::0:0:Charlie &:/root:/bin/sh\n");
  CHECK(check_root_password(e, "secret", fake) == Auth::Locked);
  put(e, "etc/master.passwd", "root::0:0::0:0:Charlie &:/root:/bin/sh\nalice:*:1001:1001::0:0:A:/home/alice:/bin/sh\n");
  CHECK(check_root_password(e, "", fake) == Auth::Ok);

  // setup: ttys and gettytab, idempotent, replaces a link
  std::string tty = "console\tnone\tunknown\toff\tsecure\nttyv0\t\"/usr/libexec/getty Pc\"\txterm\tonifexists\tsecure\nttyv1\t\"/usr/libexec/getty Pc\"\txterm\tonifexists\tsecure\n";
  std::string r = rewrite_ttys(tty);
  CHECK(r.find("ttyv0\t\"/usr/libexec/getty daemonarchy.Rescue\"\txterm\tonifexists\tsecure\n") != std::string::npos);
  CHECK(r.find("ttyv1\t\"/usr/libexec/getty Pc\"") != std::string::npos);
  CHECK(r.find("ttyu0\t\"/usr/libexec/getty daemonarchy.Rescue\"\tvt100\tonifconsole") != std::string::npos);
  CHECK(rewrite_ttys(r) == r);
  std::string gt = add_gettytab_entry("Pc|Pc console:\\\n\t:ht:np:\n");
  CHECK(gt.find("daemonarchy.Rescue|Daemonarchy console:\\\n\t:al=root:lo=/usr/sbin/daemonarchy-rescue:nc:tc=Pc:\n") != std::string::npos);
  CHECK(add_gettytab_entry(gt) == gt);

  Env t; t.root = e.root + "/target";
  put(t, "store/gettytab", "Pc|Pc console:\\\n\t:ht:np:\n");
  put(t, "etc/ttys", tty);
  symlink((t.root + "/store/gettytab").c_str(), t.path("etc/gettytab").c_str());
  threw = false;
  try { setup_target(t, {"root", "alice"}); } catch (const Error &) { threw = true; }
  CHECK(threw);   // no daemonarchy-rescue in the target yet
  put(t, "usr/sbin/daemonarchy-rescue", "x", 0755);
  setup_target(t, {"root", "alice"});
  struct stat st;
  CHECK(lstat(t.path("etc/gettytab").c_str(), &st) == 0 && S_ISREG(st.st_mode));
  CHECK(slurp(t.path("etc/gettytab")).find("daemonarchy.Rescue|") != std::string::npos);
  CHECK(slurp(t.path("store/gettytab")).find("daemonarchy") == std::string::npos);   // the store's file is untouched
  CHECK(slurp(t.path("etc/ttys")) == r);
  CHECK(slurp(t.path("var/db/daemonarchy/rescue/accounts")) == "root\nalice\n");
  setup_target(t, {"root", "alice"});   // again: the same
  CHECK(slurp(t.path("etc/ttys")) == r);
  threw = false;
  try { setup_target(t, {"bad name"}); } catch (const Error &) { threw = true; }
  CHECK(threw);
  put(t, "etc/master.passwd", "root::0:0::0:0:R:/root:/bin/sh\nalice:*:1001:1001::0:0:A:/h:/bin/sh\n");
  auto ra = resettable_accounts(t);
  CHECK(ra.size() == 2 && ra[0] == "root" && ra[1] == "alice");

  std::string out;
  CHECK(run({"cat"}, "hello", &out) == 0 && out == "hello");
  CHECK(run({"/nonexistent-program"}) == 127);

  std::string rm = "rm -rf " + e.root;
  if (system(rm.c_str()) != 0) {}
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
