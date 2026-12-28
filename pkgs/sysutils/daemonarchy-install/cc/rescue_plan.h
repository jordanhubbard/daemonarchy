// The installer step of the recovery console (slice H, rescue): see pkgs/sysutils/daemonarchy-rescue.
#pragma once
#include <string>

#include "config.h"
#include "plan.h"

namespace dinst {

// Adds the step that makes the recovery console start from getty on the first and the serial console of the installed system, and records the
// accounts the console may reset passwords for (root and the installed users). Runs after the accounts exist and before the install is verified.
void rescue_steps(const InstallConfig &config, const std::string &altroot, const Adder &add);

}  // namespace dinst
