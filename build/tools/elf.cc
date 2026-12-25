#include "elf.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace bt {
namespace {

struct Rd {
  const std::string &d;
  bool le;
  uint64_t u(size_t off, int n) const {
    uint64_t v = 0;
    for (int i = 0; i < n; i++) {
      uint64_t b = (unsigned char)d[off + (size_t)(le ? i : n - 1 - i)];
      v |= b << (8 * i);
    }
    return v;
  }
};

}  // namespace

Dyn64 parse_elf64_dynamic(const std::string &data) {
  Dyn64 none;
  if (data.size() < 64 || memcmp(data.data(), "\x7f" "ELF", 4) != 0) return none;
  unsigned char cls = data[4], enc = data[5];
  if (cls != 2) return none;
  if (enc != 1 && enc != 2) return none;
  Rd r{data, enc == 1};
  uint64_t phoff = r.u(32, 8);
  uint64_t phentsize = r.u(54, 2), phnum = r.u(56, 2);
  if (phoff == 0 || phnum == 0 || phentsize < 56) return none;

  struct Load { uint64_t vaddr, off, filesz; };
  std::vector<Load> loads;
  bool have_dyn = false;
  uint64_t dyn_off = 0, dyn_sz = 0;
  for (uint64_t idx = 0; idx < phnum; idx++) {
    uint64_t off = phoff + idx * phentsize;
    if (off + 56 > data.size()) break;
    uint64_t p_type = r.u(off, 4), p_offset = r.u(off + 8, 8), p_vaddr = r.u(off + 16, 8), p_filesz = r.u(off + 32, 8);
    if (p_type == 1 && p_filesz > 0) loads.push_back({p_vaddr, p_offset, p_filesz});
    else if (p_type == 2 && p_filesz > 0) { have_dyn = true; dyn_off = p_offset; dyn_sz = p_filesz; }
  }
  if (!have_dyn) return none;

  std::vector<uint64_t> needed_idx, soname_idx, runpath_idx;
  bool have_strtab = false, have_strsz = false;
  uint64_t strtab_vaddr = 0, strtab_size = 0;
  uint64_t pos = dyn_off, end = std::min<uint64_t>(data.size(), dyn_off + dyn_sz);
  while (pos + 16 <= end) {
    int64_t tag = (int64_t)r.u(pos, 8);
    uint64_t val = r.u(pos + 8, 8);
    pos += 16;
    if (tag == 0) break;
    if (tag == 1) needed_idx.push_back(val);
    else if (tag == 14) soname_idx.push_back(val);
    else if (tag == 15 || tag == 29) runpath_idx.push_back(val);
    else if (tag == 5) { strtab_vaddr = val; have_strtab = true; }
    else if (tag == 10) { strtab_size = val; have_strsz = true; }
  }
  if (!have_strtab) return none;

  bool found = false;
  uint64_t strtab_off = 0;
  for (const auto &l : loads) {
    if (l.vaddr <= strtab_vaddr && strtab_vaddr < l.vaddr + l.filesz) { strtab_off = l.off + (strtab_vaddr - l.vaddr); found = true; break; }
  }
  if (!found) {
    if (strtab_vaddr < data.size()) strtab_off = strtab_vaddr;
    else return none;
  }
  uint64_t strtab_end = have_strsz ? std::min<uint64_t>(data.size(), strtab_off + strtab_size) : data.size();
  std::string strtab = strtab_off <= strtab_end ? data.substr(strtab_off, strtab_end - strtab_off) : std::string();

  auto cstr = [&](uint64_t offset) -> std::string {
    if (offset >= strtab.size()) return "";
    size_t nul = strtab.find('\0', offset);
    return nul == std::string::npos ? strtab.substr(offset) : strtab.substr(offset, nul - offset);
  };
  Dyn64 out;
  for (auto i : needed_idx) { std::string s = cstr(i); if (!s.empty()) out.needed.push_back(s); }
  for (auto i : soname_idx) { std::string s = cstr(i); if (!s.empty()) out.sonames.push_back(s); }
  for (auto i : runpath_idx) {
    std::string v = cstr(i);
    size_t b = 0;
    while (b <= v.size()) {
      size_t e = v.find(':', b);
      std::string part = v.substr(b, e == std::string::npos ? std::string::npos : e - b);
      if (!part.empty()) out.runpaths.push_back(part);
      if (e == std::string::npos) break;
      b = e + 1;
    }
  }
  return out;
}

