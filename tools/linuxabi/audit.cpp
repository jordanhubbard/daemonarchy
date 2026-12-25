// SPDX-License-Identifier: BSD-2-Clause
#include "tools/linuxabi/audit.hpp"

#include <cstring>
#include <fstream>
#include <functional>
#include <sstream>
#include <stdexcept>

namespace linuxabi {
namespace {

const std::set<std::string> kPriorities = {"P0", "P1", "P2", "DEFERRED"};
const std::set<std::string> kStates = {"implemented", "partial", "stub", "dummy", "unimpl", "missing"};

// Well-known Linux libc / runtime wrapper symbol names that map directly to matrix syscalls.
const std::map<std::string, std::string> kSymbolToSyscall = {
    {"unshare", "unshare"}, {"setns", "setns"}, {"pivot_root", "pivot_root"}, {"openat2", "openat2"},
    {"clone3", "clone3"}, {"seccomp", "seccomp"}, {"capget", "capget"}, {"capset", "capset"},
    {"pidfd_open", "pidfd_open"}, {"pidfd_send_signal", "pidfd_send_signal"}, {"pidfd_getfd", "pidfd_getfd"},
    {"fsopen", "fsopen"}, {"fsconfig", "fsconfig"}, {"fsmount", "fsmount"}, {"open_tree", "open_tree"},
    {"move_mount", "move_mount"}, {"mount_setattr", "mount_setattr"}, {"signalfd", "signalfd4"},
    {"signalfd4", "signalfd4"}, {"preadv2", "preadv2"}, {"pwritev2", "pwritev2"}, {"execveat", "execveat"},
    {"futex_waitv", "futex_waitv"}, {"fchmodat2", "fchmodat2"}, {"process_vm_readv", "process_vm_readv"},
    {"process_vm_writev", "process_vm_writev"}, {"io_uring_setup", "io_uring_setup"},
    {"io_uring_enter", "io_uring_enter"}, {"io_uring_register", "io_uring_register"},
    {"landlock_create_ruleset", "landlock_create_ruleset"}, {"landlock_add_rule", "landlock_add_rule"},
    {"landlock_restrict_self", "landlock_restrict_self"}, {"bpf", "bpf"}, {"userfaultfd", "userfaultfd"},
    {"umount2", "umount2"}, {"mseal", "mseal"}, {"statmount", "statmount"}, {"listmount", "listmount"},
};

bool is_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_word(char c) { return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

std::string strip(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && is_ws(s[b])) ++b;
  while (e > b && is_ws(s[e - 1])) --e;
  return s.substr(b, e - b);
}

std::vector<std::string> split_ws(const std::string& s) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && is_ws(s[i])) ++i;
    size_t b = i;
    while (i < s.size() && !is_ws(s[i])) ++i;
    if (i > b) out.push_back(s.substr(b, i - b));
  }
  return out;
}

std::vector<std::string> split_lines(const std::string& s) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == '\n') { out.push_back(cur); cur.clear(); } else cur += c;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

bool starts_with(const std::string& s, const char* p) { return s.compare(0, strlen(p), p) == 0; }

long long to_int(const std::string& s) {
  try {
    size_t n = 0;
    long long v = std::stoll(s, &n, 10);
    if (n != s.size()) throw std::invalid_argument("x");
    return v;
  } catch (const std::exception&) {
    throw std::runtime_error("invalid literal for int(): '" + s + "'");
  }
}

uint64_t rd(const std::string& d, size_t off, int n, bool le) {
  uint64_t v = 0;
  for (int i = 0; i < n; i++) {
    uint64_t b = static_cast<unsigned char>(d[off + (le ? i : n - 1 - i)]);
    v |= b << (8 * i);
  }
  return v;
}

