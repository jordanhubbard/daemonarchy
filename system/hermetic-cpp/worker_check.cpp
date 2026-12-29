// SPDX-License-Identifier: BSD-2-Clause
// bazel test //system/hermetic-cpp:worker_check: the worker this runs on must not leak into hermetic builds.
// Runs hermetic-audit host against the worker's libc++ tree and the monorepo's sysroot manifest.
#include <stdlib.h>

#include <string>

#include "audit.hpp"

int main() {
  const char* srcdir = getenv("TEST_SRCDIR");
  const char* ws = getenv("TEST_WORKSPACE");
  std::string base = std::string(srcdir ? srcdir : ".") + "/" + (ws ? ws : "_main");
  std::string manifest = base + "/build/sysroot/manifest.txt";
  std::string a0 = "hermetic-audit", a1 = "host", a2 = "--manifest";
  std::string root = getenv("HERMETIC_AUDIT_ROOT") ? getenv("HERMETIC_AUDIT_ROOT") : "/usr/include/c++/v1";
  std::string a4 = "--root";
  char* argv[] = {const_cast<char*>(a0.c_str()), const_cast<char*>(a1.c_str()), const_cast<char*>(a2.c_str()), const_cast<char*>(manifest.c_str()),
                  const_cast<char*>(a4.c_str()), const_cast<char*>(root.c_str()), nullptr};
  return hca::main_audit(6, argv);
}
