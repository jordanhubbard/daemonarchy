// srcref library: see srcref.h. Behavior is that of the Python it replaced (build/fetch/source_ref.py, tree_digest.py, go_modcache.py,
// unpack_upstream.py as of main 611080faad); the tree digests of every unpacked tree are identical.
#include "srcref.h"

#include <dirent.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <set>

namespace srcref {

// ======================================================================================================================================
// files and processes
// ======================================================================================================================================

std::string read_file(const std::string &path) {
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) throw Error("cannot read " + path + ": " + strerror(errno));
  std::string out;
  char buf[1 << 16];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  fclose(f);
  return out;
}

void write_file(const std::string &path, const std::string &data) {
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) throw Error("cannot write " + path + ": " + strerror(errno));
  if (!data.empty() && fwrite(data.data(), 1, data.size(), f) != data.size()) {
    fclose(f);
    throw Error("short write to " + path);
  }
  if (fclose(f) != 0) throw Error("cannot write " + path);
}

void make_dirs(const std::string &path) {
  if (path.empty()) return;
  std::string cur;
  size_t i = 0;
  while (i <= path.size()) {
    size_t j = path.find('/', i);
    if (j == std::string::npos) j = path.size();
    cur = path.substr(0, j);
    if (!cur.empty() && mkdir(cur.c_str(), 0777) != 0 && errno != EEXIST) throw Error("mkdir " + cur + ": " + strerror(errno));
    i = j + 1;
  }
}

void remove_tree(const std::string &path) {
  struct stat st;
  if (lstat(path.c_str(), &st) != 0) return;
  if (S_ISDIR(st.st_mode)) {
    DIR *d = opendir(path.c_str());
    if (d) {
      std::vector<std::string> names;
      while (dirent *e = readdir(d)) {
        std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
      }
      closedir(d);
      for (auto &n : names) remove_tree(path + "/" + n);
    }
    rmdir(path.c_str());
  } else {
    unlink(path.c_str());
  }
}

static std::string read_head(const std::string &path, size_t n) {
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) throw Error("cannot read " + path + ": " + strerror(errno));
  std::string b(n, '\0');
  b.resize(fread(&b[0], 1, n, f));
  fclose(f);
  return b;
}
static std::string basename_of(const std::string &p) {
  size_t i = p.rfind('/');
  return i == std::string::npos ? p : p.substr(i + 1);
}
static std::string join(const std::string &a, const std::string &b) { return a.empty() || a == "." ? b : a + "/" + b; }

int run_command(const std::vector<std::string> &argv, const std::string &cwd, std::string *output) {
  int pfd[2] = {-1, -1};
  if (output && pipe(pfd) != 0) throw Error("pipe failed");
  pid_t pid = fork();
  if (pid < 0) throw Error("fork failed");
  if (pid == 0) {
    if (output) {
      dup2(pfd[1], 1);
      dup2(pfd[1], 2);
      close(pfd[0]);
      close(pfd[1]);
    }
    if (!cwd.empty() && chdir(cwd.c_str()) != 0) _exit(126);
    std::vector<char *> av;
    for (auto &s : argv) av.push_back(const_cast<char *>(s.c_str()));
    av.push_back(nullptr);
    execvp(av[0], av.data());
    _exit(127);
  }
  if (output) {
    close(pfd[1]);
    char buf[4096];
    ssize_t n;
    while ((n = read(pfd[0], buf, sizeof buf)) > 0) output->append(buf, n);
    close(pfd[0]);
  }
  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

// ======================================================================================================================================
// ordering as Python orders str (code points, undecodable bytes as surrogates U+DC80..U+DCFF)
// ======================================================================================================================================

static std::u32string py_decode(const std::string &s) {
  std::u32string out;
  size_t i = 0, n = s.size();
  auto cont = [&](size_t k) { return k < n && ((unsigned char)s[k] & 0xC0) == 0x80; };
  while (i < n) {
    unsigned char c = s[i];
    if (c < 0x80) { out.push_back(c); i++; continue; }
    size_t len = 0;
    uint32_t cp = 0;
    if (c >= 0xC2 && c <= 0xDF && cont(i + 1)) { len = 2; cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); }
    else if (c >= 0xE0 && c <= 0xEF && cont(i + 1) && cont(i + 2)) {
      unsigned char c1 = s[i + 1];
      bool ok = !(c == 0xE0 && c1 < 0xA0) && !(c == 0xED && c1 > 0x9F);
      if (ok) { len = 3; cp = ((c & 0x0F) << 12) | ((c1 & 0x3F) << 6) | (s[i + 2] & 0x3F); }
    } else if (c >= 0xF0 && c <= 0xF4 && cont(i + 1) && cont(i + 2) && cont(i + 3)) {
      unsigned char c1 = s[i + 1];
      bool ok = !(c == 0xF0 && c1 < 0x90) && !(c == 0xF4 && c1 > 0x8F);
      if (ok) { len = 4; cp = ((c & 0x07) << 18) | ((c1 & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F); }
    }
    if (len) { out.push_back(cp); i += len; }
    else { out.push_back(0xDC00 + c); i++; }
  }
  return out;
}

bool py_less(const std::string &a, const std::string &b) {
  size_t n = std::min(a.size(), b.size()), i = 0;
  bool high = false;
  while (i < n && a[i] == b[i]) { if ((unsigned char)a[i] >= 0x80) high = true; i++; }
  if (i == n) return a.size() < b.size();
  unsigned char x = a[i], y = b[i];
  if (!high && x < 0x80 && y < 0x80) return x < y;
  return py_decode(a) < py_decode(b);
}

// ======================================================================================================================================
// JSON
// ======================================================================================================================================

const Json *Json::get(const std::string &k) const {
  if (type != Obj) return nullptr;
  for (auto &kv : o) if (kv.first == k) return &kv.second;
  return nullptr;
}
std::string Json::get_str(const std::string &k, const std::string &def) const {
  const Json *j = get(k);
  return j && j->type == Str ? j->s : def;
}
void Json::set(const std::string &k, Json v) {
  for (auto &kv : o) if (kv.first == k) { kv.second = std::move(v); return; }
  o.emplace_back(k, std::move(v));
}

namespace {
struct Parser {
  const std::string &t;
  size_t i = 0;
  explicit Parser(const std::string &text) : t(text) {}
  [[noreturn]] void fail(const char *m) { throw Error(std::string("JSON: ") + m + " at offset " + std::to_string(i)); }
  void ws() { while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\t' || t[i] == '\r')) i++; }
  static void utf8(std::string &o, uint32_t cp) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | cp >> 6); o += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += (char)(0xE0 | cp >> 12); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    else { o += (char)(0xF0 | cp >> 18); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
  }
  uint32_t hex4() {
    if (i + 4 > t.size()) fail("bad \\u escape");
    uint32_t v = 0;
    for (int k = 0; k < 4; k++) {
      char c = t[i++];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= c - '0';
      else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
      else fail("bad \\u escape");
    }
    return v;
  }
  std::string string() {
    i++;  // opening quote
    std::string o;
    while (true) {
      if (i >= t.size()) fail("unterminated string");
      char c = t[i++];
      if (c == '"') return o;
      if (c != '\\') { o += c; continue; }
      if (i >= t.size()) fail("bad escape");
      c = t[i++];
      switch (c) {
        case '"': o += '"'; break;
        case '\\': o += '\\'; break;
        case '/': o += '/'; break;
        case 'b': o += '\b'; break;
        case 'f': o += '\f'; break;
        case 'n': o += '\n'; break;
        case 'r': o += '\r'; break;
        case 't': o += '\t'; break;
        case 'u': {
          uint32_t cp = hex4();
          if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < t.size() && t[i] == '\\' && t[i + 1] == 'u') {
            size_t save = i;
            i += 2;
            uint32_t lo = hex4();
            if (lo >= 0xDC00 && lo < 0xE000) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            else i = save;
          }
          utf8(o, cp);
          break;
        }
        default: fail("bad escape");
      }
    }
  }
  Json value() {
    ws();
    if (i >= t.size()) fail("unexpected end");
    Json j;
    char c = t[i];
    if (c == '{') {
      j.type = Json::Obj;
      i++;
      ws();
      if (i < t.size() && t[i] == '}') { i++; return j; }
      while (true) {
        ws();
        if (i >= t.size() || t[i] != '"') fail("object key expected");
        std::string k = string();
        ws();
        if (i >= t.size() || t[i] != ':') fail("':' expected");
        i++;
        Json v = value();
        j.set(k, std::move(v));
        ws();
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == '}') { i++; return j; }
        fail("',' or '}' expected");
      }
    }
    if (c == '[') {
      j.type = Json::Arr;
      i++;
      ws();
      if (i < t.size() && t[i] == ']') { i++; return j; }
      while (true) {
        j.a.push_back(value());
        ws();
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == ']') { i++; return j; }
        fail("',' or ']' expected");
      }
    }
    if (c == '"') { j.type = Json::Str; j.s = string(); return j; }
    if (t.compare(i, 4, "true") == 0) { i += 4; j.type = Json::Bool; j.b = true; return j; }
    if (t.compare(i, 5, "false") == 0) { i += 5; j.type = Json::Bool; return j; }
    if (t.compare(i, 4, "null") == 0) { i += 4; return j; }
    size_t st = i;
    while (i < t.size() && (isdigit((unsigned char)t[i]) || strchr("+-.eE", t[i]))) i++;
    if (st == i) fail("value expected");
    j.type = Json::Num;
    j.s = t.substr(st, i - st);
    return j;
  }
};