// Python repr() of a JSON value, as used in the matrix error messages.
std::string py_repr(const Json& v) {
  switch (v.type()) {
    case Json::Null: return "None";
    case Json::Bool: return v.as_bool() ? "True" : "False";
    case Json::Int: return std::to_string(v.as_int());
    case Json::String: {
      const std::string& s = v.as_string();
      char q = (s.find('\'') != std::string::npos && s.find('"') == std::string::npos) ? '"' : '\'';
      std::string o(1, q);
      for (char c : s) {
        if (c == q || c == '\\') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\t') o += "\\t";
        else if (c == '\r') o += "\\r";
        else o += c;
      }
      return o + q;
    }
    default: return v.dump();
  }
}

bool truthy(const Json& v) {
  switch (v.type()) {
    case Json::Null: return false;
    case Json::Bool: return v.as_bool();
    case Json::Int: return v.as_int() != 0;
    case Json::Double: return v.as_double() != 0;
    case Json::String: return !v.as_string().empty();
    case Json::Array: return !v.arr().empty();
    case Json::Object: return !v.obj().empty();
  }
  return false;
}

std::string json_str(const std::string& s) {
  std::string o = "\"";
  size_t i = 0;
  auto u = [&](unsigned cp) {
    char b[16];
    if (cp >= 0x10000) {
      cp -= 0x10000;
      snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF));
    } else snprintf(b, sizeof b, "\\u%04x", cp);
    o += b;
  };
  while (i < s.size()) {
    unsigned char c = s[i];
    if (c < 0x80) {
      i++;
      if (c == '"') o += "\\\"";
      else if (c == '\\') o += "\\\\";
      else if (c == '\n') o += "\\n";
      else if (c == '\r') o += "\\r";
      else if (c == '\t') o += "\\t";
      else if (c == '\b') o += "\\b";
      else if (c == '\f') o += "\\f";
      else if (c < 0x20 || c == 0x7f) u(c);
      else o += static_cast<char>(c);
      continue;
    }
    int n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 0;
    bool ok = n && i + n <= s.size();
    unsigned cp = 0;
    if (ok) {
      cp = c & (0xFF >> (n + 1));
      for (int k = 1; k < n; k++) {
        unsigned char cc = s[i + k];
        if ((cc & 0xC0) != 0x80) { ok = false; break; }
        cp = (cp << 6) | (cc & 0x3F);
      }
    }
    if (ok) { u(cp); i += n; } else { u(0xFFFD); i++; }
  }
  return o + "\"";
}

void dump_to(const Json& v, int indent, int level, std::string* o) {
  auto nl = [&](int lv) {
    if (indent >= 0) { *o += '\n'; o->append(static_cast<size_t>(indent * lv), ' '); }
  };
  switch (v.type()) {
    case Json::Null: *o += "null"; break;
    case Json::Bool: *o += v.as_bool() ? "true" : "false"; break;
    case Json::Int: *o += std::to_string(v.as_int()); break;
    case Json::Double: *o += v.dump(); break;
    case Json::String: *o += json_str(v.as_string()); break;
    case Json::Array: {
      if (v.arr().empty()) { *o += "[]"; break; }
      *o += '[';
      bool first = true;
      for (const Json& e : v.arr()) {
        if (!first) *o += indent >= 0 ? "," : ", ";
        first = false;
        nl(level + 1);
        dump_to(e, indent, level + 1, o);
      }
      nl(level);
      *o += ']';
      break;
    }
    case Json::Object: {
      if (v.obj().empty()) { *o += "{}"; break; }
      *o += '{';
      bool first = true;
      for (const auto& kv : v.obj()) {
        if (!first) *o += indent >= 0 ? "," : ", ";
        first = false;
        nl(level + 1);
        *o += json_str(kv.first);
        *o += ": ";
        dump_to(kv.second, indent, level + 1, o);
      }
      nl(level);
      *o += '}';
      break;
    }
  }
}

