#include "dist.h"
#include "http.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <thread>
#include <zstd.h>

#include "ed25519.h"

namespace fs = std::filesystem;

namespace dnix {

namespace {
const char *kNix32 = "0123456789abcdfghijklmnpqrsvwxyz";

std::string errno_text() { return std::strerror(errno); }

std::string base_name(const std::string &p) {
  size_t e = p.find_last_not_of('/');
  if (e == std::string::npos) return "";
  size_t s = p.find_last_of('/', e);
  return p.substr(s == std::string::npos ? 0 : s + 1, e - (s == std::string::npos ? 0 : s + 1) + 1);
}
}  // namespace

bool is_digest(const std::string &s) {
  if (s.size() != 64) return false;
  for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

bool is_store_name(const std::string &s) {
  if (s.size() < 34 || s[32] != '-') return false;
  for (int i = 0; i < 32; i++) if (!strchr(kNix32, s[i])) return false;
  for (size_t i = 33; i < s.size(); i++) {
    char c = s[i];
    if (!(isalnum((unsigned char)c) || strchr("+._?=-", c)) || (unsigned char)c > 127) return false;
  }
  return true;
}

// ------------------------------------------------------------------ sources

Bytes DirSource::get(const std::string &rel, size_t limit) {
  std::string path = root_ + "/" + rel;
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    if (errno == ENOENT) throw NotFound(path + ": not found");
    throw Error(path + ": " + errno_text());
  }
  Bytes data;
  uint8_t buf[1 << 16];
  for (;;) {
    ssize_t n = read(fd, buf, sizeof buf);
    if (n < 0) { int e = errno; close(fd); errno = e; throw Error(path + ": " + errno_text()); }
    if (n == 0) break;
    data.insert(data.end(), buf, buf + n);
    if (data.size() > limit) { close(fd); throw Error("object larger than " + std::to_string(limit) + " bytes"); }
  }
  close(fd);
  return data;
}

Sources::Sources(const std::vector<std::string> &specs) {
  for (const auto &s : specs) {
    if (s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0) sources_.push_back(std::make_unique<HttpSource>(s));
    else sources_.push_back(std::make_unique<DirSource>(s));
  }
}

Bytes Sources::object(const std::string &rel, size_t limit, const std::function<void(const Bytes &)> &check) {
  return fetch(rel, limit, check);
}

Bytes Sources::fetch(const std::string &rel, size_t limit, const std::function<void(const Bytes &)> &check) {
  std::vector<std::string> reasons;
  for (auto &src : sources_) {
    {
      std::lock_guard<std::mutex> lk(mu_);
      if (strikes_[src->name()] >= 3) continue;
    }
    try {
      Bytes data = src->get(rel, limit);
      check(data);
      if (!reasons.empty()) {
        std::lock_guard<std::mutex> lk(mu_);
        failures.insert(failures.end(), reasons.begin(), reasons.end());
      }
      return data;
    } catch (const NotFound &e) {
      reasons.push_back(src->name() + ": " + e.what());
    } catch (const std::exception &e) {
      reasons.push_back(src->name() + ": " + e.what());
      std::lock_guard<std::mutex> lk(mu_);
      strikes_[src->name()]++;
    }
  }
  std::string all;
  for (auto &r : reasons) all += (all.empty() ? "" : "; ") + r;
  throw Error(rel + ": no source delivered a valid copy (" + (all.empty() ? "no sources" : all) + ")");
}

Json Sources::manifest(const std::string &kind, const std::string &digest) {
  if (!is_digest(digest)) throw Error("bad digest " + digest);
  Json out;
  std::string singular = kind.substr(0, kind.size() - 1);
  fetch(kind + "/" + digest + ".json", 64u << 20, [&](const Bytes &d) {
    out = parse_manifest(std::string(d.begin(), d.end()), digest, singular);
  });
  return out;
}

Bytes Sources::chunk(const std::string &digest, size_t size) {
  Bytes raw;
  fetch("chunks/" + digest.substr(0, 2) + "/" + digest + ".zst", size + (size >> 3) + 4096, [&](const Bytes &blob) {
    Bytes out(size + 1);
    size_t n = ZSTD_decompress(out.data(), out.size(), blob.data(), blob.size());
    if (ZSTD_isError(n)) throw Error(std::string("zstd: ") + ZSTD_getErrorName(n));
    if (n != size) throw Error("chunk digest or size mismatch");
    out.resize(n);
    if (hex(sha256(out.data(), out.size())) != digest) throw Error("chunk digest or size mismatch");
    raw = std::move(out);
  });
  return raw;
}

// ------------------------------------------------------------------ manifests

std::string canonical_without_signatures(const Json &m) {
  Json copy;
  copy.type = Json::Object;
  for (const auto &kv : m.o) if (kv.first != "signatures") copy.o.push_back(kv);
  return copy.canonical();
}

std::string manifest_digest(const Json &m) {
  std::string c = canonical_without_signatures(m);
  return hex(sha256(c.data(), c.size()));
}

Json parse_manifest(const std::string &data, const std::string &digest, const std::string &kind) {
  Json m;
  try {
    m = Json::parse(data);
  } catch (const Error &) {
    throw Error(kind + " manifest " + digest + ": not JSON");
  }
  const Json *f = m.find("format"), *k = m.find("kind");
  if (!m.is(Json::Object) || !f || !f->is(Json::String) || f->s != kFormat || !k || !k->is(Json::String) || k->s != kind)
    throw Error(kind + " manifest " + digest + ": wrong format or kind");
  if (manifest_digest(m) != digest) throw Error(kind + " manifest " + digest + ": digest mismatch");
  if (m.canonical() != data) throw Error(kind + " manifest " + digest + ": not canonical");
  return m;
}

std::string fingerprint(const std::string &store_path, const std::string &nar_hash, int64_t nar_size, std::vector<std::string> refs) {
  std::sort(refs.begin(), refs.end());
  std::string r;
  for (auto &x : refs) r += (r.empty() ? "" : ",") + x;
  return "1;" + store_path + ";" + nar_hash + ";" + std::to_string(nar_size) + ";" + r;
}

// ------------------------------------------------------------------ signature policy

Keys Keys::parse(const std::vector<std::string> &texts) {
  Keys k;
  for (const auto &t : texts) {
    size_t c = t.find(':');
    if (c == std::string::npos || c == 0) throw Error("a key is name:base64");
    std::string name = t.substr(0, c);
    Bytes raw;
    if (!base64_decode(t.substr(c + 1), &raw)) throw Error(name + ": not base64");
    if (raw.size() != 32) throw Error(name + ": an Ed25519 public key is 32 bytes, this is " + std::to_string(raw.size()));
    k.by_name[name] = raw;
  }
  return k;
}

bool Keys::any_valid(const Json &signatures, const std::string &message) const {
  if (!signatures.is(Json::Array)) return false;
  for (const auto &s : signatures.a) {
    if (!s.is(Json::String)) continue;
    size_t c = s.s.find(':');
    if (c == std::string::npos) continue;
    auto it = by_name.find(s.s.substr(0, c));
    if (it == by_name.end()) continue;
    Bytes sig;
    if (!base64_decode(s.s.substr(c + 1), &sig) || sig.size() != 64) continue;
    if (ed25519_verify(it->second.data(), reinterpret_cast<const uint8_t *>(message.data()), message.size(), sig.data())) return true;
  }
  return false;
}

std::string set_signature_status(const Json &set, const std::string &digest, const Keys &keys, bool allow_unsigned_dev) {
  const Json *sigs = set.find("signatures");
  if (sigs && keys.any_valid(*sigs, kSetMessage + digest)) return "verified";
  return allow_unsigned_dev ? "unsigned-dev" : "unverified";
}

void check_path_manifest(const Json &m, const Keys *keys) {
  for (const char *k : {"storePath", "narHash", "narSize", "references", "chunks", "codec"})
    if (!m.find(k)) throw Error(std::string("path manifest lacks '") + k + "'");
  if (!m.at("codec").is(Json::String) || m.at("codec").s != "zstd") throw Error("unsupported codec");
  const Json &sp = m.at("storePath");
  if (!sp.is(Json::String) || !is_store_name(base_name(sp.s))) throw Error("bad store path");
  int64_t sum = 0;
  if (!m.at("chunks").is(Json::Array)) throw Error(sp.s + ": chunks is not a list");
  for (const auto &c : m.at("chunks").a) {
    if (!c.is(Json::Array) || c.a.size() != 2 || !c.a[0].is(Json::String) || !is_digest(c.a[0].s) || !c.a[1].is(Json::Int) || c.a[1].i <= 0)
      throw Error(sp.s + ": malformed chunk entry");
    sum += c.a[1].i;
  }
  if (!m.at("narSize").is(Json::Int) || sum != m.at("narSize").i) throw Error(sp.s + ": chunk sizes do not add up to narSize");
  if (keys) {
    std::vector<std::string> refs;
    for (const auto &r : m.at("references").a) refs.push_back(r.s);
    std::string fp = fingerprint(sp.s, m.at("narHash").s, m.at("narSize").i, refs);
    const Json *sigs = m.find("signatures");
    if (!sigs || !keys->any_valid(*sigs, fp)) throw Error(sp.s + ": signature not accepted");
  }
}

// ------------------------------------------------------------------ NAR

void Stream::fill() {
  for (;;) {
    if (!next_(&buf_)) throw Error("truncated NAR");
    pos_ = 0;
    if (!buf_.empty()) return;
  }
}

void Stream::take(size_t n, uint8_t *out) {
  while (n) {
    if (pos_ >= buf_.size()) fill();
    size_t k = std::min(n, buf_.size() - pos_);
    if (out) memcpy(out, buf_.data() + pos_, k), out += k;
    pos_ += k;
    n -= k;
  }
}

bool Stream::at_end() {
  while (pos_ >= buf_.size()) {
    if (!next_(&buf_)) return true;
    pos_ = 0;
  }
  return false;
}

uint64_t Stream::u64() {
  uint8_t b[8];
  take(8, b);
  uint64_t v = 0;
  for (int i = 7; i >= 0; i--) v = v << 8 | b[i];
  return v;
}

void Stream::padding(size_t n) {
  uint8_t pad[8];
  size_t k = (8 - n % 8) % 8;
  take(k, pad);
  for (size_t i = 0; i < k; i++) if (pad[i]) throw Error("NAR padding is not zero");
}

std::string Stream::string(size_t limit) {
  uint64_t n = u64();
  if (n > limit) throw Error("NAR string of " + std::to_string(n) + " bytes");
  std::string s(n, '\0');
  take(n, reinterpret_cast<uint8_t *>(&s[0]));
  padding(n);
  return s;
}

void Stream::expect(const std::string &w) {
  std::string got = string();
  if (got != w) throw Error("NAR: expected '" + w + "', got '" + got.substr(0, 40) + "'");
}

void Stream::spool(uint64_t n, int fd) {
  while (n) {
    if (pos_ >= buf_.size()) fill();
    size_t k = (size_t)std::min<uint64_t>(n, buf_.size() - pos_);
    if (fd >= 0) {
      size_t off = 0;
      while (off < k) {
        ssize_t w = write(fd, buf_.data() + pos_ + off, k - off);
        if (w < 0) { if (errno == EINTR) continue; throw Error(std::string("write: ") + errno_text()); }
        off += (size_t)w;
      }
    }
    pos_ += k;
    n -= k;
  }
}

namespace {

void restore_node(Stream &s, const std::string &dest, std::vector<std::string> *dirs) {
  s.expect("(");
  s.expect("type");
  std::string kind = s.string();
  if (kind == "symlink") {
    s.expect("target");
    std::string target = s.string(4096);
    if (!dest.empty() && symlink(target.c_str(), dest.c_str()) != 0) throw Error(dest + ": " + errno_text());
  } else if (kind == "regular") {
    std::string word = s.string();
    bool exec = false;
    if (word == "executable") {
      s.expect("");
      exec = true;
      word = s.string();
    }
    if (word != "contents") throw Error("NAR: expected contents");
    uint64_t size = s.u64();
    int fd = -1;
    if (!dest.empty()) {
      fd = open(dest.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
      if (fd < 0) throw Error(dest + ": " + errno_text());
    }
    try {
      s.spool(size, fd);
    } catch (...) {
      if (fd >= 0) close(fd);
      throw;
    }
    if (fd >= 0) {
      if (fchmod(fd, exec ? 0555 : 0444) != 0 || close(fd) != 0) throw Error(dest + ": " + errno_text());
    }
    s.padding(size);
  } else if (kind == "directory") {
    if (!dest.empty()) {
      if (mkdir(dest.c_str(), 0755) != 0) throw Error(dest + ": " + errno_text());
      dirs->push_back(dest);
    }
    std::string previous;
    bool have_previous = false;
    for (;;) {
      std::string word = s.string();
      if (word == ")") return;
      if (word != "entry") throw Error("NAR: expected entry");
      s.expect("(");
      s.expect("name");
      std::string name = s.string(255);
      if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos || name.find('\0') != std::string::npos)
        throw Error("NAR: unsafe name");
      if (have_previous && name <= previous) throw Error("NAR: entries not strictly sorted");
      previous = name;
      have_previous = true;
      s.expect("node");
      restore_node(s, dest.empty() ? "" : dest + "/" + name, dirs);
      s.expect(")");
    }
  } else {
    throw Error("NAR: unknown node type " + kind.substr(0, 20));
  }
  s.expect(")");
}

}  // namespace

void restore_nar(Stream &s, const std::string &dest) {
  s.expect("nix-archive-1");
  std::vector<std::string> dirs;
  restore_node(s, dest, &dirs);
  if (!s.at_end()) throw Error("data after the end of the NAR");
  for (auto it = dirs.rbegin(); it != dirs.rend(); ++it)
    if (chmod(it->c_str(), 0555) != 0) throw Error(*it + ": " + errno_text());
}

void force_remove(const std::string &path) {
  std::error_code ec;
  if (!fs::is_symlink(path, ec) && fs::is_directory(path, ec)) {
    fs::permissions(path, fs::perms::owner_all, fs::perm_options::add, ec);
    for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
      if (it->is_directory(ec) && !it->is_symlink(ec)) fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ec);
    }
  }
  fs::remove_all(path, ec);
}

