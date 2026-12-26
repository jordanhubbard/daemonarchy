// Small helpers shared by the build tools (nixtool, disttool): files, paths, Python-compatible text handling.
// The tools replace the Python build helpers of build/nix, build/dist and build/closure/mkdist.py (operator decision 2026-12-24:
// Python is not a build-time requirement of //:world); their output is byte-identical to what those produced.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace bt {

struct Fail : std::runtime_error {
  using std::runtime_error::runtime_error;
};

std::string read_file(const std::string &path);                          // throws Fail
void write_file(const std::string &path, const std::string &data);       // throws Fail
void mkdir_p(const std::string &path);
bool is_symlink(const std::string &p);
bool is_dir(const std::string &p);                                       // follows links
bool is_file(const std::string &p);                                      // follows links
bool exists(const std::string &p);                                       // follows links
std::string readlink_str(const std::string &p);
std::string base_name(const std::string &p);                             // os.path.basename(os.path.normpath(p)) for the usual paths
std::string dir_name(const std::string &p);
std::string join(const std::string &a, const std::string &b);
std::string abspath(const std::string &p);                               // os.path.abspath
std::string normpath(const std::string &p);                              // os.path.normpath
std::string realpath_str(const std::string &p);

std::vector<std::string> split(const std::string &s, char sep);          // str.split(sep): empty fields kept
std::vector<std::string> splitlines(const std::string &s);               // str.splitlines() (\n, \r\n, \r)
std::string strip(const std::string &s);                                 // str.strip()
std::string join_lines(const std::vector<std::string> &v, const std::string &sep);
bool starts_with(const std::string &s, const std::string &p);
bool ends_with(const std::string &s, const std::string &p);
std::string octal(unsigned v, int width);                                // "%0*o"
long parse_octal(const std::string &s);                                  // int(s, 8); throws Fail

// The files of a tree as os.walk(top, followlinks=False) lists them: directories visited top down with their names sorted,
// `files` the non-directories (a symbolic link to a file included, a link to a directory is a directory that is not entered).
struct WalkDir {
  std::string path, rel;                  // rel: "." for the top
  std::vector<std::string> dirs, files;   // sorted names
  std::vector<bool> dir_is_link;          // parallel to dirs
};
void walk(const std::string &top, std::vector<WalkDir> *out);

std::string sorted_join(const std::set<std::string> &s);                 // sorted, one per line, newline after each

}  // namespace bt

namespace bt {
using Args = std::vector<std::string>;

// A small argparse: --name VALUE or --name=VALUE; flags without a value are listed in `flags`.
struct Opts {
  std::map<std::string, std::vector<std::string>> values;
  std::set<std::string> flags;
  std::vector<std::string> positional;
  std::string get(const std::string &k, const std::string &dflt = "") const {
    auto it = values.find(k);
    return it == values.end() || it->second.empty() ? dflt : it->second.back();
  }
  const std::vector<std::string> &all(const std::string &k) const {
    static const std::vector<std::string> none;
    auto it = values.find(k);
    return it == values.end() ? none : it->second;
  }
  bool has(const std::string &k) const { return flags.count(k) || values.count(k); }
};
// `with_value`: the options that take a value; `flag_names`: those that do not. Throws on an unknown option or a missing value.
Opts parse_opts(const Args &args, const std::set<std::string> &with_value, const std::set<std::string> &flag_names);


// Run a command (no shell) in `cwd`, capturing stdout and stderr; returns the exit status (or 128+signal).
int run_capture(const std::vector<std::string> &argv, const std::string &cwd, std::string *out, std::string *err, int timeout_ms = -1);   // on a timeout the child is killed and 124 returned
// Run a command with stdin fed from `input`, discarding nothing: stdout captured; returns the exit status.
int run_pipe(const std::vector<std::string> &argv, const std::string &input, std::string *out);
std::vector<std::string> list_dir(const std::string &path);   // sorted names, empty when it cannot be read
}  // namespace bt
