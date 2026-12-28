// daemonarchy-net: network bring-up (Ethernet, USB tethering, Wi-Fi), route and DNS selection, the Apple T2 link and the screens for them.
#include <iostream>

#include "cli.h"

int main(int argc, char **argv) {
  std::vector<std::string> args(argv + 1, argv + argc);
  dnet::RealHost host;
  return dnet::cli_main(args, host, dnet::Paths::from_env(), std::cout, std::cerr);
}
