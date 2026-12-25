// SPDX-License-Identifier: BSD-2-Clause
// The release tooling (extension-bundle) against the C++ that runs on images: sealing reproduces the committed files, a feed
// staged by extension-bundle verifies with the image-side verifier and refuses a wrong feed name, and table prints it.
// Skipped (with a note) where openssl is not installed.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <iostream>

#include "bundle.hpp"
#include "plugin.hpp"

using namespace daeext;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

static std::string tmpdir() {
  std::string t = std::string(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp") + "/parXXXXXX";
  std::vector<char> b(t.begin(), t.end()); b.push_back(0);
  return mkdtemp(b.data());
}
static bool sh(const std::string& cmd) { return std::system((cmd + " >/dev/null 2>&1").c_str()) == 0; }

int main() {
  if (!sh("openssl version")) { std::cout << "tooling_parity_test: skipped (openssl missing)\n"; return 0; }
  std::string root = tmpdir();
  const std::vector<std::string> games = {"fishtank", "hordeshot", "rockdrift", "shatter", "wyrm"};
  // sealing: the sealer reproduces the committed files
  std::string py = root + "/py", cpp = root + "/cpp";  // py is the unsealed-tree copy the feed is staged from
  CHECK(sh("mkdir -p " + py + " " + cpp + " && cp -RL extensions/games/* " + py + "/ && cp -RL extensions/games/* " + cpp + "/ && rm -f " + py + "/BUILD.bazel " + cpp + "/BUILD.bazel"));
  std::string err;
  for (auto& g : games) CHECK(davisual::plugin::seal_manifest(cpp + "/" + g, &err));
  davisual::plugin::write_index(cpp);
  for (auto& g : games) {
    CHECK(slurp(cpp + "/" + g + "/manifest.json") == slurp("extensions/games/" + g + "/manifest.json"));
  }
  CHECK(slurp(cpp + "/index.json") == slurp("extensions/games/index.json"));
  // a feed staged by extension-bundle verifies in C++
  std::string key = root + "/dev.key", pub = root + "/dev.pub", feed = root + "/feed";
  CHECK(sh("openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out " + key + " && openssl pkey -in " + key + " -pubout -out " + pub));
  std::string sources;
  for (auto& g : games) sources += " " + cpp + "/" + g;
  std::string verifier = "system/extensions/daemonarchy-extension-verify";
  std::string tool = "system/extensions/extension-bundle";
  CHECK(sh(tool + " stage" + sources + " --out " + feed +
           " --feed extensions-16-amd64-1.4.1 --arch amd64 --key " + key + " --pubkey " + pub));
  CHECK(sh(tool + " verify " + feed + " --pubkey " + pub + " --feed extensions-16-amd64-1.4.1"));
  CHECK(!sh(tool + " verify " + feed + " --pubkey " + pub + " --feed extensions-16-amd64-9.9.9"));
  CHECK(verify_feed(feed, pub, "extensions-16-amd64-1.4.1").get("extensions").arr().size() == 5);
  // the verifier is a program with the right exit codes
  CHECK(sh(verifier + " " + feed + " --pubkey " + pub + " --feed extensions-16-amd64-1.4.1"));
  CHECK(!sh(verifier + " " + feed + " --pubkey " + pub + " --feed extensions-16-amd64-9.9.9"));
  CHECK(sh(tool + " table " + feed));
  std::cout << (failures ? "FAILED\n" : "tooling_parity_test: all passed\n");
  return failures ? 1 : 0;
}
