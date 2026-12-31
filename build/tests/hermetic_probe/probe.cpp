// Reads the headers an old installworld leaves in /usr/include/c++/v1 (setjmp.h, limits.h, stdint.h, locale.h are not libc++'s own).
#include <csetjmp>
#include <cstdint>
#include <limits>
#include <setjmp.h>
#include <stdint.h>
#include <string>
#include <vector>

int main() {
  std::vector<std::string> v{"hermetic"};
  return static_cast<int>(v.size()) - 1 + (std::numeric_limits<int32_t>::max() > 0 ? 0 : 1);
}
