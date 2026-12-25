#include "tar.h"

#include <cerrno>
#include <cstring>
#include <utility>
#include <vector>

#include "util.h"

namespace bt {
namespace {

constexpr size_t kBlock = 512, kRecord = 10240;

// stn(s, n, "ascii", "replace"): every non-ASCII character becomes one '?', then truncated and NUL padded
std::string field(const std::string &s, size_t n) {
  std::string e;
  for (unsigned char c : s) {
    if (c < 0x80) e += (char)c;
    else if ((c & 0xc0) != 0x80) e += '?';
  }
  std::string r = e.substr(0, n);
  r.resize(n, '\0');
  return r;
}

std::string num(unsigned long long v, size_t digits) {   // itn for ustar: digits-1 octal digits and a NUL
  char buf[40];
  snprintf(buf, sizeof buf, "%0*llo", (int)(digits - 1), v);
  return std::string(buf) + '\0';
}

// _create_header(info, USTAR_FORMAT): one 512 byte header
std::string header(const std::string &name, unsigned mode, unsigned long long size, char type, const std::string &linkname) {
  std::string h;
  h += field(name, 100);
  h += num(mode & 07777, 8);
  h += num(0, 8);   // uid
  h += num(0, 8);   // gid
  h += num(size, 12);
  h += num(0, 12);  // mtime
  h += "        ";  // checksum
  h += type;
  h += field(linkname, 100);
  h += std::string("ustar\0" "00", 8);   // POSIX_MAGIC
  h += field("", 32);
  h += field("", 32);
  h += std::string(8, '\0');   // devmajor: Python leaves both empty for what is not a device
  h += std::string(8, '\0');   // devminor
  h += field("", 155);
  h.resize(kBlock, '\0');
  unsigned chk = 0;
  for (unsigned char c : h) chk += c;
  char cs[16];
  snprintf(cs, sizeof cs, "%06o", chk);
  std::string c6 = std::string(cs) + '\0';
  h.replace(148, 7, c6);
  return h;
}

bool ascii(const std::string &s) {
  for (unsigned char c : s) if (c > 127) return false;
  return true;
}

std::string pax_records(const std::vector<std::pair<std::string, std::string>> &h) {
  std::string out;
  for (const auto &kv : h) {
    size_t l = kv.first.size() + kv.second.size() + 3;
    size_t n = 0, p = 0;
    for (;;) {
      n = l + std::to_string(p).size();
      if (n == p) break;
      p = n;
    }
    out += std::to_string(p) + " " + kv.first + "=" + kv.second + "\n";
  }
  return out;
}

}  // namespace

TarWriter::TarWriter(const std::string &path) : path_(path) {
  f_ = fopen(path.c_str(), "wb");
  if (!f_) throw Fail(path + ": " + strerror(errno));
}

TarWriter::~TarWriter() {
  if (f_) fclose(f_);
}

void TarWriter::put(const std::string &bytes) {
  if (!bytes.empty() && fwrite(bytes.data(), 1, bytes.size(), f_) != bytes.size()) throw Fail(path_ + ": write failed");
  offset_ += bytes.size();
}

void TarWriter::entry(const std::string &name, unsigned mode, char type, const std::string &linkname, unsigned long long size) {
  std::vector<std::pair<std::string, std::string>> pax;
  auto text = [&](const std::string &v, const char *hname, size_t len) {
    if (!ascii(v) || v.size() > len) pax.emplace_back(hname, v);
  };
  text(name, "path", 100);
  text(linkname, "linkpath", 100);
  unsigned long long hsize = size;
  if (size >= (1ULL << 33)) {   // 8 ** 11
    pax.emplace_back("size", std::to_string(size));
    hsize = 0;
  }
  if (!pax.empty()) {
    std::string rec = pax_records(pax);
    std::string h = header("././@PaxHeader", 0, rec.size(), 'x', "");
    put(h);
    std::string payload = rec;
    payload.resize((rec.size() + kBlock - 1) / kBlock * kBlock, '\0');
    put(payload);
  }
  put(header(name, mode, hsize, type, linkname));
}

void TarWriter::add_file(const std::string &name, unsigned mode, const std::string &data) {
  entry(name, mode, '0', "", data.size());
  put(data);
  size_t rem = data.size() % kBlock;
  if (rem) put(std::string(kBlock - rem, '\0'));
}

void TarWriter::add_symlink(const std::string &name, const std::string &target) {
  entry(name, 0777, '2', target, 0);
}

void TarWriter::close() {
  if (!f_) return;
  put(std::string(kBlock * 2, '\0'));
  size_t rem = offset_ % kRecord;
  if (rem) put(std::string(kRecord - rem, '\0'));
  if (fclose(f_) != 0) { f_ = nullptr; throw Fail(path_ + ": close failed"); }
  f_ = nullptr;
}

}  // namespace bt
