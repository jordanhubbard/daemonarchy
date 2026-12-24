// The client side of the distribution format (DIST-001, docs/roadmap/distribution-format.md): sources, verified manifests,
// chunk reassembly, NAR restore and the signature policy. Reads only; the builder-side chunking stays in build/dist/dist.py.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "hash.h"
#include "json.h"

namespace dnix {

constexpr const char *kFormat = "daemonarchy-dist/1";

struct NotFound : Error {
  using Error::Error;
};

bool is_digest(const std::string &s);        // 64 lowercase hex digits
bool is_store_name(const std::string &s);    // <32 nix32 chars>-<name>

// ---- sources: a directory or (later) an http(s) base URL; several are tried in order, every object is checked
class Source {
 public:
  virtual ~Source() = default;
  virtual Bytes get(const std::string &rel, size_t limit) = 0;   // throws NotFound or Error
  virtual std::string name() const = 0;
};

class DirSource : public Source {
 public:
  explicit DirSource(std::string root) : root_(std::move(root)) {}
  Bytes get(const std::string &rel, size_t limit) override;
  std::string name() const override { return "dir:" + root_; }

 private:
  std::string root_;
};

class Sources {
 public:
  explicit Sources(const std::vector<std::string> &specs);   // throws Error for a spec this build cannot read
  Json manifest(const std::string &kind, const std::string &digest);   // kind: "sets" or "paths"
  Bytes chunk(const std::string &digest, size_t size);
  Bytes object(const std::string &rel, size_t limit, const std::function<void(const Bytes &)> &check);   // a named file (the catalog); check throws to reject a copy
  std::vector<std::string> failures;

 private:
  std::mutex mu_;
  std::vector<std::unique_ptr<Source>> sources_;
  std::map<std::string, int> strikes_;
  Bytes fetch(const std::string &rel, size_t limit, const std::function<void(const Bytes &)> &check);
};

// ---- manifests
std::string canonical_without_signatures(const Json &manifest);
std::string manifest_digest(const Json &manifest);                 // SHA-256 of the canonical body without "signatures"
Json parse_manifest(const std::string &data, const std::string &digest, const std::string &kind);
std::string fingerprint(const std::string &store_path, const std::string &nar_hash, int64_t nar_size, std::vector<std::string> refs);

// ---- signature policy (public keys only; Nix's textual form name:base64)
struct Keys {
  std::map<std::string, Bytes> by_name;
  static Keys parse(const std::vector<std::string> &texts);      // throws Error on a malformed key
  bool any_valid(const Json &signatures, const std::string &message) const;
};
constexpr const char *kSetMessage = "daemonarchy-dist-set/1 ";   // PROVISIONAL (SIGN-001): same as the Python installer
// "verified", "unsigned-dev" (no valid signature, development allowed) or "unverified"
std::string set_signature_status(const Json &set, const std::string &digest, const Keys &keys, bool allow_unsigned_dev);

// ---- paths and sets
void check_path_manifest(const Json &manifest, const Keys *keys);   // throws unless the manifest is sound and (with keys) signed
struct UnpackResult {
  int paths = 0, skipped = 0;
  long chunks = 0;
  int64_t bytes = 0;
  std::string set_name;
};
// Rebuild every path of the set into target (empty: verify only). A path already in target is skipped; each path is
// rebuilt under a temporary name, checked against its narHash and narSize, and only then renamed into place.
UnpackResult unpack(const std::string &set_digest, Sources &sources, const std::string &target, const Keys *keys,
                    const std::function<void(const std::string &)> &log);

// NAR (Nix archive) restore from a block stream: with dest, write the tree (files 0444/0555, directories 0555); else validate.
class Stream {
 public:
  using Next = std::function<bool(Bytes *)>;   // fills the next block; false at the end
  explicit Stream(Next n) : next_(std::move(n)) {}
  void take(size_t n, uint8_t *out);
  bool at_end();
  uint64_t u64();
  std::string string(size_t limit = 1 << 16);
  void expect(const std::string &w);
  void padding(size_t n);
  void spool(uint64_t n, int fd);               // copy n bytes to fd (-1: discard)

 private:
  void fill();
  Next next_;
  Bytes buf_;
  size_t pos_ = 0;
};
void restore_nar(Stream &s, const std::string &dest);
void force_remove(const std::string &path);   // delete a tree whose directories are 0555

}  // namespace dnix
