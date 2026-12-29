// SPDX-License-Identifier: BSD-2-Clause
// hermetic-cc: the compiler driver an upstream_build action sees as cc, c++, gcc, g++, clang, clang++ and cpp.
//
// A build must depend on its declared inputs only. The upstream build systems (cmake, meson, autotools) run the compiler they
// find, and that compiler reads the worker's /usr/include, /usr/local and /usr/lib. This driver runs the real compiler with
// -nostdinc -nostdinc++ and the include directories the rule declared (the monorepo's libc++ and base headers, the compiler's
// own headers, the generated overlay), and it removes every -I/-L/-rpath/-B option and every library operand that points at
// the worker (/usr/local, /usr/include, /usr/lib, /opt, ...). What it removes is logged, never printed: configure scripts treat
// stderr output as a failed check. A library operand on the host cannot be dropped, so that compile or link fails instead.
//
// The configuration is the environment (DA_HCC_*), set by build/rules/pkg.bzl through `hermetic-cc env`.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace hcc {

struct Config {
  std::string real = "/usr/bin/cc";   // the C compiler driver
  std::string real_cxx;                // the C++ driver; empty: real with --driver-mode=g++
  std::vector<std::string> pre_args;   // always first (native clang: --ld-path=..., -Qunused-arguments)
  std::vector<std::string> isystem;    // -isystem, in order, for C and C++
  std::vector<std::string> cxx_isystem;  // -isystem before those, C++ only (libc++)
  std::vector<std::string> idirafter;
  std::string link_sysroot;            // --sysroot for links; empty: the driver's default library search
  std::string libpath;                 // prepended to LD_LIBRARY_PATH for the compiler (native clang's libraries)
  std::vector<std::string> deny;       // host path prefixes that must not reach the compiler
  std::string log;                     // file that records what was removed
};

// The worker paths a build must not read. Lexical prefixes, whole path components.
std::vector<std::string> default_deny();

// Collapses ".", ".." and repeated slashes; relative paths stay relative.
std::string normalize(const std::string& path);

// path is one of the deny prefixes or below one, and not below an allowed directory of the config.
bool is_host_path(const Config& cfg, const std::string& path);

// Splits a colon-separated list; empty items are dropped.
std::vector<std::string> split(const std::string& s, char sep);

Config config_from_env(const std::function<const char*(const char*)>& get);

struct Rewrite {
  std::vector<std::string> argv;       // what to exec, argv[0] included
  std::vector<std::string> removed;    // options taken out, for the log
  std::string error;                   // non-empty: refuse (a host library operand)
};

// prog is the name the driver was called by (cc, c++, g++, cpp, ...), args the arguments after it.
Rewrite rewrite(const Config& cfg, const std::string& prog, const std::vector<std::string>& args);

// The shell lines `hermetic-cc env` prints: DA_HCC_* made absolute against cwd, a directory of cc/c++/... links to `self`
// under tmpdir, PATH, CC, CXX, CPP and the cmake toolchain file. Returns an empty string and sets *err on failure.
std::string env_script(const std::function<const char*(const char*)>& get, const std::string& cwd, const std::string& self,
                       const std::string& tmpdir, std::string* err);

// The driver names the shim directory holds.
const std::vector<std::string>& shim_names();

// Environment variables the driver removes before it runs the compiler.
const std::vector<std::string>& scrubbed_env();

int main_driver(int argc, char** argv);

}  // namespace hcc