// Prefix match (Python re.match without an end anchor) of the pattern built by match_virtual_path.
bool match_from(const std::string& pat, size_t pi, const std::string& ref, size_t ri) {
  if (pi == pat.size()) return true;
  if (pat.compare(pi, 5, "<pid>") == 0) {
    for (const char* lit : {"self", "thread-self"}) {
      size_t n = strlen(lit);
      if (ref.compare(ri, n, lit) == 0 && match_from(pat, pi + 5, ref, ri + n)) return true;
    }
    if (ri + 1 < ref.size() + 0 && ref[ri] == '%' && std::strchr("dius", ref[ri + 1]) && match_from(pat, pi + 5, ref, ri + 2)) return true;
    size_t e = ri;
    while (e < ref.size() && is_digit(ref[e])) ++e;
    for (size_t k = e; k > ri; --k) if (match_from(pat, pi + 5, ref, k)) return true;
    return false;
  }
  if (pat.compare(pi, 5, "<tid>") == 0) {
    if (ri + 1 < ref.size() && ref[ri] == '%' && std::strchr("dius", ref[ri + 1]) && match_from(pat, pi + 5, ref, ri + 2)) return true;
    size_t e = ri;
    while (e < ref.size() && is_digit(ref[e])) ++e;
    for (size_t k = e; k > ri; --k) if (match_from(pat, pi + 5, ref, k)) return true;
    return false;
  }
  if (pat[pi] == '*') {
    size_t e = ri;
    while (e < ref.size() && ref[e] != '/') ++e;
    for (size_t k = e; k > ri; --k) if (match_from(pat, pi + 1, ref, k)) return true;
    return false;
  }
  if (ri < ref.size() && ref[ri] == pat[pi]) return match_from(pat, pi + 1, ref, ri + 1);
  return false;
}

std::string get_str(const Json& j, const char* k) { return j.get(k).is_string() ? j.get(k).as_string() : std::string(); }

}  // namespace

std::string dump_json(const Json& v, int indent) {
  std::string o;
  dump_to(v, indent, 0, &o);
  return o;
}

std::map<long long, std::string> parse_linux_x86_tbl(const std::string& text) {
  std::map<long long, std::string> out;
  for (const std::string& raw : split_lines(text)) {
    std::string line = strip(raw);
    if (line.empty() || line[0] == '#') continue;
    auto parts = split_ws(line);
    if (parts.size() >= 3 && (parts[1] == "common" || parts[1] == "64")) out[to_int(parts[0])] = parts[2];
  }
  return out;
}

std::map<long long, std::string> parse_linux_arm64_unistd(const std::string& text) {
  std::map<long long, std::string> out;
  std::vector<int> skip;  // -1 neutral guard, 1 skip block, 0 keep block
  for (const std::string& raw : split_lines(text)) {
    std::string line = strip(raw);
    if (starts_with(line, "#if")) {
      if (line.find("__BITS_PER_LONG == 32") != std::string::npos) skip.push_back(1);
      else if (line.find("__BITS_PER_LONG == 64") != std::string::npos) skip.push_back(0);
      else skip.push_back(-1);
      continue;
    }
    if (starts_with(line, "#else") && !skip.empty()) {
      if (skip.back() != -1) skip.back() = !skip.back();
      continue;
    }
    if (starts_with(line, "#endif") && !skip.empty()) { skip.pop_back(); continue; }
    bool skipping = false;
    for (int s : skip) if (s == 1) skipping = true;
    if (skipping) continue;
    // ^#define\s+__NR(?:3264)?_(\w+)\s+(\d+)
    if (!starts_with(line, "#define")) continue;
    size_t p = 7;
    if (p >= line.size() || !is_ws(line[p])) continue;
    while (p < line.size() && is_ws(line[p])) ++p;
    if (line.compare(p, 4, "__NR") != 0) continue;
    p += 4;
    if (line.compare(p, 5, "3264_") == 0) p += 5;
    else if (p < line.size() && line[p] == '_') p += 1;
    else continue;
    size_t b = p;
    while (p < line.size() && is_word(line[p])) ++p;
    if (p == b) continue;
    std::string name = line.substr(b, p - b);
    size_t q = p;
    while (q < line.size() && is_ws(line[q])) ++q;
    if (q == p) continue;
    size_t d = q;
    while (d < line.size() && is_digit(line[d])) ++d;
    if (d == q) continue;
    long long num = std::stoll(line.substr(q, d - q));
    if (name == "syscalls" || name == "arch_specific_syscall") continue;
    if (name.size() >= 7 && name.compare(name.size() - 7, 7, "_time64") == 0) continue;
    out[num] = name;
  }
  return out;
}

