// The builder side of the distribution format (DIST-001, docs/roadmap/distribution-format.md): the NAR writer, the FastCDC chunker, the zstd
// encoder, the chunk store and pack. It replaces build/dist/dist.py; the reader side (sources, verified manifests, NAR restore, unpack)
// is the dnix library (pkgs/sysutils/daemonarchy-pkg/dnix), which this builds on and does not repeat.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace bt {

struct ChunkParams {
  int64_t min = 256 << 10, avg = 1 << 20, max = 4 << 20;
};
void check_params(const ChunkParams &p);   // throws Fail unless 64 < min < avg < max and avg is a power of two

using Emit = std::function<void(const std::string &)>;

// The Nix archive of a file, symbolic link or directory tree, as the blocks Python's nar_stream yielded.
void nar_stream(const std::string &path, const Emit &emit);

// The content-defined chunks (FastCDC, 64-bit gear hash, normalised chunking) of the concatenation of the blocks fed in.
class Chunker {
 public:
  Chunker(const ChunkParams &p, std::function<void(const std::string &)> out);
  void feed(const std::string &block);
  void finish();

 private:
  size_t find_cut(size_t n) const;
  ChunkParams p_;
  std::function<void(const std::string &)> out_;
  std::string buf_;
  size_t head_ = 0;
  uint64_t ms_, ml_;
};

std::string zstd_compress(const std::string &raw, int level);

struct PackStats {
  long chunks = 0, new_chunks = 0, reused = 0;
  long long compressed = 0;
};

// A directory store: idempotent writes by digest, atomic rename.
class ChunkStore {
 public:
  ChunkStore(const std::string &root, int level) : root_(root), level_(level) {}
  // Store raw under chunks/<aa>/<digest>.zst unless it is there; returns the compressed size written, or -1 when it was deduped.
  long long put_chunk(const std::string &digest, const std::string &raw);
  std::string put_manifest(const std::string &kind, const dnix::Json &manifest);   // returns the digest
  const std::string &root() const { return root_; }

 private:
  bool put(const std::string &rel, const std::string &data);
  std::string root_;
  int level_;
};

// Chunk the store paths into the store and return the set manifest digest. meta adds top-level fields of the set manifest.
std::string pack(ChunkStore &store, const std::vector<std::string> &paths, const std::string &name, const std::string &version,
                 const std::string &store_dir, const std::string &abi, const std::string &stratum, const ChunkParams &params, PackStats *stats,
                 const dnix::Json *meta);

struct TreeStat {
  long chunks = 0;
  long long bytes = 0, avg = 0, min = 0, max = 0;
  double seconds = 0;
};
TreeStat stat_tree(const std::string &path, const ChunkParams &params);

std::string nar_hash_string(const std::string &hexdigest);   // "sha256:" + nix32
std::string sha256_hex_of(const std::string &data);
std::string canonical(const dnix::Json &j);

}  // namespace bt
