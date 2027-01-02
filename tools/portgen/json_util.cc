// SPDX-License-Identifier: BSD-2-Clause
// JSON serialization/parsing, POSIX shlex quoting, and SHA-256 delegation for portgen.
#include "tools/portgen/portgen_internal.h"

#include <cctype>
#include <cstring>
#include <stdexcept>
#include <string>

#include "system/farmd-cpp/sha256.hpp"

namespace portgen {

// ---- JSON -------------------------------------------------------------------------------------------------------------------------
J& J::set(const std::string& k, J v) {
  for (auto& p : o)
    if (p.first == k) {
      p.second = std::move(v);
      return p.second;
    }
  o.emplace_back(k, std::move(v));
  return o.back().second;
}
J* J::find(const std::string& k) {
  for (auto& p : o)
    if (p.first == k) return &p.second;
  return nullptr;
}
const J* J::find(const std::string& k) const {
  for (auto& p : o)
    if (p.first == k) return &p.second;
  return nullptr;
}
std::string J::get_str(const std::string& k) const {
  const J* j = find(k);
  return j && j->t == Str ? j->s : "";
}

static void dump_str(const std::string& s, std::string& out) {
  static const char* hex = "0123456789abcdef";
  auto u = [&](unsigned v) {
    out += "\\u";
    for (int sh = 12; sh >= 0; sh -= 4) out += hex[(v >> sh) & 15];
  };
  out += '"';
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    if (c == '"') { out += "\\\""; i++; }
    else if (c == '\\') { out += "\\\\"; i++; }
    else if (c == '\n') { out += "\\n"; i++; }
    else if (c == '\r') { out += "\\r"; i++; }
    else if (c == '\t') { out += "\\t"; i++; }
    else if (c == '\b') { out += "\\b"; i++; }
    else if (c == '\f') { out += "\\f"; i++; }
    else if (c < 0x20 || c == 0x7f) { u(c); i++; }
    else if (c < 0x80) { out += (char)c; i++; }
    else {
      unsigned cp = 0;
      int n = 0;
      if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 1; }
      else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 2; }
      else { cp = c & 0x07; n = 3; }
      i++;
      for (int k = 0; k < n && i < s.size(); k++, i++) cp = (cp << 6) | ((unsigned char)s[i] & 0x3F);
      if (cp >= 0x10000) {
        cp -= 0x10000;
        u(0xD800 | (cp >> 10));
        u(0xDC00 | (cp & 0x3FF));
      } else {
        u(cp);
      }
    }
  }
  out += '"';
}

static void dump_v(const J& v, int indent, int level, std::string& out) {
  auto nl = [&](int lv) {
    out += '\n';
    out.append((size_t)lv * indent, ' ');
  };
  switch (v.t) {
    case J::Null: out += "null"; break;
    case J::Int: out += std::to_string(v.i); break;
    case J::Raw: out += v.s; break;
    case J::Str: dump_str(v.s, out); break;
    case J::Arr:
      if (v.a.empty()) { out += "[]"; break; }
      out += '[';
      for (size_t i = 0; i < v.a.size(); i++) {
        if (i) out += indent < 0 ? ", " : ",";
        if (indent >= 0) nl(level + 1);
        dump_v(v.a[i], indent, level + 1, out);
      }
      if (indent >= 0) nl(level);
      out += ']';
      break;
    case J::Obj:
      if (v.o.empty()) { out += "{}"; break; }
      out += '{';
      for (size_t i = 0; i < v.o.size(); i++) {
        if (i) out += indent < 0 ? ", " : ",";
        if (indent >= 0) nl(level + 1);
        dump_str(v.o[i].first, out);
        out += ": ";
        dump_v(v.o[i].second, indent, level + 1, out);
      }
      if (indent >= 0) nl(level);
      out += '}';
      break;
  }
}

std::string dumps(const J& v, int indent) {
  std::string o;
  dump_v(v, indent, 0, o);
  return o;
}

