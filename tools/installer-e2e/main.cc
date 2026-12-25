#include <unistd.h>

#include <cstdio>
#include <filesystem>

#include "e2e.h"

int main(int argc, char **argv) {
  std::vector<std::string> v(argv + 1, argv + argc);
  try {
    e2e::Args a = e2e::parse_args(v);
    e2e::set_raw_args(v);
    char exe[4096];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    std::string hint = n > 0 ? std::filesystem::path(std::string(exe, n)).parent_path().string() : ".";
    return e2e::run_verb(a, hint);
  } catch (const e2e::UsageError &e) {
    fprintf(stderr, "usage: installer-e2e {mkset,sign,install,migrate-test,boot} ...\ninstaller-e2e: error: %s\n", e.what());
    return 2;
  }
}
