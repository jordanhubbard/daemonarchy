// SPDX-License-Identifier: BSD-2-Clause
// install-views: see views.hpp.
#include <limits.h>
#include <stdlib.h>

#include <map>
#include <string>
#include <vector>

#include "views.hpp"

extern char** environ;

int main(int argc, char** argv) {
  std::map<std::string, std::string> env;
  for (char** e = environ; e && *e; ++e) {
    std::string kv = *e;
    size_t eq = kv.find('=');
    if (eq != std::string::npos) env[kv.substr(0, eq)] = kv.substr(eq + 1);
  }
  char buf[PATH_MAX];
  std::string self = realpath(argv[0], buf) ? buf : argv[0];
  size_t k = self.rfind('/');
  return daeext::views_main(std::vector<std::string>(argv, argv + argc), env, k == std::string::npos ? "." : self.substr(0, k));
}