namespace {
struct JP {
  const std::string& s;
  size_t i = 0;
  explicit JP(const std::string& t) : s(t) {}
  [[noreturn]] void fail(const char* m) { throw std::runtime_error(std::string("invalid JSON: ") + m); }
  void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++; }
  static void utf8(unsigned cp, std::string& o) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) {
      o += (char)(0xC0 | (cp >> 6));
      o += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      o += (char)(0xE0 | (cp >> 12));
      o += (char)(0x80 | ((cp >> 6) & 0x3F));
      o += (char)(0x80 | (cp & 0x3F));
    } else {
      o += (char)(0xF0 | (cp >> 18));
      o += (char)(0x80 | ((cp >> 12) & 0x3F));
      o += (char)(0x80 | ((cp >> 6) & 0x3F));
      o += (char)(0x80 | (cp & 0x3F));
    }
  }
  unsigned hex4() {
    if (i + 4 > s.size()) fail("bad escape");
    unsigned v = std::stoul(s.substr(i, 4), nullptr, 16);
    i += 4;
    return v;
  }
  std::string str() {
    std::string o;
    i++;
    for (;;) {
      if (i >= s.size()) fail("unterminated string");
      char c = s[i++];
      if (c == '"') return o;
      if (c != '\\') { o += c; continue; }
      if (i >= s.size()) fail("bad escape");
      char e = s[i++];
      switch (e) {
        case 'n': o += '\n'; break;
        case 't': o += '\t'; break;
        case 'r': o += '\r'; break;
        case 'b': o += '\b'; break;
        case 'f': o += '\f'; break;
        case 'u': {
          unsigned cp = hex4();
          if (cp >= 0xD800 && cp < 0xDC00 && s.compare(i, 2, "\\u") == 0) {
            i += 2;
            unsigned lo = hex4();
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          }
          utf8(cp, o);
          break;
        }
        default: o += e;
      }
    }
  }
  J val() {
    ws();
    if (i >= s.size()) fail("unexpected end");
    char c = s[i];
    if (c == '{') {
      J r = J::obj();
      i++;
      ws();
      if (i < s.size() && s[i] == '}') { i++; return r; }
      for (;;) {
        ws();
        if (i >= s.size() || s[i] != '"') fail("key expected");
        std::string k = str();
        ws();
        if (i >= s.size() || s[i] != ':') fail("':' expected");
        i++;
        r.set(k, val());
        ws();
        if (i < s.size() && s[i] == ',') { i++; continue; }
        if (i < s.size() && s[i] == '}') { i++; return r; }
        fail("',' or '}' expected");
      }
    }
    if (c == '[') {
      J r = J::arr();
      i++;
      ws();
      if (i < s.size() && s[i] == ']') { i++; return r; }
      for (;;) {
        r.a.push_back(val());
        ws();
        if (i < s.size() && s[i] == ',') { i++; continue; }
        if (i < s.size() && s[i] == ']') { i++; return r; }
        fail("',' or ']' expected");
      }
    }
    if (c == '"') return J::str(str());
    if (s.compare(i, 4, "null") == 0) { i += 4; return J(); }
    if (s.compare(i, 4, "true") == 0) { i += 4; J r; r.t = J::Raw; r.s = "true"; return r; }
    if (s.compare(i, 5, "false") == 0) { i += 5; J r; r.t = J::Raw; r.s = "false"; return r; }
    size_t j = i;
    while (j < s.size() && (std::isdigit((unsigned char)s[j]) || std::strchr("+-.eE", s[j]))) j++;
    if (j == i) fail("value expected");
    J r;
    r.t = J::Raw;
    r.s = s.substr(i, j - i);
    i = j;
    return r;
  }
};
}  // namespace

J parse_json(const std::string& text) {
  JP p(text);
  J v = p.val();
  p.ws();
  if (p.i != text.size()) p.fail("extra data");
  return v;
}

// ---- sha256 (delegated to shared //system/farmd-cpp:sha256) -----------------------------------------------------------------------
std::string sha256_hex(const std::string& data) { return farmd::sha256_hex(data); }

// ---- shlex.split ------------------------------------------------------------------------------------------------------------------
Strs shlex_split(const std::string& s, bool* ok) {
  Strs out;
  size_t pos = 0;
  if (ok) *ok = true;
  auto fail = [&]() {
    if (ok) *ok = false;
    return Strs();
  };
  auto isw = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
  for (;;) {
    char state = ' ', esc = ' ';
    std::string token;
    bool quoted = false;
    for (;;) {
      bool eof = pos >= s.size();
      char c = eof ? 0 : s[pos++];
      if (state == ' ') {
        if (eof) break;
        if (isw(c)) {
          if (!token.empty() || quoted) break;
          continue;
        }
        if (c == '\\') { esc = 'a'; state = c; }
        else if (c == '\'' || c == '"') state = c;
        else { token = std::string(1, c); state = 'a'; }
      } else if (state == '\'' || state == '"') {
        quoted = true;
        if (eof) return fail();
        if (c == state) state = 'a';
        else if (c == '\\' && state == '"') { esc = state; state = c; }
        else token += c;
      } else if (state == '\\') {
        if (eof) return fail();
        if ((esc == '\'' || esc == '"') && c != state && c != esc) token += state;
        token += c;
        state = esc;
      } else {  // 'a'
        if (eof) break;
        if (isw(c)) {
          state = ' ';
          if (!token.empty() || quoted) break;
          continue;
        }
        if (c == '\'' || c == '"') state = c;
        else if (c == '\\') { esc = 'a'; state = c; }
        else token += c;
      }
    }
    if (token.empty() && !quoted) return out;  // end of input
    out.push_back(token);
  }
}

std::string shq(const std::string& x) {
  bool plain = !x.empty();
  for (unsigned char c : x)
    if (!(std::isalnum(c) && c < 0x80) && !std::strchr("_./:=+,@%-", c)) plain = false;
  return plain ? x : "'" + replace_all(x, "'", "'\\''") + "'";
}

}  // namespace portgen
