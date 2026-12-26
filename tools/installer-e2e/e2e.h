// End-to-end harness of the 1.7 installer (INSTALL-001), in C++: install a signed set onto a blank virtual disk with the real disk
// commands, check the result, and boot it in QEMU. mkset and sign (sets.cc) make and sign the sets with the C++ distribution tools (//build/tools:distlib).
#pragma once
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace e2e {

// argparse-like options: "--name value", "--name=value", flags, repeatable options, defaults, required, choices, integers.
struct Opt {
  std::string name;                 // without the leading "--"
  bool flag = false, required = false, repeat = false, integer = false;
  std::string def;
  std::vector<std::string> choices;
};

struct Args {
  std::string verb;
  std::map<std::string, std::string> v;
  std::map<std::string, std::vector<std::string>> list;
  std::set<std::string> flags;
  bool has(const std::string &k) const { return v.count(k) && !v.at(k).empty(); }
  const std::string &s(const std::string &k) const { return v.at(k); }
  long n(const std::string &k) const { return std::stol(v.at(k)); }
  bool f(const std::string &k) const { return flags.count(k) > 0; }
};

const std::vector<Opt> &verb_options(const std::string &verb);   // empty for an unknown verb
// Throws UsageError (exit status 2, as argparse does) with the message.
struct UsageError : std::runtime_error { using std::runtime_error::runtime_error; };
Args parse_args(const std::vector<std::string> &argv);          // argv[0] is the verb

// The pure parts, tested without a disk or QEMU.
std::vector<std::string> boot_argv(const Args &a, const std::string &log);
std::string banner_pattern(const std::string &arch, const std::string &hostname);   // ECMAScript regex source
bool banner_ok(const std::string &text, const Args &a);
std::string host_arch(const std::string &machine);                // "x86_64" -> "amd64", ...; "" if unknown
std::vector<std::pair<std::string, int>> expected_files(const std::vector<std::string> &packages);
std::vector<std::string> extra_packages(const std::vector<std::string> &dirs);
dnix::Json install_config(const Args &a, const std::string &key, const std::string &mdigest, const std::string &hash, const std::string &source_set_digest);
std::string replace_all(std::string s, const std::string &from, const std::string &to);
std::string py_repr(const std::string &s);

int run_verb(const Args &a, const std::string &self_dir_hint);

// sets.cc: the set-making verbs.
struct PackageSpec {
  std::string name, version = "1";
  std::vector<std::string> include, exclude;                 // paths below the source; fnmatch patterns on the relative paths
  std::map<std::string, std::string> overrides;              // relative path -> contents, instead of the source's file
  std::map<std::string, unsigned> override_modes;            // the real mode of an override (default 0644)
  std::vector<std::pair<std::string, unsigned>> dirs;        // directories the package makes
};
std::vector<PackageSpec> host_specs(const std::string &src);                                    // kernel, boot-files and base of a FreeBSD tree
std::string make_package(const std::string &src, const PackageSpec &spec, const std::string &out);   // the store path of the package made under `out`
std::string sign_message(const std::string &set_digest);
int cmd_mkset(const Args &a, const std::string &hint);
int cmd_sign(const Args &a, const std::string &hint);

}  // namespace e2e
