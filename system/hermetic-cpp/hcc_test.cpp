// SPDX-License-Identifier: BSD-2-Clause
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <fstream>
#include <map>

#include "audit.hpp"
#include "hcc.hpp"
#include "system/farmd-cpp/testing.hpp"

namespace {

hcc::Config cfg() {
  hcc::Config c;
  c.real = "/usr/bin/cc";
  c.real_cxx = "/usr/bin/c++";
  c.cxx_isystem = {"/ws/sysroot/amd64/include/c++/v1"};
  c.isystem = {"/ws/sysroot/compiler/include", "/ws/sysroot/amd64/include"};
  c.idirafter = {"/ws/sysroot/amd64/include/edit"};
  c.deny = hcc::default_deny();
  return c;
}

bool has(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

std::string write_file(const std::string& path, const std::string& text) {
  std::ofstream f(path);
  f << text;
  return path;
}

// Runs argv and returns its exit status; the output is discarded.
int run_quiet(const std::vector<std::string>& argv) {
  pid_t pid = fork();
  if (pid == 0) {
    freopen("/dev/null", "w", stdout);
    freopen("/dev/null", "w", stderr);
    std::vector<char*> a;
    for (const auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    execv(a[0], a.data());
    _exit(127);
  }
  int st = 0;
  waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

std::string find_cc() {
  // hermetic-cc drives clang (-Qunused-arguments), the only compiler of the FreeBSD workers.
  for (const char* p : {"/usr/bin/clang", "/usr/bin/cc", "/usr/local/bin/clang", "/usr/bin/clang-21", "/usr/bin/clang-19"}) {
    if (access(p, X_OK) != 0) continue;
    if (run_quiet({p, "-Qunused-arguments", "--version"}) == 0) return p;
  }
  return "";
}

}  // namespace

TEST(normalize_collapses) {
  CHECK_EQ(hcc::normalize("/usr//local/./include/../lib/"), std::string("/usr/local/lib"));
  CHECK_EQ(hcc::normalize("a/../../b"), std::string("../b"));
  CHECK_EQ(hcc::normalize("/.."), std::string("/"));
}

TEST(host_paths_are_whole_components) {
  auto c = cfg();
  CHECK(hcc::is_host_path(c, "/usr/local/include"));
  CHECK(hcc::is_host_path(c, "/usr/include/c++/v1"));
  CHECK(hcc::is_host_path(c, "/usr/local/../local/lib/libz.so"));
  CHECK(!hcc::is_host_path(c, "/usr/localfoo"));
  CHECK(!hcc::is_host_path(c, "/usr/home/jkh/bz/out"));
  CHECK(!hcc::is_host_path(c, "bazel-out/k8/bin/x"));
  c.isystem.push_back("/opt/tree/include");  // a declared directory is never the worker's, even below a denied prefix
  CHECK(!hcc::is_host_path(c, "/opt/tree/include/stdio.h"));
}

TEST(rewrite_adds_the_isolation_flags) {
  auto r = hcc::rewrite(cfg(), "c++", {"-c", "a.cpp", "-o", "a.o"});
  CHECK(r.error.empty());
  CHECK_EQ(r.argv[0], std::string("/usr/bin/c++"));
  CHECK(has(r.argv, "-nostdinc"));
  CHECK(has(r.argv, "-nostdinc++"));
  // libc++ comes before the compiler's and the C library's headers, as clang orders them for the host.
  auto cxx = std::find(r.argv.begin(), r.argv.end(), "/ws/sysroot/amd64/include/c++/v1");
  auto sys = std::find(r.argv.begin(), r.argv.end(), "/ws/sysroot/amd64/include");
  CHECK(cxx < sys);
  CHECK(has(r.argv, "/ws/sysroot/amd64/include/edit"));
  CHECK(r.argv.back() == "a.o");
}

TEST(rewrite_c_has_no_libcxx) {
  auto r = hcc::rewrite(cfg(), "cc", {"-c", "a.c"});
  CHECK_EQ(r.argv[0], std::string("/usr/bin/cc"));
  CHECK(!has(r.argv, "-nostdinc++"));
  CHECK(!has(r.argv, "/ws/sysroot/amd64/include/c++/v1"));
}

TEST(rewrite_c_driver_with_cxx_source_is_cxx) {
  auto r = hcc::rewrite(cfg(), "cc", {"-c", "a.cpp"});
  CHECK(has(r.argv, "-nostdinc++"));
  auto r2 = hcc::rewrite(cfg(), "cc", {"-x", "c++", "-c", "a.in"});
  CHECK(has(r2.argv, "-nostdinc++"));
}

TEST(rewrite_removes_host_search_paths) {
  auto r = hcc::rewrite(cfg(), "c++",
                        {"-I/usr/local/include", "-I", "/usr/include", "-isystem/opt/x/include", "-isystem", "/usr/local/include/y", "-L/usr/local/lib",
                         "-L", "/usr/lib", "-Wl,-rpath,/usr/local/lib", "-Wl,-rpath,/ws/dep/lib,-z,now", "-Ibazel-out/dep/usr/include", "-I/ws/dep/include",
                         "-c", "a.cpp"});
  CHECK(r.error.empty());
  for (const auto& a : r.argv) {
    CHECK(a.find("/usr/local") == std::string::npos);
    CHECK(a != "/usr/include" && a != "/usr/lib");
  }
  CHECK(has(r.argv, "-Ibazel-out/dep/usr/include"));
  CHECK(has(r.argv, "-I/ws/dep/include"));
  CHECK(has(r.argv, "-Wl,-rpath,/ws/dep/lib,-z,now"));
  CHECK(r.removed.size() == 7);
}

TEST(rewrite_drops_an_emptied_wl_option) {
  auto r = hcc::rewrite(cfg(), "cc", {"-Wl,-rpath,/usr/local/lib", "x.o"});
  CHECK(r.error.empty());
  for (const auto& a : r.argv) CHECK(a.compare(0, 4, "-Wl,") != 0);
}

TEST(rewrite_refuses_a_host_library_operand) {
  auto r = hcc::rewrite(cfg(), "cc", {"a.o", "/usr/local/lib/libpng.so", "-o", "a"});
  CHECK(!r.error.empty());
  auto r2 = hcc::rewrite(cfg(), "cc", {"a.o", "/usr/local/lib/libpng16.so.16.43.0"});
  CHECK(!r2.error.empty());
  auto ok = hcc::rewrite(cfg(), "cc", {"a.o", "/usr/home/jkh/bz/out/dep/usr/lib/libpng.so", "-o", "/usr/local/never/read"});
  CHECK(ok.error.empty());  // the output of -o is not an input
}

TEST(rewrite_names_a_worker_base_library_for_the_sysroot_linker) {
  auto c = cfg();
  c.link_sysroot = "/ws/libs";
  auto r = hcc::rewrite(c, "cc", {"a.o", "/usr/lib/libssl.so", "/lib/libm.so.5", "/usr/lib/libz.a", "-o", "a"});
  CHECK(r.error.empty());
  CHECK(has(r.argv, "-lssl"));
  CHECK(has(r.argv, "-lm"));
  CHECK(has(r.argv, "-lz"));
  CHECK(!has(r.argv, "/usr/lib/libssl.so"));
  auto bad = hcc::rewrite(c, "cc", {"a.o", "/usr/local/lib/libssl.so"});  // a port's library is still refused
  CHECK(!bad.error.empty());
  auto nolink = hcc::rewrite(cfg(), "cc", {"a.o", "/usr/lib/libssl.so"});  // without a sysroot link there is nothing to name it for
  CHECK(!nolink.error.empty());
}

TEST(rewrite_does_not_read_option_values_as_paths) {
  auto r = hcc::rewrite(cfg(), "cc", {"-MF", "/usr/local/x.d", "-c", "a.c"});
  CHECK(r.error.empty());
  CHECK(has(r.argv, "/usr/local/x.d"));
}

TEST(rewrite_link_sysroot_only_on_link) {
  auto c = cfg();
  c.link_sysroot = "/ws/libs";
  auto l = hcc::rewrite(c, "cc", {"a.o", "-o", "a"});
  CHECK(has(l.argv, "--sysroot=/ws/libs"));
  CHECK(has(l.argv, "-Wl,-rpath-link,/ws/libs/lib:/ws/libs/usr/lib"));
  auto k = hcc::rewrite(c, "cc", {"-c", "a.c"});
  CHECK(!has(k.argv, "--sysroot=/ws/libs"));
  auto d = hcc::rewrite(c, "cc", {"--sysroot=/", "a.o"});
  CHECK(!has(d.argv, "--sysroot=/"));
}

TEST(rewrite_ignores_the_workers_clang_config) {
  auto r = hcc::rewrite(cfg(), "cc", {"-c", "a.c"});
  CHECK(has(r.argv, "--no-default-config"));
  CHECK(has(hcc::scrubbed_env(), "CPLUS_INCLUDE_PATH"));
  CHECK(has(hcc::scrubbed_env(), "CPATH"));
}

TEST(rewrite_cpp_is_the_preprocessor) {
  auto r = hcc::rewrite(cfg(), "cpp", {"x.h"});
  CHECK(has(r.argv, "-E"));
  CHECK_EQ(r.argv.back(), std::string("x.h"));
  auto in = hcc::rewrite(cfg(), "cpp", {"-undef"});  // configure scripts pipe the text in: `cpp -undef < conftest.c`
  CHECK_EQ(in.argv.back(), std::string("-"));
  auto in2 = hcc::rewrite(cfg(), "cpp", {"-DX", "-I", "/ws/inc", "-"});
  CHECK_EQ(in2.argv.back(), std::string("-"));
  CHECK_EQ(std::count(in2.argv.begin(), in2.argv.end(), std::string("-")), 1);
}

TEST(native_clang_uses_driver_mode) {
  auto c = cfg();
  c.real = "/ws/native/bin/clang";
  c.real_cxx.clear();
  c.pre_args = {"--ld-path=/ws/native/bin/ld.lld"};
  auto r = hcc::rewrite(c, "c++", {"-c", "a.cpp"});
  CHECK_EQ(r.argv[0], std::string("/ws/native/bin/clang"));
  CHECK(has(r.argv, "--driver-mode=g++"));
  CHECK(has(r.argv, "--ld-path=/ws/native/bin/ld.lld"));
  auto r2 = hcc::rewrite(c, "cc", {"-c", "a.c"});
  CHECK(!has(r2.argv, "--driver-mode=g++"));
}

TEST(config_from_env_reads_lists) {
  std::map<std::string, std::string> e = {{"DA_HCC_ISYSTEM", "/a:/b"}, {"DA_HCC_CXX_ISYSTEM", "/c"}, {"DA_HCC_REAL", "/x/cc"}, {"DA_HCC_DENY", "/q:/r"}};
  auto c = hcc::config_from_env([&](const char* k) { auto it = e.find(k); return it == e.end() ? nullptr : it->second.c_str(); });
  CHECK_EQ(c.isystem.size(), (size_t)2);
  CHECK_EQ(c.real, std::string("/x/cc"));
  CHECK_EQ(c.deny.size(), (size_t)2);
  e["DA_HCC_DENY_EXTRA"] = "/s";
  auto x = hcc::config_from_env([&](const char* k) { auto it = e.find(k); return it == e.end() ? nullptr : it->second.c_str(); });
  CHECK_EQ(x.deny.size(), (size_t)3);
  auto d = hcc::config_from_env([](const char*) { return (const char*)nullptr; });
  CHECK(!d.deny.empty());
  CHECK_EQ(d.real, std::string("/usr/bin/cc"));
}

TEST(env_script_makes_paths_absolute_and_shims) {
  char t[] = "/tmp/hcc-test.XXXXXX";
  CHECK(mkdtemp(t) != nullptr);
  std::map<std::string, std::string> e = {{"DA_HCC_ISYSTEM", "bazel-out/inc:/abs/inc"}, {"DA_HCC_REAL", "/usr/bin/cc"},
                                          {"DA_HCC_PREARGS", "-Qunused-arguments:--ld-path=bazel-out/native/bin/ld.lld"},
                                          {"DA_HCC_CMAKE_IGNORE", "/usr/local:/opt"}, {"DA_HCC_LINK_SYSROOT", "bazel-out/libs"}};
  std::string err;
  std::string s = hcc::env_script([&](const char* k) { auto it = e.find(k); return it == e.end() ? nullptr : it->second.c_str(); }, "/exec/root",
                                  "/exec/root/bin/hermetic-cc", t, &err);
  CHECK_MSG(!s.empty(), err);
  CHECK(s.find("export DA_HCC_ISYSTEM='/exec/root/bazel-out/inc:/abs/inc'") != std::string::npos);
  CHECK(s.find("--ld-path=/exec/root/bazel-out/native/bin/ld.lld") != std::string::npos);
  CHECK(s.find("export CXX='") != std::string::npos);
  CHECK(s.find("CMAKE_TOOLCHAIN_FILE") != std::string::npos);
  {
    // The toolchain file only ignores the worker's prefixes: a library path into the sysroot would be written into the .pc and cmake files of
    // the packages built here, with the path of a sandbox that is gone.
    size_t p = s.find("export CMAKE_TOOLCHAIN_FILE='");
    std::string tf = s.substr(p + 29, s.find('\'', p + 29) - p - 29);
    std::ifstream in(tf);
    std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(body.find("CMAKE_SYSTEM_IGNORE_PREFIX_PATH") != std::string::npos);
    CHECK(body.find("CMAKE_LIBRARY_PATH") == std::string::npos);
  }
  for (const auto& n : hcc::shim_names()) {
    std::string link;
    size_t p = s.find("export CC='");
    link = s.substr(p + 11, s.find('\'', p + 11) - p - 11);
    std::string dir = link.substr(0, link.rfind('/'));
    char buf[512];
    ssize_t k = readlink((dir + "/" + n).c_str(), buf, sizeof buf - 1);
    CHECK(k > 0);
    if (k > 0) CHECK_EQ(std::string(buf, (size_t)k), std::string("/exec/root/bin/hermetic-cc"));
  }
  std::string cmd = std::string("rm -rf ") + t;
  CHECK(system(cmd.c_str()) == 0);
}

// The regression: a stale header the worker has and the monorepo does not. A build system hands the compiler the worker's include
// directory; the unconfined compiler reads the stale file, the rewritten command does not.
TEST(polluted_include_dir_is_not_read) {
  std::string cc = find_cc();
  if (cc.empty()) { printf("skipped: no C compiler\n"); return; }
  char t[] = "/tmp/hcc-pollute.XXXXXX";
  CHECK(mkdtemp(t) != nullptr);
  std::string root = t;
  std::string host = root + "/host/include/c++/v1";
  CHECK(system(("mkdir -p " + host + " " + root + "/mono/include").c_str()) == 0);
  write_file(host + "/setjmp.h", "#error \"stale libc++ setjmp.h from an old installworld\"\n");
  write_file(root + "/mono/include/ok.h", "#define OK 1\n");
  std::string src = write_file(root + "/a.c", "#include <setjmp.h>\n#include <ok.h>\nint main(void) { return OK; }\n");

  // Unconfined: the worker's directory wins.
  CHECK(run_quiet({cc, "-fsyntax-only", "-I" + host, "-I" + root + "/mono/include", src}) != 0);

  // Rewritten: the worker's directory is dropped; the declared one stays; the probe then fails on the missing header only.
  hcc::Config c;
  c.real = cc;
  c.isystem = {root + "/mono/include"};
  c.deny = {root + "/host"};
  auto r = hcc::rewrite(c, "cc", {"-fsyntax-only", "-I" + host, src});
  CHECK(r.error.empty());
  CHECK(!has(r.argv, "-I" + host));
  CHECK_EQ(r.removed.size(), (size_t)1);
  std::string src2 = write_file(root + "/b.c", "#include <ok.h>\nint main(void) { return OK; }\n");
  auto r2 = hcc::rewrite(c, "cc", {"-fsyntax-only", "-I" + host, src2});
  CHECK(run_quiet(r2.argv) == 0);
  CHECK(system(("rm -rf " + root).c_str()) == 0);
}

TEST(audit_parses_and_judges_probe_output) {
  std::string text =
      "clang version 21\n#include \"...\" search starts here:\n#include <...> search starts here:\n /ws/sysroot/amd64/include/c++/v1\n /usr/include\n"
      " /ws/fw (framework directory)\nEnd of search list.\n. /ws/sysroot/amd64/include/c++/v1/csetjmp\n.. /usr/include/c++/v1/setjmp.h\n... /ws/sysroot/amd64/include/x.h\n";
  auto p = hca::parse_probe_output(text);
  CHECK_EQ(p.search_dirs.size(), (size_t)3);
  CHECK_EQ(p.headers.size(), (size_t)3);
  auto leaks = hca::check_probe(p, {"/ws/sysroot", "/ws/fw"});
  CHECK_EQ(leaks.size(), (size_t)2);  // /usr/include as a search dir, setjmp.h as a header
  CHECK_EQ(leaks[0].kind, std::string("search-dir"));
  CHECK_EQ(leaks[1].path, std::string("/usr/include/c++/v1/setjmp.h"));
  CHECK(hca::check_probe(p, {"/ws", "/usr/include"}).empty());
}

TEST(audit_plan_flags_worker_link_paths) {
  hcc::Config c = cfg();
  std::string plan =
      " \"/usr/bin/ld\" \"-o\" \"a.out\" \"/libexec/ld-elf.so.1\" \"/usr/lib/crt1.o\" \"-L/usr/local/lib\" \"-L/usr/lib\" \"-L/ws/dep/lib\" \"/ws/obj.o\" \"-lc\"\n"
      " \"clang\" \"-cc1\" \"-internal-isystem\" \"/usr/include\" \"-internal-isystem\" \"/ws/sysroot/amd64/include\"\n";
  auto l = hca::check_plan(plan, c);
  bool local = false, inc = false, base = false;
  for (const auto& x : l) {
    if (x.path == "/usr/local/lib") local = true;
    if (x.path == "/usr/include") inc = true;
    if (x.path == "/usr/lib" || x.path == "/usr/lib/crt1.o") base = true;
  }
  CHECK(local);
  CHECK(inc);
  for (const auto& x : l) CHECK(x.path != "/libexec/ld-elf.so.1");
  CHECK(!base);  // the host's base libraries are accepted until the rule asks for a sysroot link
  c.link_sysroot = "/ws/libs";
  auto l2 = hca::check_plan(plan, c);
  bool base2 = false;
  for (const auto& x : l2) if (x.path == "/usr/lib") base2 = true;
  CHECK(base2);
}

TEST(audit_manifest_and_stale_files) {
  std::string m = "F\tc++/v1/vector\tpkgs/x/vector\nF\tstdio.h\tpkgs/y/stdio.h\nA\tamd64\tc++/v1/csetjmp\tpkgs/z\nL\tc++/v1/algorithm\talgo\n";
  auto names = hca::manifest_names(m, "c++/v1/");
  CHECK_EQ(names.size(), (size_t)3);
  CHECK(names.count("vector") && names.count("csetjmp") && names.count("algorithm"));
  char t[] = "/tmp/hcc-stale.XXXXXX";
  CHECK(mkdtemp(t) != nullptr);
  std::string root = t;
  CHECK(system(("mkdir -p " + root + "/__algorithm").c_str()) == 0);
  write_file(root + "/vector", "");
  write_file(root + "/setjmp.h", "");
  write_file(root + "/__algorithm/fold.h", "");
  auto leaks = hca::stale_files(root, {"vector"});
  CHECK_EQ(leaks.size(), (size_t)2);
  CHECK_EQ(leaks[0].kind, std::string("stale-file"));
  CHECK(system(("rm -rf " + root).c_str()) == 0);
}

TEST_MAIN()
