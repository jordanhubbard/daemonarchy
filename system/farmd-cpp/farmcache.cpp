// SPDX-License-Identifier: BSD-2-Clause
// farmcache relay|serve|proxy ARGS: the `farmctl cache` tools as a binary of their own (cache_tools.cpp, http.cpp, sha256.cpp, tls.cpp only), so a cloud
// runner that has no toolchain yet can build it with the base compiler: see docs/roadmap/cloud-cache.md.
#include <string>
#include <vector>

#include "cache_tools.hpp"

int main(int argc, char** argv) {
  if (argc < 2) return farmd::cache_main("", {});
  return farmd::cache_main(argv[1], std::vector<std::string>(argv + 2, argv + argc));
}
