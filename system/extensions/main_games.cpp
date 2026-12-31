// SPDX-License-Identifier: BSD-2-Clause
// daemonarchy-games [ID]: the games installed with the system (see `daemonarchy-extensions games`).
#include <limits.h>
#include <stdlib.h>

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
  std::vector<std::string> args = {argv[0], "games"};
  if (argc > 1) args.push_back(argv[1]);
  return daeext::run_main(args, env, self);
}
