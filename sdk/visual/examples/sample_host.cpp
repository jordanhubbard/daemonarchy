// SPDX-License-Identifier: BSD-2-Clause
#include <iostream>
#include <memory>

#include "sdk/visual/examples/sample_host.hpp"

int main() {
  auto caps = davisual::detect(1);
  davisual::Raw raw(0);
  davisual::FdSource source(0);
  sample::Hello hello;
  davisual::RunOptions options;
  options.audio = std::make_shared<davisual::NullAudio>();
  auto result = davisual::run_scene(hello, caps, std::cout, source, options);
  return result.reason == "plain" || result.reason == "quit" || result.reason == "done" || result.reason == "eof" ? 0 : 1;
}
