#include <iostream>

#include "applefw.h"

int main(int argc, char **argv) {
  applefw::Args args;
  if (!applefw::parse_args(argc, argv, &args, std::cerr)) return 2;
  return applefw::run(args, applefw::production(), std::cout, std::cerr);
}
