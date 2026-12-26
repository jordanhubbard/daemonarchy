// daemonarchy-peer-discover FAMILY: base URLs of the LAN package caches that hold FAMILY, one per line (same as `disttool discover`).
#include <iostream>

#include "build/tools/peers.h"

int main(int argc, char **argv) {
  try {
    return bt::discover_main(std::vector<std::string>(argv + 1, argv + argc));
  } catch (const std::exception &e) {
    std::cerr << "daemonarchy-peer-discover: " << e.what() << "\n";
    return 1;
  }
}
