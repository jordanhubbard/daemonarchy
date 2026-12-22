// SPDX-License-Identifier: BSD-2-Clause
// daemonarchy-plugin-seal [--check] DIR : seal every plugin manifest's entry hash and write the trusted index (a build step).
//   daemonarchy-plugin-seal DIR           rewrite each manifest's entry_sha256 and DIR/index.json
//   daemonarchy-plugin-seal --check DIR   fail if a Registry would refuse anything under DIR
#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "plugin.hpp"

using namespace davisual::plugin;

static int check(const std::string& dir) {
  Registry registry(dir);
  for (auto& kv : registry.refused) std::fprintf(stderr, "%s: %s\n", kv.first.c_str(), kv.second.c_str());
  if (!registry.refused.empty() || registry.plugins.empty()) {
    std::fprintf(stderr, "run daemonarchy-plugin-seal and commit the result\n");
    return 1;
  }
  std::string names;
  for (auto& kv : registry.plugins) names += (names.empty() ? "" : ", ") + kv.first;
  std::printf("%zu plugins sealed: %s\n", registry.plugins.size(), names.c_str());
  return 0;
}

int main(int argc, char** argv) {
  bool only_check = argc == 3 && std::string(argv[1]) == "--check";
  if (argc != 2 && !only_check) { std::fprintf(stderr, "usage: daemonarchy-plugin-seal [--check] DIR\n"); return 2; }
  std::string dir = argv[argc - 1];
  if (only_check) return check(dir);
  std::vector<std::string> names;
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d)) names.push_back(e->d_name);
    closedir(d);
  }
  std::sort(names.begin(), names.end());
  for (auto& n : names) {
    struct stat st;
    if (n == "." || n == ".." || stat((dir + "/" + n + "/manifest.json").c_str(), &st) != 0) continue;
    std::string error;
    if (!seal_manifest(dir + "/" + n, &error)) { std::fprintf(stderr, "%s: %s\n", n.c_str(), error.c_str()); return 1; }
  }
  write_index(dir);
  return check(dir);
}
