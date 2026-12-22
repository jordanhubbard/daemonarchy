// SPDX-License-Identifier: BSD-2-Clause
// daemonarchy-extensions: see extensions.hpp.
#include <limits.h>
#include <stdlib.h>

#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "extensions.hpp"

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
  if (self.find('/') == std::string::npos) {  // found on PATH
    if (const char* path = std::getenv("PATH")) {
      std::string p = path;
      size_t pos = 0;
      while (pos <= p.size()) {
        size_t colon = p.find(':', pos);
        std::string cand = p.substr(pos, colon == std::string::npos ? std::string::npos : colon - pos) + "/" + argv[0];
        if (realpath(cand.c_str(), buf)) { self = buf; break; }
        if (colon == std::string::npos) break;
        pos = colon + 1;
      }
    }
  }
  return daeext::run_main(std::vector<std::string>(argv, argv + argc), env, self);
}