std::set<std::string> parse_dummies(const std::vector<std::string>& texts) {
  std::set<std::string> out;
  for (const std::string& t : texts) {
    size_t pos = 0;
    while ((pos = t.find("DUMMY(", pos)) != std::string::npos) {
      size_t p = pos + 6;
      while (p < t.size() && is_ws(t[p])) ++p;
      size_t b = p;
      while (p < t.size() && is_word(t[p])) ++p;
      size_t e = p;
      while (p < t.size() && is_ws(t[p])) ++p;
      if (e > b && p < t.size() && t[p] == ')') { out.insert(t.substr(b, e - b)); pos = p + 1; }
      else pos += 1;
    }
  }
  return out;
}

FreebsdTable parse_freebsd_master(const std::string& text, const std::set<std::string>& dummies) {
  // (?m)^(\d+)\s+\S+\s+(STD|NOPROTO|UNIMPL|OBSOL|COMPAT\w*)\s*(?:\{([^}]*)\}|([^\n]*)), applied as re.findall.
  FreebsdTable out;
  const size_t n = text.size();
  size_t pos = 0;
  while (pos <= n) {
    if (!(pos == 0 || text[pos - 1] == '\n') || pos >= n || !is_digit(text[pos])) { ++pos; continue; }
    size_t p = pos;
    while (p < n && is_digit(text[p])) ++p;
    size_t numend = p;
    size_t w = p;
    while (w < n && is_ws(text[w])) ++w;
    if (w == p) { ++pos; continue; }
    p = w;
    while (p < n && !is_ws(text[p])) ++p;
    if (p == w) { ++pos; continue; }
    w = p;
    while (w < n && is_ws(text[w])) ++w;
    if (w == p) { ++pos; continue; }
    p = w;
    std::string kind;
    if (text.compare(p, 3, "STD") == 0) kind = "STD";
    else if (text.compare(p, 7, "NOPROTO") == 0) kind = "NOPROTO";
    else if (text.compare(p, 6, "UNIMPL") == 0) kind = "UNIMPL";
    else if (text.compare(p, 5, "OBSOL") == 0) kind = "OBSOL";
    else if (text.compare(p, 6, "COMPAT") == 0) {
      size_t e = p + 6;
      while (e < n && is_word(text[e])) ++e;
      kind = text.substr(p, e - p);
    } else { ++pos; continue; }
    p += kind.size();
    while (p < n && is_ws(text[p])) ++p;
    std::string body, rest;
    bool braced = false;
    if (p < n && text[p] == '{') {
      size_t close = text.find('}', p + 1);
      if (close != std::string::npos) {
        body = text.substr(p + 1, close - p - 1);
        p = close + 1;
        braced = true;
      }
    }
    if (!braced) {
      size_t e = text.find('\n', p);
      if (e == std::string::npos) e = n;
      rest = text.substr(p, e - p);
      p = e;
    }
    long long num = std::stoll(text.substr(pos, numend - pos));
    if (kind == "UNIMPL") {
      out[num] = {"unimpl", strip(!rest.empty() ? rest : body)};
    } else {
      std::string fn;
      bool found = false;
      size_t i = 0;
      while (i < body.size() && !found) {
        if (!is_word(body[i])) { ++i; continue; }
        size_t s = i;
        while (i < body.size() && is_word(body[i])) ++i;
        size_t j = i;
        while (j < body.size() && is_ws(body[j])) ++j;
        if (j < body.size() && body[j] == '(') { fn = body.substr(s, i - s); found = true; }
      }
      if (!found) fn = strip(rest);
      std::string sh = starts_with(fn, "linux_") ? fn.substr(6) : fn;
      out[num] = {dummies.count(sh) ? "dummy" : "implemented", sh};
    }
    pos = p > pos ? p : pos + 1;
  }
  return out;
}

