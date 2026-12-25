#include "json.h"

#include <algorithm>
#include <cstdlib>

namespace dnix {
namespace {

struct Parser {
  const std::string &t;
  size_t p = 0;
  explicit Parser(const std::string &text) : t(text) {}

  [[noreturn]] void fail(const char *why) { throw Error(std::string("JSON: ") + why + " at byte " + std::to_string(p)); }
  void ws() {
    while (p < t.size() && (t[p] == ' ' || t[p] == '\t' || t[p] == '\n' || t[p] == '\r')) p++;
  }
  bool lit(const char *w) {
    size_t n = std::char_traits<char>::length(w);
    if (t.compare(p, n, w) == 0) { p += n; return true; }
    return false;
  }
  static void utf8(std::string *out, uint32_t c) {
    if (c < 0x80) *out += (char)c;
    else if (c < 0x800) { *out += (char)(0xc0 | c >> 6); *out += (char)(0x80 | (c & 0x3f)); }
    else if (c < 0x10000) { *out += (char)(0xe0 | c >> 12); *out += (char)(0x80 | (c >> 6 & 0x3f)); *out += (char)(0x80 | (c & 0x3f)); }
    else { *out += (char)(0xf0 | c >> 18); *out += (char)(0x80 | (c >> 12 & 0x3f)); *out += (char)(0x80 | (c >> 6 & 0x3f)); *out += (char)(0x80 | (c & 0x3f)); }
  }
  uint32_t hex4() {
    if (p + 4 > t.size()) fail("short \\u escape");
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
      char c = t[p++];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= c - '0';
      else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
      else fail("bad \\u escape");
    }
    return v;
  }
  std::string str() {
    if (t[p] != '"') fail("expected a string");
    p++;
    std::string out;
    for (;;) {
      if (p >= t.size()) fail("unterminated string");
      unsigned char c = t[p++];
      if (c == '"') return out;
      if (c < 0x20) fail("control character in string");
      if (c != '\\') { out += (char)c; continue; }
      if (p >= t.size()) fail("unterminated escape");
      char e = t[p++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          uint32_t c1 = hex4();
          if (c1 >= 0xd800 && c1 < 0xdc00) {
            if (t.compare(p, 2, "\\u") != 0) fail("lone surrogate");
            p += 2;
            uint32_t c2 = hex4();
            if (c2 < 0xdc00 || c2 > 0xdfff) fail("bad surrogate pair");
            c1 = 0x10000 + ((c1 - 0xd800) << 10) + (c2 - 0xdc00);
          } else if (c1 >= 0xdc00 && c1 < 0xe000) {
            fail("lone surrogate");
          }
          utf8(&out, c1);
          break;
        }
        default: fail("bad escape");
      }
    }
  }
  Json value(int depth) {
    if (depth > 64) fail("nesting too deep");
    ws();
    if (p >= t.size()) fail("unexpected end");
    Json v;
    char c = t[p];
    if (c == '{') {
      p++;
      v.type = Json::Object;
      ws();
      if (p < t.size() && t[p] == '}') { p++; return v; }
      for (;;) {
        ws();
        std::string k = str();
        ws();
        if (p >= t.size() || t[p] != ':') fail("expected ':'");
        p++;
        Json x = value(depth + 1);
        for (auto &kv : v.o) if (kv.first == k) fail("duplicate key");
        v.o.emplace_back(k, std::move(x));
        ws();
        if (p < t.size() && t[p] == ',') { p++; continue; }
        if (p < t.size() && t[p] == '}') { p++; break; }
        fail("expected ',' or '}'");
      }
      std::sort(v.o.begin(), v.o.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    } else if (c == '[') {
      p++;
      v.type = Json::Array;
      ws();
      if (p < t.size() && t[p] == ']') { p++; return v; }
      for (;;) {
        v.a.push_back(value(depth + 1));
        ws();
        if (p < t.size() && t[p] == ',') { p++; continue; }
        if (p < t.size() && t[p] == ']') { p++; break; }
        fail("expected ',' or ']'");
      }
    } else if (c == '"') {
      v.type = Json::String;
      v.s = str();
    } else if (lit("true")) {
      v.type = Json::Bool; v.b = true;
    } else if (lit("false")) {
      v.type = Json::Bool;
    } else if (lit("null")) {
    } else if (c == '-' || (c >= '0' && c <= '9')) {
      size_t q = p;
      if (t[q] == '-') q++;
      if (q >= t.size() || t[q] < '0' || t[q] > '9') fail("bad number");
      if (t[q] == '0' && q + 1 < t.size() && t[q + 1] >= '0' && t[q + 1] <= '9') fail("leading zero");
      size_t digits = 0;
      while (q < t.size() && t[q] >= '0' && t[q] <= '9') { q++; digits++; }
      if (q < t.size() && (t[q] == '.' || t[q] == 'e' || t[q] == 'E')) fail("only integers are allowed");
      if (digits > 18) fail("integer too large");
      v.type = Json::Int;
      v.i = strtoll(t.substr(p, q - p).c_str(), nullptr, 10);
      p = q;
    } else {
      fail("unexpected character");
    }
    return v;
  }
};

bool g_ascii = false;   // quote() escapes non-ASCII (set around a pretty() call; the tools are single threaded)

void quote_ascii(const std::string &s, std::string *out) {
  static const char *d = "0123456789abcdef";
  auto u = [&](uint32_t c) {
    *out += "\\u";
    for (int sh = 12; sh >= 0; sh -= 4) *out += d[(c >> sh) & 15];
  };
  *out += '"';
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') { *out += (char)c; i++; continue; }
    if (c < 0x80) {
      switch (c) {
        case '"': *out += "\\\""; break;
        case '\\': *out += "\\\\"; break;
        case '\n': *out += "\\n"; break;
        case '\r': *out += "\\r"; break;
        case '\t': *out += "\\t"; break;
        case '\b': *out += "\\b"; break;
        case '\f': *out += "\\f"; break;
        default: u(c);
      }
      i++;
      continue;
    }
    uint32_t cp = 0;
    int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
    cp = c & (0x3f >> n);
    for (int k = 1; k <= n && i + k < s.size() + 0; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3f);
    i += n + 1;
    if (cp >= 0x10000) {
      cp -= 0x10000;
      u(0xd800 + (cp >> 10));
      u(0xdc00 + (cp & 0x3ff));
    } else {
      u(cp);
    }
  }
  *out += '"';
}

