// SPDX-License-Identifier: BSD-2-Clause
// hermetic-audit: does a worker leak into the build? It runs a probe compile through the hermetic-cc rewrite and fails if any
// header the preprocessor opened, any include search directory or any linker search path lies outside what the rule declared.
// `host` lists the files of the worker's libc++ include tree that the monorepo does not provide (what an older installworld left
// behind); those shadow nothing under -nostdinc++ but break every build that is not hermetic.
#pragma once
#include <set>
#include <string>
#include <vector>

#include "hcc.hpp"

namespace hca {

struct Leak {
  std::string kind;    // header, search-dir, link-dir, link-file, stale-file, compile
  std::string path;
  std::string detail;
};

struct Probe {
  std::vector<std::string> headers;      // every file `-H` shows, nested includes too
  std::vector<std::string> search_dirs;  // the "#include <...> search starts here" list of `-v`
};

// Parses the stderr of `cc -v -H -fsyntax-only`.
Probe parse_probe_output(const std::string& text);

// Headers and search directories that are not under one of `allow` (absolute directories; the probe's own directory is one).
std::vector<Leak> check_probe(const Probe& p, const std::vector<std::string>& allow);

// The stderr of `cc -###`: every `-L`, `-internal-isystem`, `--sysroot` and absolute library or object path of the linker and
// cc1 command lines. A search directory or file under a deny prefix is a leak; with link_sysroot set, so is one under /usr/lib or /lib.
std::vector<Leak> check_plan(const std::string& text, const hcc::Config& cfg);

// Relative file names under `prefix` of the manifest lines "F|A|L<TAB>name<TAB>source" (build/sysroot/manifest.txt).
std::set<std::string> manifest_names(const std::string& manifest, const std::string& prefix);

// Files and symlinks below `root` (relative names) that are not in `expected`: stale installs.
std::vector<Leak> stale_files(const std::string& root, const std::set<std::string>& expected);

// The probe translation units.
std::string probe_source(bool cxx);

int main_audit(int argc, char** argv);

}  // namespace hca