Json diff_syscalls(const std::map<long long, std::string>& linux_tbl, const FreebsdTable& fbsd_tbl) {
  Json buckets = Json::object();
  for (const char* k : {"implemented", "dummy", "unimpl", "missing"}) buckets[k] = Json::array();
  for (const auto& kv : linux_tbl) {
    Json e = Json::object();
    e["nr"] = kv.first;
    e["name"] = kv.second;
    auto it = fbsd_tbl.find(kv.first);
    if (it == fbsd_tbl.end()) {
      buckets["missing"].push(e);
    } else {
      e["freebsd_name"] = it->second.second;
      buckets[it->second.first].push(e);
    }
  }
  Json counts = Json::object();
  for (const auto& kv : buckets.obj()) counts[kv.first] = static_cast<long long>(kv.second.arr().size());
  Json r = Json::object();
  r["linux_total"] = static_cast<long long>(linux_tbl.size());
  r["counts"] = counts;
  r["buckets"] = buckets;
  return r;
}

std::set<long long> scan_x86_64_inline_syscalls(const std::string& data) {
  std::set<long long> nums;
  size_t i = 0;
  while (true) {
    size_t idx = data.find("\x0f\x05", i, 2);
    if (idx == std::string::npos) break;
    i = idx + 2;
    size_t start = idx > 16 ? idx - 16 : 0;
    std::string win = data.substr(start, idx - start);
    long long found = -1;
    auto at = [&](size_t o) { return static_cast<unsigned char>(win[o]); };
    for (long off = static_cast<long>(win.size()) - 5; off >= 0; --off) {
      if (at(off) == 0xB8) {
        long long v = static_cast<long long>(rd(win, off + 1, 4, true));
        if (v < 512) { found = v; break; }
      }
    }
    if (found < 0) {
      for (long off = static_cast<long>(win.size()) - 7; off >= 0; --off) {
        if (at(off) == 0x48 && at(off + 1) == 0xc7 && at(off + 2) == 0xc0) {
          long long v = static_cast<long long>(rd(win, off + 3, 4, true));
          if (v < 512) { found = v; break; }
        }
      }
    }
    if (found >= 0) nums.insert(found);
  }
  return nums;
}

std::set<long long> scan_arm64_inline_syscalls(const std::string& data) {
  std::set<long long> nums;
  size_t n = data.size() - (data.size() % 4);
  for (size_t off = 0; off < n; off += 4) {
    if (rd(data, off, 4, true) == 0xD4000001) {
      for (size_t back = 1; back < 7; back++) {
        if (off < back * 4) break;
        uint64_t prev = rd(data, off - back * 4, 4, true);
        if ((prev & 0x7FE0001F) == 0x52800008) {
          uint64_t imm = (prev >> 5) & 0xFFFF;
          if (imm < 512) { nums.insert(static_cast<long long>(imm)); break; }
        }
      }
    }
  }
  return nums;
}

