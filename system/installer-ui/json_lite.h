// A small JSON reader that keeps integers and floats apart (the journal carries floats; counters must be integers).
#pragma once
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace dainstall {
namespace json_lite {

struct Json {
  enum Type { Null, Bool, Int, Float, String, Array, Object };
  Type type = Null;
  bool b = false;
  int64_t i = 0;
  double d = 0;
  std::string s;
  std::map<std::string, Json> o;
  std::vector<Json> a;
  const Json *find(const std::string &k) const {
    if (type != Object) return nullptr;
    auto it = o.find(k);
    return it == o.end() ? nullptr : &it->second;
  }
};

struct JsonReader {
  const std::string &t;
  size_t p = 0;
  int depth = 0;
  [[noreturn]] void fail() { throw std::invalid_argument("Invalid JSON"); }
  void ws() { while (p < t.size() && (t[p] == ' ' || t[p] == '\t' || t[p] == '\n' || t[p] == '\r')) p++; }
  bool lit(const char *w) {
    size_t n = strlen(w);
    if (t.compare(p, n, w) != 0) return false;
    p += n;
    return true;
  }
  std::string string() {
    std::string out;
    p++;
    for (;;) {
      if (p >= t.size()) fail();
      unsigned char c = t[p++];
      if (c == '"') return out;
      if (c < 0x20) fail();
      if (c != '\\') { out += (char)c; continue; }
      if (p >= t.size()) fail();
      char e = t[p++];
      switch (e) {
        case '"': case '\\': case '/': out += e; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          if (p + 4 > t.size()) fail();
          unsigned cp = 0;
          for (int k = 0; k < 4; k++) {
            char h = t[p++];
            cp <<= 4;
            if (h >= '0' && h <= '9') cp |= h - '0';
            else if (h >= 'a' && h <= 'f') cp |= h - 'a' + 10;
            else if (h >= 'A' && h <= 'F') cp |= h - 'A' + 10;
            else fail();
          }
          if (cp < 0x80) out += (char)cp;
          else if (cp < 0x800) { out += (char)(0xC0 | cp >> 6); out += (char)(0x80 | (cp & 0x3F)); }
          else { out += (char)(0xE0 | cp >> 12); out += (char)(0x80 | (cp >> 6 & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
          break;
        }
        default: fail();
      }
    }
  }
  Json value() {
    if (++depth > 64) fail();
    ws();
    if (p >= t.size()) fail();
    Json v;
    char c = t[p];
    if (c == '{') {
      v.type = Json::Object;
      p++; ws();
      if (p < t.size() && t[p] == '}') p++;
      else for (;;) {
        ws();
        if (p >= t.size() || t[p] != '"') fail();
        std::string k = string();
        ws();
        if (p >= t.size() || t[p++] != ':') fail();
        v.o[k] = value();
        ws();
        if (p < t.size() && t[p] == ',') { p++; continue; }
        if (p < t.size() && t[p] == '}') { p++; break; }
        fail();
      }
    } else if (c == '[') {
      v.type = Json::Array;
      p++; ws();
      if (p < t.size() && t[p] == ']') p++;
      else for (;;) {
        v.a.push_back(value());
        ws();
        if (p < t.size() && t[p] == ',') { p++; continue; }
        if (p < t.size() && t[p] == ']') { p++; break; }
        fail();
      }
    } else if (c == '"') { v.type = Json::String; v.s = string(); }
    else if (lit("true")) { v.type = Json::Bool; v.b = true; }
    else if (lit("false")) { v.type = Json::Bool; }
    else if (lit("null")) { v.type = Json::Null; }
    else {
      size_t s = p;
      bool is_float = false;
      if (p < t.size() && t[p] == '-') p++;
      size_t digits = p;
      while (p < t.size() && isdigit((unsigned char)t[p])) p++;
      if (p == digits) fail();
      if (t[digits] == '0' && p - digits > 1) fail();
      if (p < t.size() && t[p] == '.') { is_float = true; p++; size_t f = p; while (p < t.size() && isdigit((unsigned char)t[p])) p++; if (p == f) fail(); }
      if (p < t.size() && (t[p] == 'e' || t[p] == 'E')) {
        is_float = true; p++;
        if (p < t.size() && (t[p] == '+' || t[p] == '-')) p++;
        size_t f = p; while (p < t.size() && isdigit((unsigned char)t[p])) p++;
        if (p == f) fail();
      }
      std::string num = t.substr(s, p - s);
      if (is_float) { v.type = Json::Float; v.d = strtod(num.c_str(), nullptr); }
      else {
        errno = 0;
        long long x = strtoll(num.c_str(), nullptr, 10);
        if (errno) { v.type = Json::Float; v.d = strtod(num.c_str(), nullptr); }  // beyond 64 bits: not a counter
        else { v.type = Json::Int; v.i = x; }
      }
    }
    depth--;
    return v;
  }
};

inline Json parse(const std::string &text) {
  JsonReader r{text};
  Json v = r.value();
  r.ws();
  if (r.p != text.size()) r.fail();
  return v;
}


}  // namespace json_lite
}  // namespace dainstall
