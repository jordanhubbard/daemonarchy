// srcref: the fetch-stage tool of the Daemonarchy build (MONO-001). C++17, standard library and POSIX only, so a host with nothing but the
// FreeBSD base can compile it with its own c++ (build/fetch/source_ref.bzl) and run it. It replaces source_ref.py, tree_digest.py,
// go_modcache.py and unpack_upstream.py.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace srcref {

struct Error : std::runtime_error {
  explicit Error(const std::string &m) : std::runtime_error(m) {}
};

// ---- JSON (ordered objects; numbers kept as their text), dumped the way Python's json.dump(indent=1) does ----
struct Json {
  enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
  bool b = false;
  std::string s;  // string value, or the text of a number
  std::vector<Json> a;
  std::vector<std::pair<std::string, Json>> o;

  static Json str(const std::string &v) { Json j; j.type = Str; j.s = v; return j; }
  static Json num(long long v) { Json j; j.type = Num; j.s = std::to_string(v); return j; }
  static Json array() { Json j; j.type = Arr; return j; }
  static Json object() { Json j; j.type = Obj; return j; }
  const Json *get(const std::string &k) const;
  std::string get_str(const std::string &k, const std::string &def = "") const;
  // set replaces the value of an existing key in place, otherwise appends (Python dict assignment).
  void set(const std::string &k, Json v);
  static Json parse(const std::string &text);
  std::string dump(int indent = 1) const;
};
Json read_json_file(const std::string &path);

// ---- hashes ----
class Sha256 {
 public:
  Sha256();
  void update(const void *data, size_t n);
  std::string final_hex();
  std::string final_raw();
 private:
  void block(const uint8_t *p);
  uint32_t h_[8];
  uint8_t buf_[64];
  uint64_t total_ = 0;
  size_t fill_ = 0;
};
std::string sha256_hex(const std::string &data);
std::string sha256_file(const std::string &path);
uint32_t crc32(const std::string &data);

// ---- tree digest (build/fetch/tree_digest.py): SHA-256 over sorted "<x|-> <sha256 or ->target> <path>" lines ----
std::string tree_digest(const std::string &root);
// Python's ordering of str with surrogateescape (code point order); used for every sorted name list.
bool py_less(const std::string &a, const std::string &b);

// ---- SOURCE.json ----
std::string host_arch();
std::vector<std::string> problems(const Json &d);
std::string digest_for(const Json &d);
// Apply patches and arch_patches, remove "delete" files and the .orig backups patch(1) made, verify result_digest.
void finish_tree(const Json &d, const std::string &dest, const std::string &pkgdir);

// ---- archives ----
// A reproducible tar of `members` (paths relative to `root`) into `out`: entries in byte order, owner 0, no names, mtime 0, modes 0755 for
// directories and executables and 0644 otherwise, pax headers only for what ustar cannot hold. `exclude` are paths (and everything below them).
void write_archive(const std::string &out, const std::string &root, const std::vector<std::string> &members, const std::set<std::string> &exclude);
std::string lzip_decompress(const std::string &data);
std::string sniff_archive(const std::string &data);  // tar.gz tar.xz tar.bz2 tar.zst tar.lz tar zip
struct ZipEntry { std::string name, data; };
std::vector<ZipEntry> read_zip(const std::string &data);
std::string inflate_raw(const std::string &in, size_t out_size);

// ---- Go module cache verification (build/fetch/go_modcache.py minus the download) ----
std::string go_h1(std::vector<std::pair<std::string, std::string>> files);
void verify_go_modcache(const std::string &gosum, const std::string &modcache);
std::string go_escape(const std::string &s);

// ---- process and file helpers ----
std::string read_file(const std::string &path);
void write_file(const std::string &path, const std::string &data);
void make_dirs(const std::string &path);
void remove_tree(const std::string &path);
int run_command(const std::vector<std::string> &argv, const std::string &cwd, std::string *output);

int cli_main(int argc, char **argv);

}  // namespace srcref