BinaryInfo extract_elf64_from_bytes(const std::string& path, const std::string& data) {
  if (data.size() < 64 || data.compare(0, 4, "\x7f" "ELF") != 0 || data[4] != 2)
    throw std::runtime_error(path + ": not an ELF64 file");
  bool le;
  if (data[5] == 1) le = true;
  else if (data[5] == 2) le = false;
  else throw std::runtime_error(path + ": invalid ELF endianness");

  BinaryInfo bi;
  bi.path = path;
  bi.elf_type = static_cast<int>(rd(data, 16, 2, le));
  unsigned e_machine = static_cast<unsigned>(rd(data, 18, 2, le));
  uint64_t e_phoff = rd(data, 32, 8, le), e_shoff = rd(data, 40, 8, le);
  unsigned e_phentsize = static_cast<unsigned>(rd(data, 54, 2, le)), e_phnum = static_cast<unsigned>(rd(data, 56, 2, le));
  unsigned e_shentsize = static_cast<unsigned>(rd(data, 58, 2, le)), e_shnum = static_cast<unsigned>(rd(data, 60, 2, le));
  bi.arch = e_machine == 62 ? "amd64" : e_machine == 183 ? "aarch64" : "machine-" + std::to_string(e_machine);

  std::vector<std::string> exec_chunks;
  if (e_phoff && e_phentsize >= 56) {
    for (unsigned i = 0; i < e_phnum; i++) {
      uint64_t off = e_phoff + static_cast<uint64_t>(i) * e_phentsize;
      if (off + 56 > data.size()) break;
      uint64_t p_type = rd(data, off, 4, le), p_flags = rd(data, off + 4, 4, le), p_offset = rd(data, off + 8, 8, le),
               p_filesz = rd(data, off + 32, 8, le);
      bool inb = p_offset <= data.size() && p_filesz <= data.size() - p_offset;
      if (p_type == kPtInterp && inb) {
        std::string s = data.substr(p_offset, p_filesz);
        bi.interp = s.substr(0, s.find('\0'));
      } else if (p_type == 1 && (p_flags & 1) && inb) {
        exec_chunks.push_back(data.substr(p_offset, p_filesz));
      }
    }
  }
  if (le) {
    if (exec_chunks.empty()) exec_chunks.push_back(data);
    for (const std::string& blob : exec_chunks) {
      std::set<long long> s;
      if (bi.arch == "amd64") s = scan_x86_64_inline_syscalls(blob);
      else if (bi.arch == "aarch64") s = scan_arm64_inline_syscalls(blob);
      bi.inline_syscalls.insert(s.begin(), s.end());
    }
  }

  if (e_shoff && e_shentsize >= 64 && e_shnum > 0) {
    struct Sec { uint64_t type, off, size, link, entsize; };
    std::vector<Sec> sections;
    for (unsigned i = 0; i < e_shnum; i++) {
      uint64_t off = e_shoff + static_cast<uint64_t>(i) * e_shentsize;
      if (off + 64 > data.size()) break;
      sections.push_back({rd(data, off + 4, 4, le), rd(data, off + 24, 8, le), rd(data, off + 32, 8, le),
                          rd(data, off + 40, 4, le), rd(data, off + 56, 8, le)});
    }
    for (const Sec& s : sections) {
      if (s.type == static_cast<uint64_t>(kShtDynsym) && s.entsize >= 24 && s.link < sections.size()) {
        const Sec& st = sections[s.link];
        std::string strtab = st.off < data.size() ? data.substr(st.off, st.size) : std::string();
        uint64_t pos = s.off;
        uint64_t end = std::min<uint64_t>(data.size(), s.off + s.size);
        while (pos + 24 <= end) {
          uint64_t st_name = rd(data, pos, 4, le);
          pos += s.entsize;
          if (st_name < strtab.size()) {
            size_t nul = strtab.find('\0', st_name);
            std::string sym = strtab.substr(st_name, nul == std::string::npos ? std::string::npos : nul - st_name);
            if (!sym.empty()) bi.dynsyms.insert(sym);
          }
        }
      }
    }
  }

  // Printable ASCII tokens (4+ bytes): GLIBC version tags and /proc or /sys references.
  size_t i = 0;
  const size_t n = data.size();
  auto printable = [&](size_t k) { unsigned char c = data[k]; return c >= 0x20 && c <= 0x7e; };
  auto pathchar = [](char c) { return is_word(c) || c == '.' || c == '/' || c == '%' || c == '-'; };
  while (i < n) {
    if (!printable(i)) { ++i; continue; }
    size_t b = i;
    while (i < n && printable(i)) ++i;
    if (i - b < 4) continue;
    std::string tok = data.substr(b, i - b);
    for (size_t k = 0; k < tok.size();) {
      if (tok.compare(k, 6, "GLIBC_") == 0) {
        size_t p = k + 6, d = p;
        while (p < tok.size() && is_digit(tok[p])) ++p;
        if (p > d && p < tok.size() && tok[p] == '.') {
          size_t q = p + 1, d2 = q;
          while (q < tok.size() && is_digit(tok[q])) ++q;
          if (q > d2) {
            if (q < tok.size() && tok[q] == '.') {
              size_t r = q + 1, d3 = r;
              while (r < tok.size() && is_digit(tok[r])) ++r;
              if (r > d3) q = r;
            }
            bi.glibc_versions.insert(tok.substr(k, q - k));
            k = q;
            continue;
          }
        }
      }
      bool pr = tok.compare(k, 6, "/proc/") == 0, sy = tok.compare(k, 5, "/sys/") == 0;
      if (pr || sy) {
        size_t p = k + (pr ? 6 : 5), d = p;
        while (p < tok.size() && pathchar(tok[p])) ++p;
        if (p > d) {
          (pr ? bi.proc_refs : bi.sys_refs).insert(tok.substr(k, p - k));
          k = p;
          continue;
        }
      }
      ++k;
    }
  }
  return bi;
}

