// The installer's side of daemonarchy-first-boot: the step that leaves the answers a running system has to apply (keyboard, locale, ssh).
#pragma once
#include <string>

#include "apply.h"
#include "config.h"

namespace dinst {

Json first_boot_params(const InstallConfig &config, const std::string &target);   // the plan step's parameters
void h_first_boot(Context &ctx, const Json &params);                              // the "write-first-boot" action

}  // namespace dinst