void quote(const std::string &s, std::string *out) {
  if (g_ascii) return quote_ascii(s, out);
  *out += '"';
  for (unsigned char c : s) {
    switch (c) {
      case '"': *out += "\\\""; break;
      case '\\': *out += "\\\\"; break;
      case '\n': *out += "\\n"; break;
      case '\r': *out += "\\r"; break;
      case '\t': *out += "\\t"; break;
      case '\b': *out += "\\b"; break;
      case '\f': *out += "\\f"; break;
      default:
        if (c < 0x20) {
          static const char *d = "0123456789abcdef";
          *out += "\\u00";
          *out += d[c >> 4];
          *out += d[c & 15];
        } else {
          *out += (char)c;
        }
    }
  }
  *out += '"';
}

void dump(const Json &j, std::string *out) {
  switch (j.type) {
    case Json::Null: *out += "null"; break;
    case Json::Bool: *out += j.b ? "true" : "false"; break;
    case Json::Int: *out += std::to_string(j.i); break;
    case Json::String: quote(j.s, out); break;
    case Json::Array:
      *out += '[';
      for (size_t k = 0; k < j.a.size(); k++) {
        if (k) *out += ',';
        dump(j.a[k], out);
      }
      *out += ']';
      break;
    case Json::Object:
      *out += '{';
      for (size_t k = 0; k < j.o.size(); k++) {
        if (k) *out += ',';
        quote(j.o[k].first, out);
        *out += ':';
        dump(j.o[k].second, out);
      }
      *out += '}';
      break;
  }
}

int g_indent = 2;

void dump_pretty(const Json &j, int depth, std::string *out) {
  std::string pad((size_t)(depth + 1) * g_indent, ' '), end((size_t)depth * g_indent, ' ');
  if (j.type == Json::Array && !j.a.empty()) {
    *out += "[\n";
    for (size_t k = 0; k < j.a.size(); k++) {
      *out += pad;
      dump_pretty(j.a[k], depth + 1, out);
      *out += k + 1 < j.a.size() ? ",\n" : "\n";
    }
    *out += end + "]";
  } else if (j.type == Json::Object && !j.o.empty()) {
    *out += "{\n";
    for (size_t k = 0; k < j.o.size(); k++) {
      *out += pad;
      quote(j.o[k].first, out);
      *out += ": ";
      dump_pretty(j.o[k].second, depth + 1, out);
      *out += k + 1 < j.o.size() ? ",\n" : "\n";
    }
    *out += end + "}";
  } else {
    dump(j, out);
  }
}

}  // namespace

Json Json::parse(const std::string &text) {
  Parser ps(text);
  Json v = ps.value(0);
  ps.ws();
  if (ps.p != text.size()) ps.fail("data after the value");
  return v;
}

std::string Json::canonical() const {
  std::string out;
  dump(*this, &out);
  return out;
}

std::string Json::pretty(int indent, bool ascii) const {
  std::string out;
  g_ascii = ascii;
  g_indent = indent;
  dump_pretty(*this, 0, &out);
  g_ascii = false;
  g_indent = 2;
  return out;
}

const Json *Json::find(const std::string &key) const {
  if (type != Object) return nullptr;
  for (const auto &kv : o) if (kv.first == key) return &kv.second;
  return nullptr;
}

const Json &Json::at(const std::string &key) const {
  const Json *j = find(key);
  if (!j) throw Error("missing field " + key);
  return *j;
}

void Json::set(const std::string &key, Json v) {
  type = Object;
  for (auto &kv : o) {
    if (kv.first == key) { kv.second = std::move(v); return; }
  }
  o.emplace_back(key, std::move(v));
  std::sort(o.begin(), o.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
}

}  // namespace dnix