BinaryInfo extract_elf64_symbols_and_strings(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error(path + ": cannot read");
  std::stringstream ss;
  ss << f.rdbuf();
  return extract_elf64_from_bytes(path, ss.str());
}

bool match_virtual_path(const std::string& ref, const std::string& pattern) { return match_from(pattern, 0, ref, 0); }

Json audit_binary_against_matrix(const BinaryInfo& bi, const Json& matrix) {
  std::map<std::string, const Json*> by_name;
  for (const Json& s : matrix.get("syscalls").arr()) by_name[get_str(s, "name")] = &s;
  const bool arm = bi.arch == "aarch64";
  const char* state_key = arm ? "current_arm64" : "current_amd64";
  const char* nr_key = arm ? "arm64_nr" : "amd64_nr";
  std::map<long long, const Json*> by_nr;
  for (const Json& s : matrix.get("syscalls").arr())
    if (!s.get(nr_key).is_null()) by_nr[s.get(nr_key).as_int()] = &s;

  std::vector<Json> sys_f, vfs_f;
  std::vector<std::string> prios;
  std::set<std::string> seen;
  for (const std::string& sym : bi.dynsyms) {
    std::string base = sym.substr(0, sym.find('@'));
    auto m = kSymbolToSyscall.find(base);
    if (m == kSymbolToSyscall.end() || !by_name.count(m->second)) continue;
    const Json& sc = *by_name[m->second];
    if (sc.get(state_key).str() != "implemented" && !seen.count(m->second)) {
      seen.insert(m->second);
      Json f = Json::object();
      f["source"] = "dynsym";
      f["symbol"] = sym;
      f["syscall"] = m->second;
      f["nr"] = sc.get(nr_key);
      f["state"] = sc.get(state_key);
      f["priority"] = sc.get("priority");
      f["category"] = sc.get("category");
      sys_f.push_back(f);
      prios.push_back(sc.get("priority").str());
    }
  }
  for (long long nr : bi.inline_syscalls) {
    auto it = by_nr.find(nr);
    if (it == by_nr.end()) continue;
    const Json& sc = *it->second;
    std::string name = get_str(sc, "name");
    if (sc.get(state_key).str() != "implemented" && !seen.count(name)) {
      seen.insert(name);
      Json f = Json::object();
      f["source"] = "inline_insn";
      f["symbol"] = "syscall#" + std::to_string(nr);
      f["syscall"] = name;
      f["nr"] = nr;
      f["state"] = sc.get(state_key);
      f["priority"] = sc.get("priority");
      f["category"] = sc.get("category");
      sys_f.push_back(f);
      prios.push_back(sc.get("priority").str());
    }
  }
  std::vector<std::string> refs(bi.proc_refs.begin(), bi.proc_refs.end());
  refs.insert(refs.end(), bi.sys_refs.begin(), bi.sys_refs.end());
  for (const std::string& ref : refs) {
    for (const Json& node : matrix.get("virtual_fs_nodes").arr()) {
      if (!truthy(node.get("present")) && match_virtual_path(ref, get_str(node, "path"))) {
        Json f = Json::object();
        f["referenced_path"] = ref;
        f["matrix_node"] = node.get("path");
        f["fs"] = node.get("fs");
        f["priority"] = node.get("priority");
        vfs_f.push_back(f);
        prios.push_back(node.get("priority").str());
      }
    }
  }
  bool p0 = false, p1 = false, p2 = false;
  for (const auto& p : prios) { p0 |= p == "P0"; p1 |= p == "P1"; p2 |= p == "P2" || p == "DEFERRED"; }
  const char* verdict = p0 ? "BLOCKED_P0" : p1 ? "GAP_P1" : p2 ? "GAP_P2_OR_DEFERRED" : "NO_KNOWN_STATIC_GAPS";

  auto strarr = [](const std::set<std::string>& s) {
    Json a = Json::array();
    for (const auto& x : s) a.push(x);
    return a;
  };
  Json r = Json::object();
  r["binary"] = bi.path;
  r["arch"] = bi.arch;
  r["interp"] = bi.interp;
  r["glibc_versions"] = strarr(bi.glibc_versions);
  r["verdict"] = verdict;
  r["syscall_gaps"] = Json(Json::Arr(sys_f.begin(), sys_f.end()));
  r["vfs_gaps"] = Json(Json::Arr(vfs_f.begin(), vfs_f.end()));
  return r;
}

