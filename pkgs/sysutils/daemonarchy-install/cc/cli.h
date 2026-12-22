#pragma once
#include <string>
#include <vector>

#include "model.h"

namespace dinst {
Disk disk_from_json(const Json &d);
SetInfo set_info_from_json(const Json &d);
// The `plan` verb of daemonarchy_install: prints the dry run; returns the exit status (0, or 2 for a refusal).
int plan_main(const std::vector<std::string> &args, FILE *out, FILE *err);
}  // namespace dinst