void dump_str(std::string &o, const std::string &s) {
  static const char *hx = "0123456789abcdef";
  auto u = [&](uint32_t v) { o += "\\u"; o += hx[(v >> 12) & 15]; o += hx[(v >> 8) & 15]; o += hx[(v >> 4) & 15]; o += hx[v & 15]; };
  o += '"';
  for (char32_t cp : py_decode(s)) {
    if (cp == '"') o += "\\\"";
    else if (cp == '\\') o += "\\\\";
    else if (cp == '\n') o += "\\n";
    else if (cp == '\r') o += "\\r";
    else if (cp == '\t') o += "\\t";
    else if (cp == '\b') o += "\\b";
    else if (cp == '\f') o += "\\f";
    else if (cp >= 0x20 && cp <= 0x7E) o += (char)cp;
    else if (cp < 0x10000) u(cp);
    else { uint32_t v = cp - 0x10000; u(0xD800 + (v >> 10)); u(0xDC00 + (v & 0x3FF)); }
  }
  o += '"';
}

void dump_value(std::string &o, const Json &j, int indent, int level) {
  auto nl = [&](int l) { o += '\n'; o.append((size_t)indent * l, ' '); };
  switch (j.type) {
    case Json::Null: o += "null"; break;
    case Json::Bool: o += j.b ? "true" : "false"; break;
    case Json::Num: o += j.s; break;
    case Json::Str: dump_str(o, j.s); break;
    case Json::Arr:
      if (j.a.empty()) { o += "[]"; break; }
      o += '[';
      for (size_t k = 0; k < j.a.size(); k++) {
        if (k) o += ',';
        nl(level + 1);
        dump_value(o, j.a[k], indent, level + 1);
      }
      nl(level);
      o += ']';
      break;
    case Json::Obj:
      if (j.o.empty()) { o += "{}"; break; }
      o += '{';
      for (size_t k = 0; k < j.o.size(); k++) {
        if (k) o += ',';
        nl(level + 1);
        dump_str(o, j.o[k].first);
        o += ": ";
        dump_value(o, j.o[k].second, indent, level + 1);
      }
      nl(level);
      o += '}';
      break;
  }
}
}  // namespace

Json Json::parse(const std::string &text) {
  Parser p(text);
  Json j = p.value();
  p.ws();
  if (p.i != text.size()) p.fail("trailing data");
  return j;
}
std::string Json::dump(int indent) const {
  std::string o;
  dump_value(o, *this, indent, 0);
  return o;
}
Json read_json_file(const std::string &path) {
  try {
    return Json::parse(read_file(path));
  } catch (const Error &e) {
    throw Error(path + ": " + e.what());
  }
}

// ======================================================================================================================================
// SHA-256, CRC-32, base64
// ======================================================================================================================================

static const uint32_t K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

Sha256::Sha256() {
  static const uint32_t init[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  memcpy(h_, init, sizeof h_);
}
static inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
void Sha256::block(const uint8_t *p) {
  uint32_t w[64];
  for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
  for (int i = 0; i < 64; i++) {
    uint32_t t1 = h + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i];
    uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
  }
  h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d; h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
}
void Sha256::update(const void *data, size_t n) {
  const uint8_t *p = (const uint8_t *)data;
  total_ += n;
  if (fill_) {
    size_t k = std::min(n, 64 - fill_);
    memcpy(buf_ + fill_, p, k);
    fill_ += k; p += k; n -= k;
    if (fill_ == 64) { block(buf_); fill_ = 0; }
  }
  while (n >= 64) { block(p); p += 64; n -= 64; }
  if (n) { memcpy(buf_, p, n); fill_ = n; }
}
std::string Sha256::final_raw() {
  uint64_t bits = total_ * 8;
  uint8_t pad[72] = {0x80};
  size_t padlen = (fill_ < 56) ? 56 - fill_ : 120 - fill_;
  for (int i = 0; i < 8; i++) pad[padlen + i] = (uint8_t)(bits >> (56 - 8 * i));
  update(pad, padlen + 8);
  std::string out(32, 0);
  for (int i = 0; i < 8; i++) for (int k = 0; k < 4; k++) out[4 * i + k] = (char)(h_[i] >> (24 - 8 * k));
  return out;
}
std::string Sha256::final_hex() {
  static const char *hx = "0123456789abcdef";
  std::string raw = final_raw(), out;
  for (unsigned char c : raw) { out += hx[c >> 4]; out += hx[c & 15]; }
  return out;
}
std::string sha256_hex(const std::string &data) {
  Sha256 s;
  s.update(data.data(), data.size());
  return s.final_hex();
}
std::string sha256_file(const std::string &path) {
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) throw Error("cannot read " + path + ": " + strerror(errno));
  Sha256 s;
  std::vector<char> buf(1 << 20);
  size_t n;
  while ((n = fread(buf.data(), 1, buf.size(), f)) > 0) s.update(buf.data(), n);
  bool bad = ferror(f);
  fclose(f);
  if (bad) throw Error("read error on " + path);
  return s.final_hex();
}

