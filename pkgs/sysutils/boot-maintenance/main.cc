#include <iostream>

#include "maint.h"

int main(int argc, char **argv) {
  maint::Args a;
  std::string error;
  if (!maint::parse_args(argc, argv, &a, &error)) {
    std::cerr << "usage: maintenance {status|verify|install|stage|activate|firmware-stage} [BUNDLE] --signature SIG "
                 "--certificate CERT [--root DIR] [--environment BE] [--firmware-stage DIR] [--require-apple-bcm4364]\n"
              << "error: " << error << "\n";
    return 2;
  }
  return maint::run(a);
}
