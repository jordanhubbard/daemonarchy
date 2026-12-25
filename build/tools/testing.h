// A tiny test harness for the build tools' tests: TEST(name) registers a case, CHECK records a failure, TEST_MAIN runs them all.
#pragma once
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"

namespace tt {

struct Case { const char *name; std::function<void()> fn; };
inline std::vector<Case> &cases() { static std::vector<Case> c; return c; }
inline int &failures() { static int f = 0; return f; }
struct Reg { Reg(const char *n, std::function<void()> f) { cases().push_back({n, std::move(f)}); } };

inline int run_all() {
  int passed = 0;
  for (auto &c : cases()) {
    int before = failures();
    try { c.fn(); } catch (const std::exception &e) { ++failures(); std::cerr << "FAIL " << c.name << ": exception " << e.what() << "\n"; }
    if (failures() == before) { ++passed; std::cout << "ok   " << c.name << "\n"; } else std::cout << "FAIL " << c.name << "\n";
  }
  std::cout << "Ran " << cases().size() << " tests, " << passed << " passed\n";
  return failures() ? 1 : 0;
}

inline std::string tmpdir() {
  const char *base = getenv("TEST_TMPDIR");
  std::string t = std::string(base ? base : "/tmp") + "/bt-XXXXXX";
  std::vector<char> b(t.begin(), t.end());
  b.push_back('\0');
  if (!mkdtemp(b.data())) { perror("mkdtemp"); exit(2); }
  return b.data();
}
inline std::string sha(const std::string &data) { return dnix::hex(dnix::sha256(data.data(), data.size())); }
inline std::string sha_file(const std::string &path) { return sha(bt::read_file(path)); }
inline void put(const std::string &path, const std::string &data, unsigned mode = 0644) {
  bt::mkdir_p(bt::dir_name(path));
  bt::write_file(path, data);
  chmod(path.c_str(), mode);
}
inline bool throws(const std::function<void()> &f, const std::string &needle = "") {
  try { f(); } catch (const std::exception &e) {
    if (needle.empty() || std::string(e.what()).find(needle) != std::string::npos) return true;
    std::cerr << "  threw '" << e.what() << "', wanted '" << needle << "'\n";
  }
  return false;
}

}  // namespace tt

#define TEST(name) \
  static void name(); \
  static tt::Reg reg_##name(#name, name); \
  static void name()
#define CHECK(c) do { if (!(c)) { ++tt::failures(); std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK(" #c ")\n"; } } while (0)
#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { ++tt::failures(); \
  std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK_EQ(" #a ", " #b ")\n  " << _a << "\n  " << _b << "\n"; } } while (0)
#define TEST_MAIN() int main() { return tt::run_all(); }