uint32_t crc32(const std::string &data) {
  static uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    init = true;
  }
  uint32_t c = 0xFFFFFFFFu;
  for (unsigned char ch : data) c = table[(c ^ ch) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

static std::string base64(const std::string &in) {
  static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  size_t i = 0;
  for (; i + 2 < in.size(); i += 3) {
    uint32_t v = (uint8_t)in[i] << 16 | (uint8_t)in[i + 1] << 8 | (uint8_t)in[i + 2];
    o += t[v >> 18]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += t[v & 63];
  }
  if (i + 1 == in.size()) {
    uint32_t v = (uint8_t)in[i] << 16;
    o += t[v >> 18]; o += t[(v >> 12) & 63]; o += "==";
  } else if (i + 2 == in.size()) {
    uint32_t v = (uint8_t)in[i] << 16 | (uint8_t)in[i + 1] << 8;
    o += t[v >> 18]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += '=';
  }
  return o;
}

// ======================================================================================================================================
// tree digest
// ======================================================================================================================================

static void walk(const std::string &root, const std::string &rel, std::vector<std::string> &lines) {
  std::string dir = rel.empty() ? root : root + "/" + rel;
  DIR *d = opendir(dir.c_str());
  if (!d) throw Error("cannot read directory " + dir + ": " + strerror(errno));
  std::vector<std::string> names;
  while (dirent *e = readdir(d)) {
    std::string n = e->d_name;
    if (n != "." && n != "..") names.push_back(n);
  }
  closedir(d);
  for (auto &n : names) {
    std::string r = rel.empty() ? n : rel + "/" + n, p = root + "/" + r;
    struct stat ls, st;
    if (lstat(p.c_str(), &ls) != 0) throw Error("cannot stat " + p);
    // os.walk: an entry that is (or points at) a directory is a directory name, never a file; symlinked directories are not entered.
    bool is_dir = stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    if (is_dir) {
      if (n != ".git" && !S_ISLNK(ls.st_mode)) walk(root, r, lines);
      continue;
    }
    if (S_ISLNK(ls.st_mode)) {
      std::string target(ls.st_size > 0 ? (size_t)ls.st_size + 1 : 4096, '\0');
      ssize_t k = readlink(p.c_str(), &target[0], target.size());
      if (k < 0) throw Error("readlink " + p);
      target.resize(k);
      lines.push_back("l " + target + " " + r);
    } else {
      lines.push_back(std::string(access(p.c_str(), X_OK) == 0 ? "x " : "- ") + sha256_file(p) + " " + r);
    }
  }
}

std::string tree_digest(const std::string &root) {
  std::vector<std::string> lines;
  walk(root, "", lines);
  std::sort(lines.begin(), lines.end(), py_less);
  Sha256 s;
  for (auto &l : lines) { s.update(l.data(), l.size()); s.update("\n", 1); }
  if (lines.empty()) s.update("\n", 1);  // "\n".join([]) + "\n"
  return s.final_hex();
}

// ======================================================================================================================================
// SOURCE.json validation and the patch stage
// ======================================================================================================================================

static bool hex_n(const std::string &s, size_t n) {
  if (s.size() != n) return false;
  for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}
static std::string str_of(const Json *j) { return j && j->type == Json::Str ? j->s : ""; }

std::string host_arch() {
  std::string a;
  if (const char *e = getenv("SOURCE_REF_ARCH")) a = e;
  if (a.empty()) {
    struct utsname u;
    if (uname(&u) == 0) a = u.machine;
  }
  if (a == "x86_64" || a == "AMD64") return "amd64";
  if (a == "arm64") return "aarch64";
  return a;
}

std::string digest_for(const Json &d) {
  const Json *r = d.get("result_digest");
  if (!r) return "";
  if (r->type == Json::Obj) return str_of(r->get(host_arch()));
  return r->type == Json::Str ? r->s : "";
}

std::vector<std::string> problems(const Json &d) {
  std::vector<std::string> p;
  if (d.type != Json::Obj) return {"SOURCE.json must be an object"};
  std::string kind = d.get_str("kind");
  if (kind == "git") {
    if (str_of(d.get("url")).empty()) p.push_back("git: url missing");
    if (!hex_n(str_of(d.get("commit")), 40)) p.push_back("git: full 40-hex commit required");
  } else if (kind == "tarball") {
    if (str_of(d.get("url")).empty()) p.push_back("tarball: url missing");
    if (!hex_n(str_of(d.get("sha256")), 64)) p.push_back("tarball: sha256 required");
  } else if (kind == "file") {
    if (str_of(d.get("url")).empty()) p.push_back("file: url missing");
    if (!hex_n(str_of(d.get("sha256")), 64)) p.push_back("file: sha256 required");
    if (str_of(d.get("name")).empty()) p.push_back("file: name (the file name in the tree) required");
  } else if (kind == "files") {
    const Json *fl = d.get("files");
    if (!fl || fl->type != Json::Arr || fl->a.empty()) p.push_back("files: a non-empty list of {name, urls, sha256} required");
    if (fl && fl->type == Json::Arr) {
      for (auto &f : fl->a) {
        const Json *urls = f.type == Json::Obj ? f.get("urls") : nullptr;
        bool has_urls = urls && ((urls->type == Json::Arr && !urls->a.empty()) || (urls->type == Json::Str && !urls->s.empty()));
        if (f.type != Json::Obj || str_of(f.get("name")).empty() || !has_urls || !hex_n(str_of(f.get("sha256")), 64))
          p.push_back("files: every entry needs name, urls (mirrors, tried in order) and sha256: " + (f.type == Json::Obj && f.get("name") ? str_of(f.get("name")) : std::string("None")));
      }
    }
  } else if (kind == "command") {
    if (str_of(d.get("command")).empty()) p.push_back("command: name missing");
    if (!hex_n(str_of(d.get("sha256")), 64)) p.push_back("command: sha256 of the result tree required");
  } else {
    p.push_back("kind must be git, tarball, file, files or command");
  }
  const Json *pa = d.get("patches");
  if (!pa || pa->type != Json::Arr) p.push_back("patches: list required (may be empty)");
  const Json *r = d.get("result_digest");
  if (r && r->type == Json::Obj) {
    bool ok = !r->o.empty();
    for (auto &kv : r->o) if (kv.second.type != Json::Str || !hex_n(kv.second.s, 64)) ok = false;
    if (!ok) p.push_back("result_digest map: a sha256 per architecture required");
  } else if (!r || r->type != Json::Str || !hex_n(r->s, 64)) {
    p.push_back("result_digest required (tree_digest of the fetched and patched tree)");
  }
  return p;
}

static bool ends_with(const std::string &s, const std::string &suf) { return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0; }

static void find_orig(const std::string &root, const std::string &rel, std::set<std::string> &out) {
  std::string dir = rel.empty() ? root : root + "/" + rel;
  DIR *d = opendir(dir.c_str());
  if (!d) return;
  std::vector<std::string> names;
  while (dirent *e = readdir(d)) {
    std::string n = e->d_name;
    if (n != "." && n != "..") names.push_back(n);
  }
  closedir(d);
  for (auto &n : names) {
    std::string r = rel.empty() ? n : rel + "/" + n, p = root + "/" + r;
    struct stat ls, st;
    if (lstat(p.c_str(), &ls) != 0) continue;
    bool is_dir = stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    if (is_dir) { if (!S_ISLNK(ls.st_mode)) find_orig(root, r, out); }
    else if (ends_with(n, ".orig")) out.insert(r);
  }
}

static int patch_strip_of(const Json &d) {
  const Json *s = d.get("patch_strip");
  return s && s->type == Json::Num ? atoi(s->s.c_str()) : 1;
}

static std::string absolute(const std::string &p) {
  if (!p.empty() && p[0] == '/') return p;
  char cwd[4096];
  return std::string(getcwd(cwd, sizeof cwd) ? cwd : ".") + "/" + p;
}

void apply_patch(const std::string &dest, const std::string &file, int strip) {  // patch(1) runs in dest: the patch path must not depend on it
  std::string out;
  int rc = run_command({"patch", "-s", "-p" + std::to_string(strip), "-i", absolute(file)}, dest, &out);
  if (rc != 0) throw Error("patch " + file + " failed (" + std::to_string(rc) + ") in " + dest + ":\n" + out);
}

void finish_tree(const Json &d, const std::string &dest, const std::string &pkgdir) {
  auto bad = problems(d);
  if (!bad.empty()) {
    std::string m = "SOURCE.json: ";
    for (size_t i = 0; i < bad.size(); i++) m += (i ? "; " : "") + bad[i];
    throw Error(m);
  }
  make_dirs(dest);
  std::set<std::string> before;
  find_orig(dest, "", before);
  std::vector<std::string> pf;
  for (auto &p : d.get("patches")->a) pf.push_back(p.s);
  if (const Json *ap = d.get("arch_patches")) if (const Json *l = ap->get(host_arch())) for (auto &p : l->a) pf.push_back(p.s);
  for (auto &f : pf) apply_patch(dest, join(pkgdir, f), patch_strip_of(d));
  if (const Json *del = d.get("delete"))  // files removed after patching (test data whose non-ASCII name Bazel cannot read under a C locale)
    for (auto &r : del->a) if (unlink(join(dest, r.s).c_str()) != 0) throw Error("delete " + r.s + ": " + strerror(errno));
  std::set<std::string> after;
  find_orig(dest, "", after);
  for (auto &r : after) if (!before.count(r)) unlink(join(dest, r).c_str());  // backups patch(1) made are not part of the tree
  std::string got = tree_digest(dest), want = digest_for(d);
  if (got != want) throw Error("result_digest " + got + " != " + want);
}

// ======================================================================================================================================
// lzip (.lz): LZMA1 decoder written from the LZMA specification; the member trailer is checked like the Python it replaced
// ======================================================================================================================================

namespace {
struct RangeDecoder {
  const uint8_t *p, *end;
  uint32_t range = 0xFFFFFFFFu, code = 0;
  RangeDecoder(const uint8_t *b, const uint8_t *e) : p(b), end(e) {
    if (end - p < 5 || p[0] != 0) throw Error("lzip: corrupt LZMA stream start");
    for (int i = 1; i < 5; i++) code = code << 8 | p[i];
    p += 5;
  }
  void normalize() {
    if (range < (1u << 24)) {
      if (p >= end) throw Error("truncated lzip member");
      range <<= 8;
      code = code << 8 | *p++;
    }
  }
  unsigned bit(uint16_t &prob) {
    uint32_t bound = (range >> 11) * prob;
    unsigned r;
    if (code < bound) { range = bound; prob += (2048 - prob) >> 5; r = 0; }
    else { range -= bound; code -= bound; prob -= prob >> 5; r = 1; }
    normalize();
    return r;
  }
  uint32_t direct(int n) {
    uint32_t res = 0;
    while (n--) {
      range >>= 1;
      code -= range;
      uint32_t t = 0 - (code >> 31);
      code += range & t;
      if (code == range) throw Error("lzip: corrupt stream");
      normalize();
      res = (res << 1) + (t + 1);
    }
    return res;
  }
  unsigned tree(uint16_t *probs, int bits) {
    unsigned m = 1;
    for (int i = 0; i < bits; i++) m = (m << 1) + bit(probs[m]);
    return m - (1u << bits);
  }
  unsigned rtree(uint16_t *probs, int bits) {
    unsigned m = 1, sym = 0;
    for (int i = 0; i < bits; i++) {
      unsigned b = bit(probs[m]);
      m = (m << 1) + b;
      sym |= b << i;
    }
    return sym;
  }
};

struct LenDecoder {
  uint16_t choice = 1024, choice2 = 1024, low[16][8], mid[16][8], high[256];
  LenDecoder() {
    for (auto &r : low) for (auto &x : r) x = 1024;
    for (auto &r : mid) for (auto &x : r) x = 1024;
    for (auto &x : high) x = 1024;
  }
  unsigned decode(RangeDecoder &rc, unsigned pos_state) {
    if (rc.bit(choice) == 0) return rc.tree(low[pos_state], 3);
    if (rc.bit(choice2) == 0) return 8 + rc.tree(mid[pos_state], 3);
    return 16 + rc.tree(high, 8);
  }
};

// Decodes one member's LZMA stream (lc=3 lp=0 pb=2, ends with the end marker); returns the offset one past the stream.
size_t lzma_decode(const uint8_t *in, size_t n, std::string &out) {
  const int lc = 3;
  RangeDecoder rc(in, in + n);
  std::vector<uint16_t> lit(0x300u << lc, 1024);
  uint16_t is_match[12][16], is_rep[12], g0[12], g1[12], g2[12], rep0long[12][16], slot[4][64], spec[115], align[16];
  auto init = [](uint16_t *a, size_t k) { for (size_t i = 0; i < k; i++) a[i] = 1024; };
  init(&is_match[0][0], 12 * 16); init(is_rep, 12); init(g0, 12); init(g1, 12); init(g2, 12); init(&rep0long[0][0], 12 * 16);
  init(&slot[0][0], 4 * 64); init(spec, 115); init(align, 16);
  LenDecoder len_dec, rep_len_dec;
  unsigned state = 0;
  uint32_t rep0 = 0, rep1 = 0, rep2 = 0, rep3 = 0;
  const size_t base = out.size();
  while (true) {
    size_t pos = out.size() - base;
    unsigned ps = pos & 3;
    if (rc.bit(is_match[state][ps]) == 0) {
      unsigned prev = pos ? (uint8_t)out.back() : 0;
      uint16_t *probs = &lit[0x300u * (prev >> (8 - lc))];
      unsigned sym = 1;
      if (state >= 7) {
        if (rep0 >= pos) throw Error("lzip: corrupt stream");
        unsigned match = (uint8_t)out[out.size() - rep0 - 1];
        do {
          unsigned mb = (match >> 7) & 1;
          match <<= 1;
          unsigned b = rc.bit(probs[((1 + mb) << 8) + sym]);
          sym = (sym << 1) | b;
          if (mb != b) break;
        } while (sym < 0x100);
      }
      while (sym < 0x100) sym = (sym << 1) | rc.bit(probs[sym]);
      out.push_back((char)sym);
      state = state < 4 ? 0 : (state < 10 ? state - 3 : state - 6);
      continue;
    }
    unsigned len;
    if (rc.bit(is_rep[state])) {
      if (pos == 0) throw Error("lzip: corrupt stream");
      if (rc.bit(g0[state]) == 0) {
        if (rc.bit(rep0long[state][ps]) == 0) {
          if (rep0 >= pos) throw Error("lzip: corrupt stream");
          state = state < 7 ? 9 : 11;
          out.push_back(out[out.size() - rep0 - 1]);
          continue;
        }
      } else {
        uint32_t dist;
        if (rc.bit(g1[state]) == 0) dist = rep1;
        else {
          if (rc.bit(g2[state]) == 0) dist = rep2;
          else { dist = rep3; rep3 = rep2; }
          rep2 = rep1;
        }
        rep1 = rep0;
        rep0 = dist;
      }
      len = rep_len_dec.decode(rc, ps);
      state = state < 7 ? 8 : 11;
    } else {
      rep3 = rep2; rep2 = rep1; rep1 = rep0;
      len = len_dec.decode(rc, ps);
      state = state < 7 ? 7 : 10;
      unsigned ls = len < 4 ? len : 3;
      unsigned s = rc.tree(slot[ls], 6);
      if (s < 4) rep0 = s;
      else {
        unsigned nd = (s >> 1) - 1;
        uint32_t dist = (2 | (s & 1)) << nd;
        if (s < 14) dist += rc.rtree(spec + dist - s, nd);
        else { dist += rc.direct(nd - 4) << 4; dist += rc.rtree(align, 4); }
        rep0 = dist;
      }
      if (rep0 == 0xFFFFFFFFu) break;  // end marker
    }
    len += 2;
    if (rep0 >= pos) throw Error("lzip: corrupt stream");
    size_t from = out.size() - rep0 - 1;
    for (unsigned i = 0; i < len; i++) out.push_back(out[from + i]);
  }
  return (size_t)(rc.p - in);
}
}  // namespace

std::string lzip_decompress(const std::string &data) {
  std::string out;
  size_t off = 0;
  auto u = [&](size_t at, int bytes) { uint64_t v = 0; for (int i = bytes - 1; i >= 0; i--) v = v << 8 | (uint8_t)data[at + i]; return v; };
  while (off < data.size()) {
    if (data.size() - off < 6 + 20 || data.compare(off, 4, "LZIP") != 0 || data[off + 4] != 1) throw Error("not an lzip member");
    std::string chunk;
    size_t used = lzma_decode((const uint8_t *)data.data() + off + 6, data.size() - off - 6, chunk);
    size_t t = off + 6 + used;
    if (data.size() - t < 20) throw Error("lzip trailer missing");
    if (u(t, 4) != crc32(chunk) || u(t + 4, 8) != chunk.size()) throw Error("lzip member CRC or size mismatch");
    out += chunk;
    off = t + 20;
  }
  return out;
}

std::string sniff_archive(const std::string &d) {
  auto starts = [&](const char *m, size_t n) { return d.size() >= n && memcmp(d.data(), m, n) == 0; };
  if (starts("\x1f\x8b", 2)) return "tar.gz";
  if (starts("\xfd" "7zXZ\0", 6)) return "tar.xz";
  if (starts("BZh", 3)) return "tar.bz2";
  if (starts("\x28\xb5\x2f\xfd", 4)) return "tar.zst";
  if (starts("LZIP", 4)) return "tar.lz";
  if (starts("PK\3\4", 4)) return "zip";
  return "tar";
}

// ======================================================================================================================================
// zip reading with a small inflate (RFC 1951), for the Go module zips
// ======================================================================================================================================

namespace {
struct Bits {
  const uint8_t *p, *end;
  uint32_t bitbuf = 0;
  int bitcnt = 0;
  int need(int n) {
    uint32_t v = bitbuf;
    while (bitcnt < n) {
      if (p >= end) throw Error("zip: truncated deflate stream");
      v |= (uint32_t)*p++ << bitcnt;
      bitcnt += 8;
    }
    bitbuf = v >> n;
    bitcnt -= n;
    return (int)(v & ((1u << n) - 1));
  }
};
struct Huff {
  short count[16], symbol[288];
  void build(const short *len, int n) {
    memset(count, 0, sizeof count);
    for (int i = 0; i < n; i++) count[len[i]]++;
    short offs[16];
    offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + count[i];
    for (int i = 0; i < n; i++) if (len[i]) symbol[offs[len[i]]++] = i;
  }
  int decode(Bits &b) const {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l <= 15; l++) {
      code |= b.need(1);
      int c = count[l];
      if (code - c < first) return symbol[index + (code - first)];
      index += c;
      first += c;
      first <<= 1;
      code <<= 1;
    }
    throw Error("zip: bad huffman code");
  }
};
}  // namespace

