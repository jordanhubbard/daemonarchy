// SPDX-License-Identifier: BSD-2-Clause
#include <string>
#include <vector>

#include "build/closure/check_targets.hpp"

int main(int argc, char** argv) { return repo::check_targets_main(std::vector<std::string>(argv + 1, argv + argc)); }
