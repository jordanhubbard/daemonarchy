#pragma once
#include <cstdio>
#include <string>
#include <vector>

#include "model.h"

namespace dinst {
Disk disk_from_json(const Json &d);
SetInfo set_info_from_json(const Json &d);
// The `plan` verb of daemonarchy_install: prints the dry run; returns the exit status (0, or 2 for a refusal).
int plan_main(const std::vector<std::string> &args, FILE *out, FILE *err);
// The `install` verb (unattended, from a configuration file) and `compat-links`; the status is the process's exit status.
int install_main(const std::vector<std::string> &args, FILE *out, FILE *err);
int interactive_main(const std::vector<std::string> &args, FILE *out, FILE *err);
int compat_links_main(const std::vector<std::string> &args, FILE *out, FILE *err);
}  // namespace dinst
