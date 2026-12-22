// SPDX-License-Identifier: BSD-2-Clause
#include "json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace davisual_util {
namespace {

void escape(const std::string& s, std::string* out) {
  out->push_back('"');
  for (unsigned char c : s) {
    switch (c) {
      case '"': *out += "\\\""; break;
      case '\\': *out += "\\\\"; break;
      case '\n': *out += "\\n"; break;
      case '\r': *out += "\\r"; break;
      case '\t': *out += "\\t"; break;
      default:
        if (c < 0x20) {
          char b[8];
          snprintf(b, sizeof b, "\\u%04x", c);
          *out += b;
        } else {
          out->push_back(static_cast<char>(c));
        }
    }
  }
  out->push_back('"');
}

struct Parser {
  const std::string& s;
  size_t p = 0;
  int depth = 0;
  std::string err;
  explicit Parser(const std::string& t) : s(t) {}

  bool fail(const char* m) { if (err.empty()) err = m; return false; }
  void ws() { while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\n' || s[p] == '\r')) ++p; }

  static void utf8(unsigned cp, std::string* o) {
    if (cp < 0x80) o->push_back(static_cast<char>(cp));
    else if (cp < 0x800) { o->push_back(0xC0 | (cp >> 6)); o->push_back(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o->push_back(0xE0 | (cp >> 12)); o->push_back(0x80 | ((cp >> 6) & 0x3F)); o->push_back(0x80 | (cp & 0x3F)); }
    else { o->push_back(0xF0 | (cp >> 18)); o->push_back(0x80 | ((cp >> 12) & 0x3F)); o->push_back(0x80 | ((cp >> 6) & 0x3F)); o->push_back(0x80 | (cp & 0x3F)); }
  }

  bool hex4(unsigned* v) {
    if (p + 4 > s.size()) return fail("bad \\u escape");
    *v = 0;
    for (int i = 0; i < 4; ++i) {
      char c = s[p++];
      *v <<= 4;
      if (c >= '0' && c <= '9') *v |= c - '0';
      else if (c >= 'a' && c <= 'f') *v |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') *v |= c - 'A' + 10;
      else return fail("bad \\u escape");
    }
    return true;
  }

  bool str(std::string* o) {
    ++p;  // opening quote
    while (p < s.size()) {
      unsigned char c = s[p++];
      if (c == '"') return true;
      if (c < 0x20) return fail("control character in string");
      if (c != '\\') { o->push_back(c); continue; }
      if (p >= s.size()) break;
      char e = s[p++];
      switch (e) {
        case '"': o->push_back('"'); break;
        case '\\': o->push_back('\\'); break;
        case '/': o->push_back('/'); break;
        case 'b': o->push_back('\b'); break;
        case 'f': o->push_back('\f'); break;
        case 'n': o->push_back('\n'); break;
        case 'r': o->push_back('\r'); break;
        case 't': o->push_back('\t'); break;
        case 'u': {
          unsigned v;
          if (!hex4(&v)) return false;
          if (v >= 0xD800 && v < 0xDC00 && p + 1 < s.size() && s[p] == '\\' && s[p + 1] == 'u') {
            p += 2;
            unsigned lo;
            if (!hex4(&lo)) return false;
            v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
          }
          utf8(v, o);
          break;
        }
        default: return fail("bad escape");
      }
    }
    return fail("unterminated string");
  }

  bool value(Json* o) {
    ws();
    if (p >= s.size()) return fail("unexpected end");
    char c = s[p];
    if (c == '{') {
      if (++depth > 64) return fail("too deep");
      ++p;
      Json::Obj obj;
      ws();
      if (p < s.size() && s[p] == '}') { ++p; --depth; *o = Json(std::move(obj)); return true; }
      for (;;) {
        ws();
        if (p >= s.size() || s[p] != '"') return fail("expected key");
        std::string k;
        if (!str(&k)) return false;
        ws();
        if (p >= s.size() || s[p++] != ':') return fail("expected ':'");
        Json v;
        if (!value(&v)) return false;
        obj[k] = std::move(v);
        ws();
        if (p < s.size() && s[p] == ',') { ++p; continue; }
        if (p < s.size() && s[p] == '}') { ++p; break; }
        return fail("expected ',' or '}'");
      }
      --depth;
      *o = Json(std::move(obj));
      return true;
    }
    if (c == '[') {
      if (++depth > 64) return fail("too deep");
      ++p;
      Json::Arr arr;
      ws();
      if (p < s.size() && s[p] == ']') { ++p; --depth; *o = Json(std::move(arr)); return true; }
      for (;;) {
        Json v;
        if (!value(&v)) return false;
        arr.push_back(std::move(v));
        ws();
        if (p < s.size() && s[p] == ',') { ++p; continue; }
        if (p < s.size() && s[p] == ']') { ++p; break; }
        return fail("expected ',' or ']'");
      }
      --depth;
      *o = Json(std::move(arr));
      return true;
    }
    if (c == '"') {
      std::string v;
      if (!str(&v)) return false;
      *o = Json(std::move(v));
      return true;
    }
    if (s.compare(p, 4, "true") == 0) { p += 4; *o = Json(true); return true; }
    if (s.compare(p, 5, "false") == 0) { p += 5; *o = Json(false); return true; }
    if (s.compare(p, 4, "null") == 0) { p += 4; *o = Json(); return true; }
    size_t q = p;
    bool fl = false;
    if (q < s.size() && s[q] == '-') ++q;
    size_t digits = q;
    while (q < s.size() && isdigit(static_cast<unsigned char>(s[q]))) ++q;
    if (q == digits) return fail("bad value");
    if (q < s.size() && s[q] == '.') { fl = true; ++q; while (q < s.size() && isdigit(static_cast<unsigned char>(s[q]))) ++q; }
    if (q < s.size() && (s[q] == 'e' || s[q] == 'E')) {
      fl = true; ++q;
      if (q < s.size() && (s[q] == '+' || s[q] == '-')) ++q;
      while (q < s.size() && isdigit(static_cast<unsigned char>(s[q]))) ++q;
    }
    std::string num = s.substr(p, q - p);
    p = q;
    if (fl) *o = Json(strtod(num.c_str(), nullptr));
    else *o = Json(static_cast<long long>(strtoll(num.c_str(), nullptr, 10)));
    return true;
  }
};

}  // namespace

void Json::dump_to(std::string* out) const {
  switch (t_) {
    case Null: *out += "null"; break;
    case Bool: *out += i_ ? "true" : "false"; break;
    case Int: *out += std::to_string(i_); break;
    case Double: {
      if (!std::isfinite(d_)) { *out += "null"; break; }
      char b[32];
      snprintf(b, sizeof b, "%.10g", d_);
      *out += b;
      break;
    }
    case String: escape(s_, out); break;
    case Array: {
      out->push_back('[');
      bool first = true;
      for (const auto& v : a_) { if (!first) out->push_back(','); first = false; v.dump_to(out); }
      out->push_back(']');
      break;
    }
    case Object: {
      out->push_back('{');
      bool first = true;
      for (const auto& kv : o_) {
        if (!first) out->push_back(',');
        first = false;
        escape(kv.first, out);
        out->push_back(':');
        kv.second.dump_to(out);
      }
      out->push_back('}');
      break;
    }
  }
}

std::string Json::dump() const { std::string s; dump_to(&s); return s; }

bool Json::parse(const std::string& text, Json* out, std::string* err) {
  Parser ps(text);
  Json v;
  if (!ps.value(&v)) { if (err) *err = ps.err; return false; }
  ps.ws();
  if (ps.p != text.size()) { if (err) *err = "trailing data"; return false; }
  *out = std::move(v);
  return true;
}

}  // namespace davisual_util
