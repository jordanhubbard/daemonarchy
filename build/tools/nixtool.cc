#include <iostream>

#include "build/tools/nixtool.h"
#include "build/tools/util.h"

int main(int argc, char **argv) {
  bt::Args args(argv + 1, argv + argc);
  if (args.empty()) {
    std::cerr << "usage: nixtool stage|index|port|port-index|abi|kbi|check|gen-components|apply-exports ...\n";
    return 2;
  }
  std::string verb = args[0];
  args.erase(args.begin());
  try {
    if (verb == "stage") return bt::stage_main(args);
    if (verb == "index") return bt::index_main(args);
    if (verb == "port") return bt::port_main(args);
    if (verb == "port-index") return bt::port_index_main(args);
    if (verb == "abi") return bt::abi_main(args);
    if (verb == "kbi") return bt::kbi_main(args);
    if (verb == "check") return bt::check_main(args);
    if (verb == "gen-components") return bt::gen_components_main(args);
    if (verb == "apply-exports") return bt::apply_exports_main(args);
    if (verb == "plist") return bt::plist_main(args);
    if (verb == "gomodtxt") return bt::gomodtxt_main(args);
  } catch (const std::exception &e) {
    std::cerr << "nixtool " << verb << ": " << e.what() << "\n";
    return 1;
  }
  std::cerr << "nixtool: unknown verb " << verb << "\n";
  return 2;
}
