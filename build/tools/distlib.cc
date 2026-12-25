#include "build/tools/distlib.h"

#include <sys/types.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zstd.h>

#include <cerrno>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>

#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/dist.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"

namespace bt {
namespace {

constexpr size_t kWindow = 64;
constexpr size_t kBlock = 1 << 20;

std::string u64le(uint64_t v) {
  std::string s(8, '\0');
  for (int i = 0; i < 8; i++) s[(size_t)i] = (char)((v >> (8 * i)) & 0xff);
  return s;
}
std::string nar_s(const std::string &d) { return u64le(d.size()) + d + std::string((8 - d.size() % 8) % 8, '\0'); }

void nar_node(const std::string &path, const Emit &emit) {
  struct stat st;
  if (lstat(path.c_str(), &st) != 0) throw Fail(path + ": " + strerror(errno));
  emit(nar_s("("));
  emit(nar_s("type"));
  if (S_ISLNK(st.st_mode)) {
    emit(nar_s("symlink") + nar_s("target") + nar_s(readlink_str(path)));
  } else if (S_ISREG(st.st_mode)) {
    emit(nar_s("regular"));
    if (st.st_mode & 0100) emit(nar_s("executable") + nar_s(""));
    emit(nar_s("contents"));
    emit(u64le((uint64_t)st.st_size));
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) throw Fail(path + ": " + strerror(errno));
    uint64_t left = (uint64_t)st.st_size;
    std::string buf(kBlock, '\0');
    while (left) {
      ssize_t n = read(fd, &buf[0], (size_t)std::min<uint64_t>(kBlock, left));
      if (n <= 0) { close(fd); throw Fail("'" + path + "' shrank while archiving"); }
      left -= (uint64_t)n;
      emit(std::string(buf.data(), (size_t)n));
    }
    close(fd);
    size_t pad = (8 - (uint64_t)st.st_size % 8) % 8;
    if (pad) emit(std::string(pad, '\0'));
  } else if (S_ISDIR(st.st_mode)) {
    emit(nar_s("directory"));
    for (const auto &name : list_dir(path)) {
      emit(nar_s("entry") + nar_s("(") + nar_s("name") + nar_s(name) + nar_s("node"));
      nar_node(path + "/" + name, emit);
      emit(nar_s(")"));
    }
  } else {
    throw Fail("'" + path + "' is not a regular file, directory or symlink");
  }
  emit(nar_s(")"));
}

const std::array<uint64_t, 256> &gear() {
  static const std::array<uint64_t, 256> table = [] {
    std::array<uint64_t, 256> t{};
    for (int i = 0; i < 256; i++) {
      std::string in = "daemonarchy-dist/1 gear ";
      in += (char)i;
      auto d = dnix::sha256(in.data(), in.size());
      uint64_t v = 0;
      for (int k = 0; k < 8; k++) v = (v << 8) | d[(size_t)k];
      t[(size_t)i] = v;
    }
    return t;
  }();
  return table;
}

uint64_t top_bits(int n) { return n <= 0 ? 0 : (n >= 64 ? ~0ULL : ((1ULL << n) - 1) << (64 - n)); }

// the 64-bit gear hash over the 64 bytes before a cut; the same for every container of the bytes
}  // namespace

void nar_stream(const std::string &path, const Emit &emit) {
  emit(nar_s("nix-archive-1"));
  nar_node(path, emit);
}

void check_params(const ChunkParams &p) {
  if (!((int64_t)kWindow < p.min && p.min < p.avg && p.avg < p.max) || (p.avg & (p.avg - 1)))
    throw Fail("need " + std::to_string(kWindow) + " < min < avg < max and a power-of-two avg, got min=" + std::to_string(p.min) + " avg=" +
               std::to_string(p.avg) + " max=" + std::to_string(p.max));
}

Chunker::Chunker(const ChunkParams &p, std::function<void(const std::string &)> out) : p_(p), out_(std::move(out)) {
  check_params(p);
  int bits = 63 - __builtin_clzll((uint64_t)p.avg);   // log2(avg); normalisation level 2 as in FastCDC
  ms_ = top_bits(bits + 2);
  ml_ = top_bits(bits - 2);
}

// length of the next chunk of the n bytes at buf_[head_]: nothing is hashed before min; bytes before the average size use the stricter
// mask, later ones the looser; max forces a cut
size_t Chunker::find_cut(size_t n) const {
  size_t lo = (size_t)p_.min, avg = (size_t)p_.avg, hi = (size_t)p_.max;
  if (n <= lo) return n;
  size_t limit = std::min(n, hi);
  const uint8_t *data = (const uint8_t *)buf_.data() + head_;
  const auto &g = gear();
  uint64_t h = 0;
  for (size_t k = lo - kWindow; k < lo; k++) h = (h << 1) + g[data[k]];
  size_t i = lo;
  struct Stage { size_t stop; uint64_t mask; };
  for (Stage s : {Stage{std::min(avg, limit), ms_}, Stage{limit, ml_}}) {
    while (i < s.stop) {
      h = (h << 1) + g[data[i]];
      i++;
      if (!(h & s.mask)) return i;
    }
  }
  return limit;
}