std::vector<std::string> validate_matrix(const Json& m) {
  std::vector<std::string> errors;
  if (m.get("schema").str("\x01") != "daemonarchy/linux-abi-matrix@1") errors.push_back("unexpected schema");
  const Json& arch = m.get("architectures");
  if (!(arch.is_array() && arch.arr().size() == 2 && arch.arr()[0].str("\x01") == "amd64" && arch.arr()[1].str("\x01") == "aarch64"))
    errors.push_back("architectures must be ['amd64', 'aarch64']");

  std::set<std::string> seen;
  for (const Json& sc : m.get("syscalls").arr()) {
    std::string name = get_str(sc, "name");
    if (name.empty() || seen.count(name)) errors.push_back("duplicate or empty syscall " + py_repr(name));
    seen.insert(name);
    if (!sc.get("priority").is_string() || !kPriorities.count(sc.get("priority").as_string()))
      errors.push_back(name + ": invalid priority " + py_repr(sc.get("priority")));
    for (const char* key : {"current_amd64", "current_arm64"})
      if (!sc.get(key).is_string() || !kStates.count(sc.get(key).as_string()))
        errors.push_back(name + ": invalid " + key + " " + py_repr(sc.get(key)));
    if (!truthy(sc.get("freebsd_backing"))) errors.push_back(name + ": missing freebsd_backing");
  }
  std::set<std::string> cg;
  for (const Json& c : m.get("cgroup2_files").arr()) {
    std::string p = get_str(c, "path");
    if (p.empty() || cg.count(p)) errors.push_back("duplicate or empty cgroup2 file " + py_repr(p));
    cg.insert(p);
    if (!c.get("priority").is_string() || !kPriorities.count(c.get("priority").as_string()))
      errors.push_back("cgroup2 " + p + ": invalid priority");
  }
  std::set<std::string> vfs;
  for (const Json& v : m.get("virtual_fs_nodes").arr()) {
    std::string p = get_str(v, "path");
    if (p.empty() || vfs.count(p)) errors.push_back("duplicate or empty vfs node " + py_repr(p));
    vfs.insert(p);
    if (!v.get("priority").is_string() || !kPriorities.count(v.get("priority").as_string()))
      errors.push_back("vfs " + p + ": invalid priority");
  }
  return errors;
}

}  // namespace linuxabi