bool parse_elf_port(const std::string &data, DynPort *out) {
  if (data.size() < 64 || memcmp(data.data(), "\x7f" "ELF", 4) != 0) return false;
  unsigned char cls = data[4], enc = data[5];
  Rd r{data, enc == 1};
  out->needed.clear();
  out->has_soname = false;
  try {
    // nixport.py: any malformed header (struct.error, ValueError) gives ([], None): ELF, nothing recorded
    uint64_t phoff, phentsize, phnum;
    auto need = [&](uint64_t off, uint64_t n) { if (off + n > data.size()) throw 1; };
    if (cls == 2) { need(32, 8); phoff = r.u(32, 8); need(54, 4); phentsize = r.u(54, 2); phnum = r.u(56, 2); }
    else { need(28, 4); phoff = r.u(28, 4); need(42, 4); phentsize = r.u(42, 2); phnum = r.u(44, 2); }
    struct Load { uint64_t vaddr, off, filesz; };
    std::vector<Load> loads;
    bool have_dyn = false;
    uint64_t dyn_off = 0, dyn_sz = 0;
    for (uint64_t i = 0; i < phnum; i++) {
      uint64_t o = phoff + i * phentsize;
      uint64_t ptype, off, vaddr, filesz;
      if (cls == 2) { need(o, 56); ptype = r.u(o, 4); off = r.u(o + 8, 8); vaddr = r.u(o + 16, 8); filesz = r.u(o + 32, 8); }
      else { need(o, 32); ptype = r.u(o, 4); off = r.u(o + 4, 4); vaddr = r.u(o + 8, 4); filesz = r.u(o + 16, 4); }
      if (ptype == 1) loads.push_back({vaddr, off, filesz});
      else if (ptype == 2) { have_dyn = true; dyn_off = off; dyn_sz = filesz; }
    }
    if (!have_dyn) return true;
    struct Ent { int64_t tag; uint64_t val; };
    std::vector<Ent> ents;
    uint64_t step = cls == 2 ? 16 : 8;
    for (uint64_t o = dyn_off; o < dyn_off + dyn_sz; o += step) {
      need(o, step);
      int64_t tag; uint64_t val;
      if (cls == 2) { tag = (int64_t)r.u(o, 8); val = r.u(o + 8, 8); }
      else { tag = (int32_t)(uint32_t)r.u(o, 4); val = r.u(o + 4, 4); }
      if (tag == 0) break;
      ents.push_back({tag, val});
    }
    bool have_str = false;
    uint64_t strtab = 0;
    for (const auto &e : ents) if (e.tag == 5) { strtab = e.val; have_str = true; break; }
    if (!have_str) return true;
    bool found = false;
    uint64_t so = 0;
    for (const auto &l : loads) {
      if (l.vaddr <= strtab && strtab < l.vaddr + std::max<uint64_t>(l.filesz, 1)) { so = l.off + strtab - l.vaddr; found = true; break; }
    }
    if (!found) return true;
    auto s = [&](uint64_t v) -> std::string {
      uint64_t a = so + v;
      if (a >= data.size()) throw 1;
      size_t nul = data.find('\0', a);
      if (nul == std::string::npos) throw 1;
      return data.substr(a, nul - a);
    };
    for (const auto &e : ents) if (e.tag == 1) out->needed.push_back(s(e.val));
    for (const auto &e : ents) if (e.tag == 14) { out->soname = s(e.val); out->has_soname = true; break; }
  } catch (int) {
    out->needed.clear();
    out->has_soname = false;
  }
  return true;
}

}  // namespace bt
