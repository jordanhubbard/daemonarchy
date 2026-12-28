// SPDX-License-Identifier: BSD-2-Clause
// portgen: convert a FreeBSD port into a native super-source package of the monorepo (MONO-001).  See README.md.
// The port's Makefile is read, not run: plain assignments only, `.if` and `.for` blocks are skipped and counted.
#pragma once
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace portgen {

using Strs = std::vector<std::string>;

// ---- JSON values, ordered, printed as Python's json.dumps does (ensure_ascii) -------------------------------------------------
struct J {
  enum T { Null, Int, Raw, Str, Arr, Obj } t = Null;
  long long i = 0;
  std::string s;  // Str, or the literal text of a Raw number
  std::vector<J> a;
  std::vector<std::pair<std::string, J>> o;
  static J str(std::string v) { J j; j.t = Str; j.s = std::move(v); return j; }
  static J num(long long v) { J j; j.t = Int; j.i = v; return j; }
  static J arr() { J j; j.t = Arr; return j; }
  static J obj() { J j; j.t = Obj; return j; }
  J& set(const std::string& k, J v);  // replaces in place or appends
  J* find(const std::string& k);
  const J* find(const std::string& k) const;
  std::string get_str(const std::string& k) const;
};
std::string dumps(const J& v, int indent = -1);  // indent < 0: one line, ", " and ": " separators
J parse_json(const std::string& text);           // throws std::runtime_error

// ---- helpers shared with the tests ------------------------------------------------------------------------------------------------
Strs shlex_split(const std::string& s, bool* ok);  // Python's shlex.split (POSIX); *ok false where it raises ValueError
std::string shq(const std::string& x);
std::string sha256_hex(const std::string& data);

class Makefile {
 public:
  explicit Makefile(const std::string& text);
  std::map<std::string, std::string> vars;
  int skipped = 0;
  std::set<std::string> unresolved;
  Strs hooks;
  std::vector<std::pair<std::string, Strs>> targets;  // in first-seen order

  std::string get(const std::string& name);
  Strs words(const std::string& name);
  std::string expand(const std::string& s, int depth = 0);
};

struct Translated {
  bool ok;
  std::string sh;
  std::string why;
};

class Port {
 public:
  Port(const std::string& origin, const std::string& ports_dir);
  std::string origin, dir, name, version;
  Makefile mk;
  Strs uses, on, patches;
  bool files_used = false;  // a hook reads ${FILESDIR}: the non-patch files of the port are kept in files/ of the package
  std::string src_dir;  // the unpacked tree, when known (set by convert before recipe())
  std::vector<std::pair<std::string, std::string>> distinfo;  // file name -> sha256, in file order

  std::pair<std::string, std::string> build_system();  // (system, why)
  struct Distfile { std::string name, sha, url; };
  std::optional<Distfile> distfile();
  struct Patchfile { std::string name, sha, url; int strip = 0; };
  std::vector<Patchfile> patchfiles();  // PATCHFILES: patches fetched from PATCH_SITES
  Strs args(const std::string& var);
  static std::string clean(const std::string& a);
  // ({phase: shell} in phase order of first insertion, [problems])
  struct Hooks { std::vector<std::pair<std::string, std::string>> out; Strs problems; };
  const Hooks& hook_shell(const std::string& system = "");
  std::string recipe(const std::string& system, const std::string& dest, const std::vector<std::pair<std::string, std::string>>& links = {});

 private:
  std::optional<Hooks> hooks_;
  std::string hooks_system_;
};

Translated translate_hook(Port& port, const Strs& lines, const std::string& system);
std::vector<std::pair<std::string, std::string>> split_deps(Makefile& mk, const std::string& name);
Strs option_flags(Makefile& mk, const std::string& kind);

using Manifest = std::map<std::string, std::map<std::string, std::string>>;  // origin -> row
Manifest load_manifest(const std::string& path);
std::optional<std::string> label_for(const std::string& tree, const Manifest& manifest, const std::string& origin);

Strs drop_git_metadata(const std::string& src);
Strs drop_odd_names(const std::string& src);
std::vector<std::pair<std::string, std::string>> drop_symlinks(const std::string& src);

struct Args {
  std::string command;
  Strs origins;
  std::string ports, tree, manifest, distdir, system;
  bool dry_run = false, deps = false, force = false, ignore_hooks = false;
  std::set<std::string> seen;
};
J convert(const std::string& origin, Args& args, const Manifest& manifest);
int run_main(int argc, char** argv);

}  // namespace portgen
