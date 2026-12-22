// SPDX-License-Identifier: BSD-2-Clause
// daemonarchy-extension-verify DIR --pubkey PUBLIC_KEY [--feed TAG]
// Everything the installer checks about a feed directory: index signature, schema and feed name, each bundle's size, hash and
// signature, bounded decompression, safe extraction and manifest/entry agreement. Used by the release staging checks.
#include <cstdio>
#include <string>

#include "bundle.hpp"

int main(int argc, char** argv) {
  std::string dir, pubkey, feed;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--pubkey" && i + 1 < argc) pubkey = argv[++i];
    else if (a == "--feed" && i + 1 < argc) feed = argv[++i];
    else if (dir.empty()) dir = a;
    else { dir.clear(); break; }
  }
  if (dir.empty() || pubkey.empty()) { std::fprintf(stderr, "usage: daemonarchy-extension-verify DIR --pubkey PUBLIC_KEY [--feed TAG]\n"); return 2; }
  try {
    auto index = daeext::verify_feed(dir, pubkey, feed);
    std::printf("verified %zu extensions in feed %s\n", index.get("extensions").arr().size(), index.get("feed").str().c_str());
    return 0;
  } catch (const daeext::BundleError& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}
