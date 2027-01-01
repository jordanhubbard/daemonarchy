// SPDX-License-Identifier: BSD-2-Clause
// `farmctl fetch`: the built files of one component, as a gzip tar. The files are on the workers and in the shared cache, not on this host, so a worker
// that has the commit's tree builds the label (from the cache, when a farm build already made it) and streams its output files back over ssh.
#pragma once
#include <string>
#include <vector>

#include "farm_driver.hpp"

namespace farmd::fetch {

// A label that can be put into a shell script and a file name.
bool label_ok(const std::string& label);
// The script the worker runs: everything it prints goes to stderr, the archive to stdout.
std::string fetch_script(const drv::FarmConfig& c, const drv::Profile& p, const drv::Worker& w, const std::string& c12, const std::string& abi, const std::vector<std::string>& labels);
// `farmctl fetch [--config FILE] [--commit REF] [--abi amd64|aarch64] [--worker NAME] [--repo DIR] -o FILE //label...`
int command(const std::vector<std::string>& args);

}  // namespace farmd::fetch
