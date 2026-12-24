// SPDX-License-Identifier: BSD-2-Clause
// Tiny test harness: TEST(name) registers a case; CHECK/CHECK_EQ record failures; main() runs all and exits non-zero on failure.
#pragma once
#include <cstdio>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace ftest {
struct Case { const char* name; std::function<void()> fn; };
inline std::vector<Case>& cases() { static std::vector<Case> c; return c; }
inline int& failures() { static int f = 0; return f; }
struct Reg { Reg(const char* n, std::function<void()> f) { cases().push_back({n, std::move(f)}); } };
inline int run_all() {
  int passed = 0;
  for (auto& c : cases()) {
    int before = failures();
    try { c.fn(); } catch (const std::exception& e) { ++failures(); std::cerr << "FAIL " << c.name << ": exception " << e.what() << "\n"; }
    if (failures() == before) { ++passed; std::cout << "ok   " << c.name << "\n"; } else std::cout << "FAIL " << c.name << "\n";
  }
  std::cout << "Ran " << cases().size() << " tests, " << passed << " passed\n";
  return failures() ? 1 : 0;
}
}  // namespace ftest

#define TEST(name) \
  static void name(); \
  static ftest::Reg reg_##name(#name, name); \
  static void name()
#define CHECK(c) do { if (!(c)) { ++ftest::failures(); std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK(" #c ")\n"; } } while (0)
#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { ++ftest::failures(); \
  std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK_EQ(" #a ", " #b ")\n"; } } while (0)
#define CHECK_MSG(c, msg) do { if (!(c)) { ++ftest::failures(); std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK(" #c ") " << (msg) << "\n"; } } while (0)
#define TEST_MAIN() int main() { return ftest::run_all(); }
