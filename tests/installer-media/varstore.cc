#include "tests/installer-media/varstore.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace varstore {
namespace {

// EFI_FIRMWARE_VOLUME_HEADER: ZeroVector[16] FileSystemGuid[16] FvLength(8) Signature "_FVH" Attributes(4) HeaderLength(2) Checksum(2) ...
// then VARIABLE_STORE_HEADER: Signature GUID[16] Size(4) Format(1) State(1) Reserved(6); then variables from FvHeader.HeaderLength + 28.
const char AUTH_VAR_GUID[16] = {'\x78', '\x2c', '\xf3', '\xaa', '\x7b', '\x94', '\x9a', '\x43', '\xa1', '\x80', '\x2e', '\x14', '\x4e', '\xc3', '\x77', '\x92'};
// AUTHENTICATED_VARIABLE_HEADER: StartId(2)=0x55AA State(1) Reserved(1) Attributes(4) MonotonicCount(8) TimeStamp(16) PubKeyIndex(4) NameSize(4) DataSize(4) VendorGuid(16)
constexpr size_t VAR_HEADER = 60;
constexpr uint8_t VAR_ADDED = 0x3f, VAR_IN_DELETED_TRANSITION = 0x3e;

uint32_t u32(const std::string &s, size_t o) { uint32_t v; memcpy(&v, s.data() + o, 4); return v; }
uint16_t u16(const std::string &s, size_t o) { uint16_t v; memcpy(&v, s.data() + o, 2); return v; }
void put32(std::string &s, size_t o, uint32_t v) { memcpy(&s[o], &v, 4); }

struct Layout { size_t first, end; };
Layout layout(const std::string &img) {
  if (img.size() < 100 || memcmp(img.data() + 40, "_FVH", 4) != 0) throw std::runtime_error("not an EDK II firmware volume");
  size_t hl = u16(img, 48);
  if (hl + 28 > img.size() || memcmp(img.data() + hl, AUTH_VAR_GUID, 16) != 0) throw std::runtime_error("no authenticated variable store");
  size_t size = u32(img, hl + 16);
  size_t end = hl + size;
  if (end > img.size()) end = img.size();
  return {hl + 28, end};
}

std::string utf16_to_ascii(const std::string &s) {
  std::string o;
  for (size_t i = 0; i + 1 < s.size(); i += 2) { if (!s[i] && !s[i + 1]) break; o += s[i]; }
  return o;
}
std::string ascii_to_utf16(const std::string &s) {
  std::string o;
  for (char c : s) { o += c; o += '\0'; }
  return o + std::string(2, '\0');
}
size_t align4(size_t n) { return (n + 3) & ~size_t(3); }

}  // namespace

std::string global_guid() {
  // 8be4df61-93ca-11d2-aa0d-00e098032b8c
  const unsigned char g[16] = {0x61, 0xdf, 0xe4, 0x8b, 0xca, 0x93, 0xd2, 0x11, 0xaa, 0x0d, 0x00, 0xe0, 0x98, 0x03, 0x2b, 0x8c};
  return std::string(reinterpret_cast<const char *>(g), 16);
}

std::map<std::string, Variable> parse(const std::string &img) {
  Layout l = layout(img);
  std::map<std::string, Variable> out;
  size_t p = l.first;
  while (p + VAR_HEADER <= l.end && u16(img, p) == 0x55AA) {
    uint8_t state = (uint8_t)img[p + 2];
    uint32_t attr = u32(img, p + 4), nsz = u32(img, p + 36), dsz = u32(img, p + 40);
    size_t body = p + VAR_HEADER;
    if (body + nsz + dsz > l.end) break;
    if (state == VAR_ADDED || state == VAR_IN_DELETED_TRANSITION) {
      Variable v;
      v.guid = img.substr(p + 44, 16);
      v.attributes = attr;
      v.data = img.substr(body + nsz, dsz);
      out[utf16_to_ascii(img.substr(body, nsz))] = v;
    }
    p = align4(body + nsz + dsz);
  }
  return out;
}

std::string build(const std::string &image, const std::map<std::string, Variable> &vars) {
  Layout l = layout(image);
  std::map<std::string, Variable> all = parse(image);
  for (auto &kv : vars) all[kv.first] = kv.second;
  std::string img = image;
  memset(&img[l.first], 0xff, l.end - l.first);   // an erased flash is all ones
  size_t p = l.first;
  for (auto &kv : all) {
    std::string name = ascii_to_utf16(kv.first);
    size_t need = align4(VAR_HEADER + name.size() + kv.second.data.size());
    if (p + need > l.end) throw std::runtime_error("the variable store is full");
    std::string rec(VAR_HEADER, '\0');
    rec[0] = '\xaa'; rec[1] = '\x55';
    rec[2] = (char)VAR_ADDED;
    rec[3] = 0;
    put32(rec, 4, kv.second.attributes);
    // MonotonicCount(8) TimeStamp(16) PubKeyIndex(4) stay zero
    put32(rec, 36, (uint32_t)name.size());
    put32(rec, 40, (uint32_t)kv.second.data.size());
    memcpy(&rec[44], kv.second.guid.data(), 16);
    memcpy(&img[p], rec.data(), rec.size());
    memcpy(&img[p + VAR_HEADER], name.data(), name.size());
    memcpy(&img[p + VAR_HEADER + name.size()], kv.second.data.data(), kv.second.data.size());
    p += need;
  }
  return img;
}

namespace {
std::string slurp(const std::string &f) {
  std::ifstream in(f, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + f);
  std::stringstream b;
  b << in.rdbuf();
  return b.str();
}
}  // namespace

std::map<std::string, Variable> read(const std::string &file) { return parse(slurp(file)); }

void write(const std::string &tmpl, const std::string &out, const std::map<std::string, Variable> &vars) {
  std::string img = build(slurp(tmpl), vars);
  std::ofstream o(out, std::ios::binary | std::ios::trunc);
  o.write(img.data(), (std::streamsize)img.size());
  if (!o) throw std::runtime_error("cannot write " + out);
}

}  // namespace varstore