void Chunker::feed(const std::string &block) {
  buf_ += block;
  size_t max = (size_t)p_.max;
  while (buf_.size() - head_ >= max) {
    size_t cut = find_cut(buf_.size() - head_);
    out_(buf_.substr(head_, cut));
    head_ += cut;
    if (head_ > (1 << 24) && head_ * 2 > buf_.size()) { buf_.erase(0, head_); head_ = 0; }
  }
}

void Chunker::finish() {
  while (buf_.size() > head_) {
    size_t cut = find_cut(buf_.size() - head_);
    out_(buf_.substr(head_, cut));
    head_ += cut;
  }
  buf_.clear();
  head_ = 0;
}

std::string zstd_compress(const std::string &raw, int level) {
  std::string out(ZSTD_compressBound(raw.size()), '\0');
  size_t n = ZSTD_compress(&out[0], out.size(), raw.data(), raw.size(), level);
  if (ZSTD_isError(n)) throw Fail(std::string("zstd compress failed: ") + ZSTD_getErrorName(n));
  out.resize(n);
  return out;
}

std::string nar_hash_string(const std::string &hexdigest) {
  std::vector<uint8_t> raw;
  for (size_t i = 0; i + 1 < hexdigest.size(); i += 2) raw.push_back((uint8_t)std::stoi(hexdigest.substr(i, 2), nullptr, 16));
  return "sha256:" + dnix::nix32(raw.data(), raw.size());
}

std::string sha256_hex_of(const std::string &data) { return dnix::hex(dnix::sha256(data.data(), data.size())); }
std::string canonical(const dnix::Json &j) { return j.canonical(); }

bool ChunkStore::put(const std::string &rel, const std::string &data) {
  std::string path = join(root_, rel);
  if (exists(path)) return false;
  mkdir_p(dir_name(path));
  std::string tmpl = join(dir_name(path), ".tmp-XXXXXX");
  std::vector<char> t(tmpl.begin(), tmpl.end());
  t.push_back('\0');
  int fd = mkstemp(t.data());
  if (fd < 0) throw Fail(tmpl + ": " + strerror(errno));
  size_t off = 0;
  while (off < data.size()) {
    ssize_t n = write(fd, data.data() + off, data.size() - off);
    if (n < 0) { close(fd); unlink(t.data()); throw Fail(std::string(t.data()) + ": " + strerror(errno)); }
    off += (size_t)n;
  }
  fchmod(fd, 0644);
  close(fd);
  if (rename(t.data(), path.c_str()) != 0) { unlink(t.data()); throw Fail(path + ": " + strerror(errno)); }
  return true;
}

long long ChunkStore::put_chunk(const std::string &digest, const std::string &raw) {
  std::string rel = "chunks/" + digest.substr(0, 2) + "/" + digest + ".zst";
  if (exists(join(root_, rel))) return -1;
  std::string blob = zstd_compress(raw, level_);
  return put(rel, blob) ? (long long)blob.size() : -1;
}

std::string ChunkStore::put_manifest(const std::string &kind, const dnix::Json &manifest) {
  std::string digest = dnix::manifest_digest(manifest);
  put(kind + "/" + digest + ".json", manifest.canonical());
  return digest;
}

