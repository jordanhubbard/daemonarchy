// SPDX-License-Identifier: BSD-2-Clause
#include <iostream>

#include "stick.hpp"

int main(int argc, char** argv) {
  try {
    return bt::stick_main(std::vector<std::string>(argv + 1, argv + argc), std::cout);
  } catch (const bt::Exit& e) {
    std::cerr << e.what() << "\n";
    return 1;
  }
}
