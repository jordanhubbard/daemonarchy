// SPDX-License-Identifier: BSD-2-Clause
#include <iostream>

#include "decode.hpp"

int main(int argc, char** argv) { return bt::decode_main(std::vector<std::string>(argv + 1, argv + argc), std::cout); }