std::string inflate_raw(const std::string &in, size_t out_size) {
  static const short lbase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static const short lext[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const short dbase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  static const short dext[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
  Bits b{(const uint8_t *)in.data(), (const uint8_t *)in.data() + in.size()};
  std::string out;
  out.reserve(out_size);
  int last;
  do {
    last = b.need(1);
    int type = b.need(2);
    if (type == 0) {
      b.bitbuf = 0;
      b.bitcnt = 0;
      if (b.end - b.p < 4) throw Error("zip: truncated stored block");
      unsigned len = b.p[0] | b.p[1] << 8, nlen = b.p[2] | b.p[3] << 8;
      b.p += 4;
      if ((len ^ 0xFFFF) != nlen || (size_t)(b.end - b.p) < len) throw Error("zip: bad stored block");
      out.append((const char *)b.p, len);
      b.p += len;
    } else if (type == 1 || type == 2) {
      Huff lit, dist;
      short lengths[320];
      if (type == 1) {
        int i = 0;
        for (; i < 144; i++) lengths[i] = 8;
        for (; i < 256; i++) lengths[i] = 9;
        for (; i < 280; i++) lengths[i] = 7;
        for (; i < 288; i++) lengths[i] = 8;
        lit.build(lengths, 288);
        for (i = 0; i < 30; i++) lengths[i] = 5;
        dist.build(lengths, 30);
      } else {
        int nlen = b.need(5) + 257, ndist = b.need(5) + 1, ncode = b.need(4) + 4;
        static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        if (nlen > 286 || ndist > 30) throw Error("zip: bad dynamic block");
        int i = 0;
        for (; i < ncode; i++) lengths[order[i]] = b.need(3);
        for (; i < 19; i++) lengths[order[i]] = 0;
        Huff lencode;
        lencode.build(lengths, 19);
        int idx = 0;
        while (idx < nlen + ndist) {
          int sym = lencode.decode(b);
          if (sym < 16) lengths[idx++] = sym;
          else {
            int len = 0, rep;
            if (sym == 16) { if (idx == 0) throw Error("zip: bad lengths"); len = lengths[idx - 1]; rep = 3 + b.need(2); }
            else if (sym == 17) rep = 3 + b.need(3);
            else rep = 11 + b.need(7);
            if (idx + rep > nlen + ndist) throw Error("zip: bad lengths");
            while (rep--) lengths[idx++] = len;
          }
        }
        lit.build(lengths, nlen);
        dist.build(lengths + nlen, ndist);
      }
      while (true) {
        int sym = lit.decode(b);
        if (sym < 256) out.push_back((char)sym);
        else if (sym == 256) break;
        else {
          sym -= 257;
          if (sym >= 29) throw Error("zip: bad length symbol");
          int len = lbase[sym] + b.need(lext[sym]);
          int ds = dist.decode(b);
          if (ds >= 30) throw Error("zip: bad distance symbol");
          size_t dd = dbase[ds] + b.need(dext[ds]);
          if (dd > out.size()) throw Error("zip: distance too far back");
          size_t from = out.size() - dd;
          for (int i = 0; i < len; i++) out.push_back(out[from + i]);
        }
      }
    } else {
      throw Error("zip: bad block type");
    }
  } while (!last);
  return out;
}

std::vector<ZipEntry> read_zip(const std::string &z) {
  auto u = [&](size_t at, int bytes) -> uint64_t {
    if (at + bytes > z.size()) throw Error("zip: truncated");
    uint64_t v = 0;
    for (int i = bytes - 1; i >= 0; i--) v = v << 8 | (uint8_t)z[at + i];
    return v;
  };
  if (z.size() < 22) throw Error("zip: too short");
  size_t eocd = std::string::npos;
  for (size_t i = z.size() - 22 + 1; i-- > 0 && z.size() - i <= 22 + 65535;)
    if (u(i, 4) == 0x06054b50) { eocd = i; break; }
  if (eocd == std::string::npos) throw Error("zip: no end of central directory");
  size_t n = u(eocd + 10, 2), cd = u(eocd + 16, 4);
  std::vector<ZipEntry> out;
  for (size_t k = 0; k < n; k++) {
    if (u(cd, 4) != 0x02014b50) throw Error("zip: bad central directory");
    unsigned method = u(cd + 10, 2);
    uint32_t crc = u(cd + 16, 4);
    size_t csize = u(cd + 20, 4), usize = u(cd + 24, 4), nlen = u(cd + 28, 2), elen = u(cd + 30, 2), clen = u(cd + 32, 2), lho = u(cd + 42, 4);
    ZipEntry e;
    e.name = z.substr(cd + 46, nlen);
    cd += 46 + nlen + elen + clen;
    if (!e.name.empty() && e.name.back() == '/') continue;
    if (u(lho, 4) != 0x04034b50) throw Error("zip: bad local header");
    size_t start = lho + 30 + u(lho + 26, 2) + u(lho + 28, 2);
    if (start + csize > z.size()) throw Error("zip: truncated entry " + e.name);
    std::string raw = z.substr(start, csize);
    if (method == 0) e.data = raw;
    else if (method == 8) e.data = inflate_raw(raw, usize);
    else throw Error("zip: unsupported compression in " + e.name);
    if (e.data.size() != usize || crc32(e.data) != crc) throw Error("zip: CRC mismatch in " + e.name);
    out.push_back(std::move(e));
  }
  return out;
}

// ======================================================================================================================================
// Go module cache
// ======================================================================================================================================

std::string go_escape(const std::string &s) {
  std::string o;
  for (char c : s) {
    if (c >= 'A' && c <= 'Z') { o += '!'; o += (char)(c - 'A' + 'a'); }
    else o += c;
  }
  return o;
}

std::string go_h1(std::vector<std::pair<std::string, std::string>> files) {
  std::sort(files.begin(), files.end(), [](const auto &a, const auto &b) { return a.first == b.first ? a.second < b.second : py_less(a.first, b.first); });
  std::string summary;
  for (auto &f : files) summary += sha256_hex(f.second) + "  " + f.first + "\n";
  Sha256 h;
  h.update(summary.data(), summary.size());
  return "h1:" + base64(h.final_raw());
}

void verify_go_modcache(const std::string &gosum, const std::string &modcache) {
  std::map<std::pair<std::string, std::string>, std::map<std::string, std::string>> mods;
  std::string text = read_file(gosum);
  size_t i = 0;
  while (i <= text.size()) {
    size_t j = text.find('\n', i);
    if (j == std::string::npos) j = text.size();
    std::vector<std::string> f;
    std::string line = text.substr(i, j - i), cur;
    for (char c : line) {
      if (c == ' ' || c == '\t' || c == '\r') { if (!cur.empty()) f.push_back(cur); cur.clear(); }
      else cur += c;
    }
    if (!cur.empty()) f.push_back(cur);
    i = j + 1;
    if (f.size() != 3) continue;
    if (ends_with(f[1], "/go.mod")) mods[{f[0], f[1].substr(0, f[1].size() - 7)}]["mod"] = f[2];
    else mods[{f[0], f[1]}]["zip"] = f[2];
  }
  for (auto &kv : mods) {
    auto &m = kv.first.first;
    auto &v = kv.first.second;
    if (!kv.second.count("mod")) throw Error("go.sum has no go.mod hash for " + m + " " + v);
    std::string base = modcache + "/" + go_escape(m) + "/@v/" + v;  // the file name carries the plain version, the URL the escaped one
    if (go_h1({{"go.mod", read_file(base + ".mod")}}) != kv.second["mod"]) throw Error("go.mod hash mismatch for " + m + " " + v);
    if (kv.second.count("zip")) {
      std::vector<std::pair<std::string, std::string>> files;
      for (auto &e : read_zip(read_file(base + ".zip"))) files.emplace_back(e.name, e.data);
      if (go_h1(files) != kv.second["zip"]) throw Error("zip hash mismatch for " + m + " " + v);
    }
  }
}

// ======================================================================================================================================
// import (unpack_upstream.py): an upstream tarball unpacked in tree, pre-patched, with SOURCE.json and provenance
// ======================================================================================================================================

namespace {
const std::set<std::string> kBuildFiles = {"BUILD", "BUILD.bazel", "WORKSPACE", "WORKSPACE.bazel", "WORKSPACE.bzlmod", "MODULE.bazel", "MODULE.bazel.lock", ".bazelignore", ".bazelrc", ".bazelversion"};

void collect(const std::string &root, const std::string &rel, const std::function<bool(const std::string &)> &pick, std::vector<std::string> &out) {
  std::string dir = rel.empty() ? root : root + "/" + rel;
  DIR *d = opendir(dir.c_str());
  if (!d) return;
  std::vector<std::string> names;
  while (dirent *e = readdir(d)) {
    std::string n = e->d_name;
    if (n != "." && n != "..") names.push_back(n);
  }
  closedir(d);
  for (auto &n : names) {
    std::string r = rel.empty() ? n : rel + "/" + n, p = root + "/" + r;
    struct stat ls, st;
    if (lstat(p.c_str(), &ls) != 0) continue;
    bool is_dir = stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    if (is_dir) { if (!S_ISLNK(ls.st_mode)) collect(root, r, pick, out); }
    else if (pick(n)) out.push_back(r);
  }
}

std::vector<std::string> drop_build_files(const std::string &src) {
  std::vector<std::string> found;
  collect(src, "", [](const std::string &n) { return kBuildFiles.count(n) > 0; }, found);
  for (auto &r : found) unlink((src + "/" + r).c_str());
  std::sort(found.begin(), found.end(), py_less);
  return found;
}

void write_meta(const std::string &dest, const std::string &prov_dir, const Json &meta, const std::vector<std::pair<std::string, Json>> &extra) {
  write_file(dest + "/SOURCE.json", meta.dump(1) + "\n");
  std::string name = dest;
  for (auto &c : name) if (c == '/') c = '_';
  std::string prov = prov_dir + "/" + name + ".json";
  make_dirs(prov_dir);
  Json old = Json::object();
  struct stat st;
  if (stat(prov.c_str(), &st) == 0) old = read_json_file(prov);
  for (auto &kv : extra) old.set(kv.first, kv.second);
  old.set("result_digest", *meta.get("result_digest"));
  const Json *dr = meta.get("dropped_build_files");
  old.set("dropped_build_files", dr ? *dr : Json::array());
  write_file(prov, old.dump(1) + "\n");
}

Json str_list(const std::vector<std::string> &v) {
  Json a = Json::array();
  for (auto &s : v) a.a.push_back(Json::str(s));
  return a;
}

int do_normalize(const std::string &dest, const std::string &prov_dir) {
  Json meta = read_json_file(dest + "/SOURCE.json");
  std::string vendored = meta.get_str("vendored", "src");
  std::string src = dest + "/" + vendored;
  std::set<std::string> all;
  if (const Json *old = meta.get("dropped_build_files")) for (auto &x : old->a) all.insert(x.s);
  for (auto &x : drop_build_files(src)) all.insert(x);
  std::vector<std::string> v(all.begin(), all.end());
  std::sort(v.begin(), v.end(), py_less);
  meta.set("dropped_build_files", str_list(v));
  meta.set("result_digest", Json::str(tree_digest(src)));
  write_meta(dest, prov_dir, meta, {});
  std::cout << dest << " " << meta.get_str("result_digest") << " " << v.size() << "\n";
  return 0;
}
}  // namespace

static std::string make_temp_dir(const std::string &parent) {
  make_dirs(parent);
  std::string t = parent + "/.srcref-XXXXXX";
  std::vector<char> b(t.begin(), t.end());
  b.push_back(0);
  if (!mkdtemp(b.data())) throw Error("mkdtemp in " + parent + ": " + strerror(errno));
  return b.data();
}

static int do_import(const std::vector<std::string> &args) {
  std::string dest, url, sha, strip, version, license, origin, from_file, normalize, prov_dir = "build/fetch/provenance/upstream";
  bool have_strip = false;
  int patch_strip = 0;
  std::vector<std::string> patches;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string &a = args[i];
    auto val = [&]() -> const std::string & {
      if (i + 1 >= args.size()) throw Error("missing value for " + a);
      return args[++i];
    };
    if (a == "--dest") dest = val();
    else if (a == "--url") url = val();
    else if (a == "--sha256") sha = val();
    else if (a == "--strip-prefix") { strip = val(); have_strip = true; }
    else if (a == "--patch") patches.push_back(val());
    else if (a == "--patch-strip") patch_strip = atoi(val().c_str());
    else if (a == "--version") version = val();
    else if (a == "--license") license = val();
    else if (a == "--origin") origin = val();
    else if (a == "--from-file") from_file = val();
    else if (a == "--normalize") normalize = val();
    else if (a == "--provenance-dir") prov_dir = val();
    else throw Error("unknown argument " + a);
  }
  if (!normalize.empty()) return do_normalize(normalize, prov_dir);
  if (dest.empty() || url.empty() || sha.empty()) throw Error("--dest, --url and --sha256 are required");
  std::string src = dest + "/src";
  struct stat st;
  if (stat(src.c_str(), &st) == 0) throw Error(src + " exists");
  std::string tmp = make_temp_dir(dest);
  std::string archive = tmp + "/archive";
  if (!from_file.empty()) write_file(archive, read_file(from_file));
  else {
    std::string out;
    if (run_command({"curl", "-fsSL", "-o", archive, url}, "", &out) != 0) throw Error("download of " + url + " failed:\n" + out);
  }
  std::string got = sha256_file(archive);
  if (got != sha) throw Error("sha256 " + got + " != " + sha);
  std::string tar_in = archive;
  if (sniff_archive(read_head(archive, 8)) == "tar.lz") {  // lzip is not understood by every tar
    write_file(archive + ".tar", lzip_decompress(read_file(archive)));
    tar_in = archive + ".tar";
  }
  std::string unp = tmp + "/unpacked";
  make_dirs(unp);
  std::string out;
  if (run_command({"tar", "-xf", tar_in, "-C", unp}, "", &out) != 0) {
    // FreeBSD tar reads zip; GNU tar does not
    std::string zout;
    if (sniff_archive(read_head(archive, 8)) != "zip" || run_command({"unzip", "-q", "-o", archive, "-d", unp}, "", &zout) > 1)  // 1: warnings only
      throw Error("tar failed:\n" + out);
  }
  unlink(archive.c_str());
  unlink((archive + ".tar").c_str());
  std::string top = strip;
  if (!have_strip) {
    std::vector<std::string> ents;
    if (DIR *d = opendir(unp.c_str())) {
      while (dirent *e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) ents.push_back(e->d_name);
      closedir(d);
    }
    top = ents.size() == 1 ? ents[0] : "";
  }
  std::string from = top.empty() ? unp : unp + "/" + top;
  if (rename(from.c_str(), src.c_str()) != 0) throw Error("cannot move " + from + " to " + src + ": " + strerror(errno));
  remove_tree(tmp);
  std::string pdir = dest + "/patches";
  std::vector<std::string> names;
  for (auto &p : patches) {
    make_dirs(pdir);
    std::string target = pdir + "/" + basename_of(p);
    write_file(target, read_file(p));
    names.push_back("patches/" + basename_of(p));
    apply_patch(src, target, patch_strip);
  }
  std::vector<std::string> origs;
  collect(src, "", [](const std::string &n) { return ends_with(n, ".orig"); }, origs);
  for (auto &r : origs) unlink((src + "/" + r).c_str());
  auto dropped = drop_build_files(src);
  Json meta = Json::object();
  meta.set("kind", Json::str("tarball"));
  meta.set("url", Json::str(url));
  meta.set("sha256", Json::str(sha));
  meta.set("strip_prefix", Json::str(top));
  meta.set("version", Json::str(version));
  meta.set("license", Json::str(license));
  meta.set("origin", Json::str(origin));
  meta.set("vendored", Json::str("src"));
  meta.set("patch_strip", Json::num(patch_strip));
  meta.set("patches", str_list(names));
  meta.set("dropped_build_files", str_list(dropped));
  meta.set("result_digest", Json::str(tree_digest(src)));
  write_meta(dest, prov_dir, meta,
             {{"url", Json::str(url)}, {"version", Json::str(version)}, {"license", Json::str(license)}, {"origin", Json::str(origin)}, {"package", Json::str("//" + dest)},
              {"tarball_sha256", Json::str(sha)}, {"imported_patches", str_list(names)}});
  std::cout << dest << " " << meta.get_str("result_digest") << "\n";
  return 0;
}

// ---- reproducible tar (bazel_archive) ----
namespace {

class ReproTar {
 public:
  explicit ReproTar(const std::string &path) : path_(path), f_(fopen(path.c_str(), "wb")) {
    if (!f_) throw Error("cannot write " + path);
  }
  ~ReproTar() {
    if (f_) fclose(f_);
  }

  // Everything below root/rel, and rel itself.
  void add(const std::string &root, const std::string &rel, const std::set<std::string> &exclude) {
    if (exclude.count(rel)) return;
    std::string p = root + "/" + rel;
    struct stat st;
    if (lstat(p.c_str(), &st) != 0) throw Error("cannot stat " + p);
    if (S_ISDIR(st.st_mode)) {
      entry(rel + "/", 0755, '5', "", 0);
      DIR *d = opendir(p.c_str());
      if (!d) throw Error("cannot open " + p);
      std::vector<std::string> names;
      while (struct dirent *e = readdir(d)) {
        std::string n = e->d_name;
        if (n != "." && n != "..") names.push_back(n);
      }
      closedir(d);
      std::sort(names.begin(), names.end());
      for (auto &n : names) add(root, rel + "/" + n, exclude);
    } else if (S_ISLNK(st.st_mode)) {
      std::string target(static_cast<size_t>(st.st_size) + 4096, '\0');
      ssize_t k = readlink(p.c_str(), &target[0], target.size());
      if (k < 0) throw Error("readlink " + p);
      target.resize(static_cast<size_t>(k));
      entry(rel, 0777, '2', target, 0);
    } else if (S_ISREG(st.st_mode)) {
      unsigned mode = (st.st_mode & 0111) ? 0755 : 0644;
      if (st.st_nlink > 1) {
        auto first = links_.emplace(std::make_pair(st.st_dev, st.st_ino), rel);
        if (!first.second) {
          entry(rel, mode, '1', first.first->second, 0);
          return;
        }
      }
      entry(rel, mode, '0', "", static_cast<unsigned long long>(st.st_size));
      copy(p, static_cast<unsigned long long>(st.st_size));
    } else {
      throw Error("not a file, directory or symbolic link: " + p);
    }
  }

  void close() {
    put(std::string(1024, '\0'));
    if (fclose(f_) != 0) {
      f_ = nullptr;
      throw Error("cannot close " + path_);
    }
    f_ = nullptr;
  }

 private:
  void put(const std::string &bytes) {
    if (!bytes.empty() && fwrite(bytes.data(), 1, bytes.size(), f_) != bytes.size()) throw Error("write failed: " + path_);
  }
  void pad(unsigned long long size) {
    if (size % 512) put(std::string(512 - size % 512, '\0'));
  }
  void copy(const std::string &p, unsigned long long size) {
    FILE *in = fopen(p.c_str(), "rb");
    if (!in) throw Error("cannot read " + p);
    std::string buf(1 << 16, '\0');
    unsigned long long done = 0;
    while (size_t n = fread(&buf[0], 1, buf.size(), in)) {
      done += n;
      put(buf.substr(0, n));
    }
    fclose(in);
    if (done != size) throw Error("changed while being archived: " + p);
    pad(size);
  }
  void header(const std::string &name, unsigned mode, unsigned long long size, char type, const std::string &link) {
    std::string h(512, '\0');
    auto at = [&](size_t off, size_t len, const std::string &v) { h.replace(off, std::min(len, v.size()), v.substr(0, len)); };
    auto oct = [&](size_t off, size_t len, unsigned long long v) {
      char b[32];
      snprintf(b, sizeof b, "%0*llo", static_cast<int>(len - 1), v);
      at(off, len - 1, b);
    };
    at(0, 100, name);
    oct(100, 8, mode);
    oct(108, 8, 0);   // uid
    oct(116, 8, 0);   // gid
    oct(124, 12, size);
    oct(136, 12, 0);  // mtime
    at(148, 8, "        ");
    h[156] = type;
    at(157, 100, link);
    at(257, 8, std::string("ustar\0" "00", 8));
    unsigned sum = 0;
    for (unsigned char c : h) sum += c;
    char b[16];
    snprintf(b, sizeof b, "%06o", sum);
    h.replace(148, 7, std::string(b) + '\0');
    put(h);
  }
  static std::string record(const std::string &k, const std::string &v) {
    size_t body = k.size() + v.size() + 3, n = body;
    while (n != body + std::to_string(n).size()) n = body + std::to_string(n).size();
    return std::to_string(n) + " " + k + "=" + v + "\n";
  }
  void entry(const std::string &name, unsigned mode, char type, const std::string &link, unsigned long long size) {
    std::string pax;
    if (name.size() > 100) pax += record("path", name);
    if (link.size() > 100) pax += record("linkpath", link);
    if (size >= (1ULL << 33)) pax += record("size", std::to_string(size));
    if (!pax.empty()) {
      header("././@PaxHeader", 0644, pax.size(), 'x', "");
      put(pax);
      pad(pax.size());
    }
    header(name, mode, size >= (1ULL << 33) ? 0 : size, type, link);
  }

  std::string path_;
  FILE *f_;
  std::map<std::pair<dev_t, ino_t>, std::string> links_;
};

}  // namespace

void write_archive(const std::string &out, const std::string &root, const std::vector<std::string> &members, const std::set<std::string> &exclude) {
  ReproTar tar(out);
  std::vector<std::string> sorted = members;
  std::sort(sorted.begin(), sorted.end());
  for (auto &m : sorted) tar.add(root, m, exclude);
  tar.close();
}

// ======================================================================================================================================
// command line
// ======================================================================================================================================

static const char *kUsage =
    "usage: srcref check SOURCE.json                    exit 1 with the reasons when a required field is missing\n"
    "       srcref finish SOURCE.json DEST PKGDIR       patch, delete, drop backups and verify result_digest of the tree in DEST\n"
    "       srcref digest DIR                           print the tree digest\n"
    "       srcref archive OUT.tar ROOT EXCLUDE... -- MEMBER...   reproducible tar of the members (paths below ROOT)\n"
    "       srcref arch                                 the host architecture (amd64 or aarch64; SOURCE_REF_ARCH overrides)\n"
    "       srcref magic FILE                           archive type: tar.gz tar.xz tar.bz2 tar.zst tar.lz tar zip\n"
    "       srcref unlz IN OUT                          decode an lzip file\n"
    "       srcref gomod GO_SUM MODCACHE                verify a Go module cache against go.sum\n"
    "       srcref import --dest D --url U --sha256 H [--from-file F] [--strip-prefix P] [--patch F]... [--patch-strip N]\n"
    "                     [--version V] [--license L] [--origin O] [--provenance-dir DIR]   unpack an upstream tarball in tree\n"
    "       srcref import --normalize D                 drop upstream Bazel files from the unpacked D and refresh its digest\n";

int cli_main(int argc, char **argv) {
  try {
    // `bazel run` starts in the runfiles tree; the import mode works on the checkout.
    if (const char *ws = getenv("BUILD_WORKSPACE_DIRECTORY")) if (chdir(ws) != 0) throw Error("cannot enter the workspace");
    std::vector<std::string> a(argv + 1, argv + argc);
    if (a.empty()) { std::cerr << kUsage; return 2; }
    const std::string &cmd = a[0];
    if (cmd == "check" && a.size() == 2) {
      auto bad = problems(read_json_file(a[1]));
      for (auto &b : bad) std::cout << a[1] << ": " << b << "\n";
      return bad.empty() ? 0 : 1;
    }
    if (cmd == "finish" && a.size() == 4) {
      finish_tree(read_json_file(a[1]), a[2], a[3]);
      return 0;
    }
    if (cmd == "digest" && a.size() == 2) { std::cout << tree_digest(a[1]) << "\n"; return 0; }
    if (cmd == "archive" && a.size() >= 5) {
      auto sep = std::find(a.begin() + 3, a.end(), "--");
      if (sep == a.end() || sep + 1 == a.end()) { std::cerr << kUsage; return 2; }
      write_archive(a[1], a[2], std::vector<std::string>(sep + 1, a.end()), std::set<std::string>(a.begin() + 3, sep));
      return 0;
    }
    if (cmd == "arch" && a.size() == 1) { std::cout << host_arch() << "\n"; return 0; }
    if (cmd == "magic" && a.size() == 2) {
      std::string head = read_head(a[1], 8);
      std::cout << sniff_archive(head) << "\n";
      return 0;
    }
    if (cmd == "unlz" && a.size() == 3) { write_file(a[2], lzip_decompress(read_file(a[1]))); return 0; }
    if (cmd == "gomod" && a.size() == 3) { verify_go_modcache(a[1], a[2]); return 0; }
    if (cmd == "import") return do_import(std::vector<std::string>(a.begin() + 1, a.end()));
    std::cerr << kUsage;
    return 2;
  } catch (const std::exception &e) {
    std::cerr << "srcref: " << e.what() << "\n";
    return 1;
  }
}

}  // namespace srcref
