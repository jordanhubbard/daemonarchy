// The testable parts of installer-e2e: option parsing, the QEMU command lines, the banner match, the install configuration, the
// expected-file list. The disk, ZFS and QEMU steps need FreeBSD and root and are not run here.
#include "e2e.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

using namespace e2e;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool throws_usage(std::vector<std::string> v) { try { parse_args(v); } catch (const UsageError &) { return true; } return false; }

int main() {
  // parsing: defaults, both option forms, flags, repeats, errors
  Args b = parse_args({"boot", "--image", "i.img", "--arch=amd64", "--log", "l", "--fw-code", "c", "--fw-vars", "v"});
  CHECK(b.s("hostname") == "e2e-test" && b.n("timeout") == 300 && b.n("mem") == 2048 && b.s("cpu") == "max" && !b.has("qemu"));
  Args m = parse_args({"mkset", "--out", "o", "--extra-store", "a", "--extra-store", "b"});
  CHECK(m.s("src") == "/" && m.list.at("extra-store").size() == 2);
  Args i = parse_args({"install", "--dist", "d", "--image", "i", "--arch", "aarch64", "--engine", "e", "--check", "--keep"});
  CHECK(i.f("check") && i.f("keep") && !i.f("tamper") && i.n("size-gib") == 12 && i.s("source") == "none" && i.s("altroot") == "/mnt/e2e");
  CHECK(throws_usage({}));
  CHECK(throws_usage({"nosuch"}));
  CHECK(throws_usage({"boot", "--image", "i"}));                                                           // required missing
  CHECK(throws_usage({"boot", "--image", "i", "--arch", "sparc", "--log", "l", "--fw-code", "c", "--fw-vars", "v"}));   // choice
  CHECK(throws_usage({"boot", "--image", "i", "--arch", "amd64", "--log", "l", "--fw-code", "c", "--fw-vars", "v", "--timeout", "x"}));
  CHECK(throws_usage({"boot", "--bogus"}));

  // QEMU command lines
  auto v = boot_argv(b, "/tmp/log");
  std::vector<std::string> want = {"qemu-system-x86_64", "-machine", "q35", "-m", "2048", "-smp", "2", "-display", "none", "-monitor", "none", "-serial", "file:/tmp/log",
      "-drive", "if=pflash,format=raw,readonly=on,file=c", "-drive", "if=pflash,format=raw,file=v", "-drive", "file=i.img,if=virtio,format=raw",
      "-netdev", "user,id=n0", "-device", "virtio-net-pci,netdev=n0"};
  CHECK(v == want);
  Args ba = parse_args({"boot", "--image", "i.img", "--arch", "aarch64", "--log", "l", "--fw-code", "c", "--fw-vars", "v", "--accel", "kvm", "--qemu", "/q"});
  auto va = boot_argv(ba, "/tmp/log");
  CHECK(va[0] == "/q" && va[2] == "virt,gic-version=3" && va[4] == "max" && va[va.size() - 2] == "-accel" && va.back() == "kvm");

  // the banner
  CHECK(banner_pattern("aarch64", "e2e-test") == "FreeBSD/arm64 \\(e2e\\-test\\) \\(ttyu0\\)");
  CHECK(banner_ok("x\nFreeBSD/amd64 (e2e-test) (ttyu0)\n\nlogin: ", b));
  CHECK(!banner_ok("FreeBSD/amd64 (e2e-test) (ttyu0)\n", b));
  CHECK(!banner_ok("FreeBSD/arm64 (e2e-test) (ttyu0)\nlogin: ", b));
  Args be = parse_args({"boot", "--image", "i", "--arch", "amd64", "--log", "l", "--fw-code", "c", "--fw-vars", "v", "--expect", "E2E-DONE"});
  CHECK(!banner_ok("FreeBSD/amd64 (e2e-test) (ttyu0)\nlogin: ", be));
  CHECK(banner_ok("E2E-DONE\nFreeBSD/amd64 (e2e-test) (ttyu0)\nlogin: ", be));

  // small helpers
  CHECK(host_arch("x86_64") == "amd64" && host_arch("arm64") == "aarch64" && host_arch("riscv").empty());
  CHECK(replace_all("a-b-c", "-", "+") == "a+b+c" && replace_all("md12", "md", "") == "12");
  CHECK(py_repr("a'b\n") == "'a\\'b\\n'");

  // install configuration
  Args ic = parse_args({"install", "--dist", "/d", "--image", "i", "--arch", "amd64", "--engine", "e", "--source", "set", "--hostname", "h"});
  dnix::Json c = install_config(ic, "k:v", "mdig", "$6$x", "sdig");
  CHECK(c.at("manifest").s == "mdig" && c.at("hostname").s == "h" && c.at("esp_mib").i == 512 && c.at("source").s == "set" && c.at("source_set").s == "sdig");
  CHECK(c.at("sources").a.at(0).s == "/d" && c.at("trusted_keys").a.at(0).s == "k:v" && c.at("crash_reporting").at("install_failures").b);
  CHECK(c.at("disk").is(dnix::Json::Null) && c.at("profile").s.empty() && c.find("source_git") == nullptr);
  Args ig = parse_args({"install", "--dist", "/d", "--image", "i", "--arch", "amd64", "--engine", "e", "--source", "git"});
  CHECK(install_config(ig, "k", "m", "h", "").at("source_git").s.find("daemonarchy.git") != std::string::npos);

  // expected files from install manifests: only 4-field "f" rows, sorted, modes in octal; only dirs holding nix-support/install-manifest
  fs::path t = fs::path(getenv("TEST_TMPDIR") ? getenv("TEST_TMPDIR") : "/tmp") / "e2e_test_store";
  fs::remove_all(t);
  fs::create_directories(t / "aaa-pkg" / "nix-support");
  fs::create_directories(t / "zzz-none");
  std::ofstream(t / "aaa-pkg" / "nix-support" / "install-manifest") << "f out 0755 usr/bin/x\nd out 0755 usr/lib\nf out 0644 etc/y\nl a b\n";
  auto pk = extra_packages({t.string()});
  CHECK(pk.size() == 1);
  auto rows = expected_files(pk);
  CHECK(rows.size() == 2 && rows[0].first == "etc/y" && rows[0].second == 0644 && rows[1].first == "usr/bin/x" && rows[1].second == 0755);

  if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
  puts("installer-e2e tests passed");
  return 0;
}
