// SPDX-License-Identifier: BSD-2-Clause
#include <cstdio>
#include <string>

#include "gpu_report.hpp"

int main(int argc, char** argv) {
  std::string out, err;
  int code = gpureport::run_main(argc, argv, &out, &err);
  std::fwrite(out.data(), 1, out.size(), stdout);
  std::fwrite(err.data(), 1, err.size(), stderr);
  return code;
}