// ------------------------------------------------------------------ unpack

UnpackResult unpack(const std::string &set_digest, Sources &sources, const std::string &target, const Keys *keys,
                    const std::function<void(const std::string &)> &log) {
  Json set = sources.manifest("sets", set_digest);
  UnpackResult res;
  res.set_name = set.at("name").s;
  const auto &path_list = set.at("paths").a;
  if (path_list.empty()) return res;

  if (!target.empty()) {
    std::error_code ec;
    fs::create_directories(target, ec);
  }

  struct Slot {
    bool skipped = false;
    long chunks = 0;
    int64_t bytes = 0;
    std::string log_line;
    std::string error;
  };
  std::vector<Slot> slots(path_list.size());

  auto do_one = [&](size_t slot_idx) {
    Slot &sl = slots[slot_idx];
    Json m = sources.manifest("paths", path_list[slot_idx].s);
    check_path_manifest(m, keys);
    std::string base = base_name(m.at("storePath").s);
    std::string final_path = target.empty() ? "" : target + "/" + base;
    struct stat st;
    if (!final_path.empty() && lstat(final_path.c_str(), &st) == 0) {
      sl.skipped = true;
      sl.log_line = "skip   " + base + " (present)";
      return;
    }
    std::string tmp;
    if (!target.empty()) {
      tmp = target + "/.dist-" + std::to_string(getpid()) + "-" + std::to_string(slot_idx) + "-" + base;
    }
    long chunks = 0;
    Sha256 nar;
    int64_t size = 0;
    size_t idx = 0;
    const auto &list = m.at("chunks").a;
    Stream stream([&](Bytes *out) {
      if (idx >= list.size()) return false;
      Bytes raw = sources.chunk(list[idx].a[0].s, (size_t)list[idx].a[1].i);
      idx++;
      chunks++;
      nar.update(raw.data(), raw.size());
      size += (int64_t)raw.size();
      *out = std::move(raw);
      return true;
    });
    try {
      restore_nar(stream, tmp);
      auto digest = nar.finish();
      if (size != m.at("narSize").i || "sha256:" + nix32(digest.data(), digest.size()) != m.at("narHash").s)
        throw Error(m.at("storePath").s + ": narHash or narSize mismatch after reassembly");
      if (!tmp.empty() && rename(tmp.c_str(), final_path.c_str()) != 0) throw Error(final_path + ": " + errno_text());
    } catch (...) {
      if (!tmp.empty()) force_remove(tmp);
      throw;
    }
    sl.chunks = chunks;
    sl.bytes = m.at("narSize").i;
    sl.log_line = std::string(target.empty() ? "verify " : "unpack ") + base + " (" + std::to_string(chunks) + " chunks)";
  };

  unsigned hw = std::thread::hardware_concurrency();
  size_t nworkers = std::min<size_t>(path_list.size(), std::min<unsigned>(8u, std::max(2u, hw)));
  if (path_list.size() <= 1 || nworkers <= 1) {
    for (size_t i = 0; i < path_list.size(); i++) do_one(i);
  } else {
    std::atomic<size_t> next{0};
    std::atomic<bool> failed{false};
    std::vector<std::thread> workers;
    workers.reserve(nworkers);
    for (size_t w = 0; w < nworkers; w++) {
      workers.emplace_back([&]() {
        for (;;) {
          if (failed.load(std::memory_order_relaxed)) break;
          size_t i = next.fetch_add(1, std::memory_order_relaxed);
          if (i >= path_list.size()) break;
          try {
            do_one(i);
          } catch (const std::exception &e) {
            slots[i].error = e.what();
            failed.store(true, std::memory_order_relaxed);
            break;
          }
        }
      });
    }
    for (auto &th : workers) th.join();
    for (const auto &sl : slots) {
      if (!sl.error.empty()) throw Error(sl.error);
    }
  }

  for (const auto &sl : slots) {
    if (sl.skipped) {
      res.skipped++;
    } else {
      res.paths++;
      res.chunks += sl.chunks;
      res.bytes += sl.bytes;
    }
    if (log && !sl.log_line.empty()) log(sl.log_line);
  }
  return res;
}

}  // namespace dnix
