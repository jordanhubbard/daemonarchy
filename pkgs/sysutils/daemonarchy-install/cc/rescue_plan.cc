#include "rescue_plan.h"

namespace dinst {

void rescue_steps(const InstallConfig &config, const std::string &altroot, const Adder &add) {
  Step &s = add("rescue", "Set up the recovery console", "user", "account");
  s.argv = {"daemonarchy-rescue", "setup", "--target", altroot};
  for (auto &a : config.accounts) { s.argv.push_back("--account"); s.argv.push_back(a.name); }
}

}  // namespace dinst