namespace {

bool nix32_char(unsigned char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z' && c != 'e' && c != 'o' && c != 'u' && c != 't');
}

// the 32-character runs of nix32 letters a regex `[nix32]{32}` finds, left to right and not overlapping
void scan_refs(const std::string &block, std::string *tail, const std::map<std::string, std::string> &candidates, std::set<std::string> *found) {
  std::string data = *tail + block;
  size_t i = 0, n = data.size();
  while (i < n) {
    if (!nix32_char((unsigned char)data[i])) { i++; continue; }
    size_t j = i;
    while (j < n && nix32_char((unsigned char)data[j])) j++;
    for (size_t k = i; k + 32 <= j; k += 32) {
      std::string h = data.substr(k, 32);
      if (candidates.count(h)) found->insert(h);
    }
    i = j;
  }
  *tail = data.size() > 31 ? data.substr(data.size() - 31) : data;
}

dnix::Json jstr(const std::string &s) { dnix::Json j; j.type = dnix::Json::String; j.s = s; return j; }
dnix::Json jint(int64_t v) { dnix::Json j; j.type = dnix::Json::Int; j.i = v; return j; }

std::string pack_path(ChunkStore &store, const std::string &path, const std::string &store_dir, const std::string &abi, const std::string &stratum,
                      const std::map<std::string, std::string> &candidates, const ChunkParams &params, PackStats *stats) {
  std::string name = base_name(path);
  if (!dnix::is_store_name(name)) throw Fail("'" + name + "' is not named like a store path (<32 nix32 chars>-name)");
  std::string sd = store_dir;
  while (!sd.empty() && sd.back() == '/') sd.pop_back();
  std::string store_path = sd + "/" + name;
  dnix::Sha256 nar;
  uint64_t size = 0;
  std::set<std::string> found;
  std::string tail;
  dnix::Json chunks;
  chunks.type = dnix::Json::Array;
  Chunker chunker(params, [&](const std::string &raw) {
    std::string digest = sha256_hex_of(raw);
    long long written = store.put_chunk(digest, raw);
    dnix::Json c;
    c.type = dnix::Json::Array;
    c.a.push_back(jstr(digest));
    c.a.push_back(jint((int64_t)raw.size()));
    chunks.a.push_back(c);
    if (stats) {
      stats->chunks++;
      (written >= 0 ? stats->new_chunks : stats->reused)++;
      stats->compressed += written > 0 ? written : 0;
    }
  });
  nar_stream(path, [&](const std::string &block) {
    scan_refs(block, &tail, candidates, &found);
    nar.update(block.data(), block.size());
    size += block.size();
    chunker.feed(block);
  });
  chunker.finish();
  std::vector<std::string> refs;
  for (const auto &h : found) refs.push_back(candidates.at(h));
  std::sort(refs.begin(), refs.end());
  dnix::Json m;
  m.type = dnix::Json::Object;
  m.set("format", jstr(dnix::kFormat));
  m.set("kind", jstr("path"));
  m.set("storePath", jstr(store_path));
  m.set("narHash", jstr(nar_hash_string(dnix::hex(nar.finish()))));
  m.set("narSize", jint((int64_t)size));
  dnix::Json r;
  r.type = dnix::Json::Array;
  for (const auto &x : refs) r.a.push_back(jstr(x));
  m.set("references", r);
  m.set("chunks", chunks);
  dnix::Json ck;
  ck.type = dnix::Json::Object;
  ck.set("algo", jstr("fastcdc-gear64"));
  ck.set("min", jint(params.min));
  ck.set("avg", jint(params.avg));
  ck.set("max", jint(params.max));
  m.set("chunker", ck);
  m.set("codec", jstr("zstd"));
  m.set("abi", jstr(abi));
  m.set("stratum", jstr(stratum));
  dnix::Json sigs;
  sigs.type = dnix::Json::Array;
  m.set("signatures", sigs);
  return store.put_manifest("paths", m);
}

}  // namespace

std::string pack(ChunkStore &store, const std::vector<std::string> &paths, const std::string &name, const std::string &version,
                 const std::string &store_dir, const std::string &abi, const std::string &stratum, const ChunkParams &params, PackStats *stats,
                 const dnix::Json *meta) {
  check_params(params);
  std::map<std::string, std::string> candidates;
  std::string sd = store_dir;
  while (!sd.empty() && sd.back() == '/') sd.pop_back();
  for (const auto &p : paths) {
    std::string base = base_name(p);
    if (dnix::is_store_name(base)) candidates[base.substr(0, 32)] = sd + "/" + base;
  }
  std::set<std::string> digests;
  for (const auto &p : paths) digests.insert(pack_path(store, p, store_dir, abi, stratum, candidates, params, stats));
  dnix::Json body;
  body.type = dnix::Json::Object;
  body.set("format", jstr(dnix::kFormat));
  body.set("kind", jstr("set"));
  body.set("name", jstr(name));
  body.set("version", jstr(version));
  dnix::Json ps;
  ps.type = dnix::Json::Array;
  for (const auto &d : digests) ps.a.push_back(jstr(d));
  body.set("paths", ps);
  dnix::Json sigs;
  sigs.type = dnix::Json::Array;
  body.set("signatures", sigs);
  if (meta) {
    for (const auto &kv : meta->o) {
      if (body.find(kv.first)) throw Fail("set manifest field " + kv.first + " is reserved");
      body.set(kv.first, kv.second);
    }
  }
  return store.put_manifest("sets", body);
}

TreeStat stat_tree(const std::string &path, const ChunkParams &params) {
  std::vector<size_t> sizes;
  auto t0 = std::chrono::steady_clock::now();
  Chunker c(params, [&](const std::string &raw) { sizes.push_back(raw.size()); });
  nar_stream(path, [&](const std::string &b) { c.feed(b); });
  c.finish();
  TreeStat r;
  r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  r.chunks = (long)sizes.size();
  for (size_t s : sizes) r.bytes += (long long)s;
  r.avg = r.bytes / std::max<long>(1, r.chunks);
  r.min = sizes.empty() ? 0 : (long long)*std::min_element(sizes.begin(), sizes.end());
  r.max = sizes.empty() ? 0 : (long long)*std::max_element(sizes.begin(), sizes.end());
  return r;
}

}  // namespace bt
