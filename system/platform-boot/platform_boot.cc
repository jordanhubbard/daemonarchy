// SPDX-License-Identifier: BSD-2-Clause
#include "system/platform-boot/platform_boot.h"

#include <archive.h>
#include <archive_entry.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <set>
#include <sstream>

#if defined(__FreeBSD__)
#include <sys/sysctl.h>
#endif

#include "system/visual/sha256.hpp"

namespace platform_boot {

const char *const SCHEMA = "daemonarchy/platform-boot-payload@2";
const char *const ABI = "FreeBSD:16:aarch64";
const char *const RELATIVE = "usr/local/share/daemonarchy-installer/platform-boot";
const char *const LIBEXEC = "usr/local/libexec/daemonarchy-installer";

namespace {

// ---- the boards

const std::vector<Board> &boards() {
  static const std::vector<Board> b = {
      {"pi4", "pi4-uefi", "Pi 4",
       {"RPI_EFI.fd", "config.txt", "start4.elf", "fixup4.dat", "bcm2711-rpi-4-b.dtb"},
       {"Readme.md", "bcm2711-rpi-400.dtb", "bcm2711-rpi-cm4.dtb"},
       {"firmware", "overlays"},
       {"arm_64bit", "arm_boost", "enable_uart", "uart_2ndstage", "enable_gic", "armstub", "disable_commandline_tags",
        "disable_overscan", "device_tree_address", "device_tree_end", "dtoverlay"},
       {"Raspberry Pi 4 Model B", "Raspberry Pi 400", "Raspberry Pi Compute Module 4"},
       {{"arm_64bit", "1"}, {"enable_gic", "1"}, {"armstub", "RPI_EFI.fd"}},
       {}},
      // rpi5-uefi v0.3: exactly config.txt, bcm2712-rpi-5-b.dtb and RPI_EFI.fd. Upstream forces the maximum CPU clock;
      // booting from USB already draws enough power that a Pi 5 warns about its supply, so the clock is left to the
      // firmware's normal scaling.
      {"pi5", "pi5-uefi", "Pi 5",
       {"RPI_EFI.fd", "config.txt", "bcm2712-rpi-5-b.dtb"},
       {},
       {},
       {"armstub", "device_tree_address", "device_tree_end", "framebuffer_depth", "disable_overscan",
        "usb_max_current_enable", "force_turbo"},
       {"Raspberry Pi 5 Model B"},
       {{"armstub", "RPI_EFI.fd"}},
       {{"force_turbo", "0"}}},
  };
  return b;
}

template <class C> bool has(const C &c, const std::string &v) { return std::find(c.begin(), c.end(), v) != c.end(); }

// ---- a strict JSON reader and the writer for Python's json.dumps(sort_keys=True) shape

struct J {
  enum T { Null, Bool, Int, Str, Arr, Obj } t = Null;
  bool b = false;
  int64_t i = 0;
  std::string s;
  std::vector<J> a;
  std::vector<std::pair<std::string, J>> o;
  const J *get(const std::string &k) const {
    for (auto &kv : o) if (kv.first == k) return &kv.second;
    return nullptr;
  }
};

struct Parser {
  const std::string &s;
  size_t p = 0;
  [[noreturn]] void fail() { throw Error("unsupported platform firmware manifest"); }
  void ws() { while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t')) ++p; }
  bool lit(const char *w) { size_t n = strlen(w); if (s.compare(p, n, w) == 0) { p += n; return true; } return false; }
  void put_utf8(std::string &out, unsigned cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) { out += static_cast<char>(0xC0 | cp >> 6); out += static_cast<char>(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { out += static_cast<char>(0xE0 | cp >> 12); out += static_cast<char>(0x80 | ((cp >> 6) & 63)); out += static_cast<char>(0x80 | (cp & 63)); }
    else { out += static_cast<char>(0xF0 | cp >> 18); out += static_cast<char>(0x80 | ((cp >> 12) & 63)); out += static_cast<char>(0x80 | ((cp >> 6) & 63)); out += static_cast<char>(0x80 | (cp & 63)); }
  }
  unsigned hex4() {
    if (p + 4 > s.size()) fail();
    unsigned v = 0;
    for (int k = 0; k < 4; ++k) {
      char c = s[p++];
      v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : (fail(), 0));
    }
    return v;
  }
  std::string str() {
    if (p >= s.size() || s[p] != '"') fail();
    ++p;
    std::string out;
    for (;;) {
      if (p >= s.size()) fail();
      unsigned char c = s[p++];
      if (c == '"') return out;
      if (c < 0x20) fail();
      if (c != '\\') { out += static_cast<char>(c); continue; }
      if (p >= s.size()) fail();
      char e = s[p++];
      switch (e) {
        case '"': out += '"'; break; case '\\': out += '\\'; break; case '/': out += '/'; break;
        case 'b': out += '\b'; break; case 'f': out += '\f'; break; case 'n': out += '\n'; break;
        case 'r': out += '\r'; break; case 't': out += '\t'; break;
        case 'u': { unsigned cp = hex4(); if (cp >= 0xD800 && cp < 0xDC00 && lit("\\u")) cp = 0x10000 + ((cp - 0xD800) << 10) + (hex4() - 0xDC00); put_utf8(out, cp); break; }
        default: fail();
      }
    }
  }
  J value(int depth) {
    if (depth > 16) fail();
    ws();
    if (p >= s.size()) fail();
    J v;
    if (s[p] == '{') {
      ++p; v.t = J::Obj; ws();
      if (p < s.size() && s[p] == '}') { ++p; return v; }
      for (;;) {
        ws();
        std::string k = str();
        if (v.get(k)) throw Error("duplicate firmware manifest key");
        ws();
        if (p >= s.size() || s[p++] != ':') fail();
        v.o.push_back({k, value(depth + 1)});
        ws();
        if (p >= s.size()) fail();
        if (s[p] == ',') { ++p; continue; }
        if (s[p] == '}') { ++p; return v; }
        fail();
      }
    }
    if (s[p] == '[') {
      ++p; v.t = J::Arr; ws();
      if (p < s.size() && s[p] == ']') { ++p; return v; }
      for (;;) {
        v.a.push_back(value(depth + 1));
        ws();
        if (p >= s.size()) fail();
        if (s[p] == ',') { ++p; continue; }
        if (s[p] == ']') { ++p; return v; }
        fail();
      }
    }
    if (s[p] == '"') { v.t = J::Str; v.s = str(); return v; }
    if (lit("true")) { v.t = J::Bool; v.b = true; return v; }
    if (lit("false")) { v.t = J::Bool; return v; }
    if (lit("null")) return v;
    size_t start = p;
    if (s[p] == '-') ++p;
    size_t digits = p;
    while (p < s.size() && isdigit(static_cast<unsigned char>(s[p]))) ++p;
    if (p == digits || p - digits > 18 || (s[digits] == '0' && p - digits > 1)) fail();
    if (p < s.size() && (s[p] == '.' || s[p] == 'e' || s[p] == 'E')) fail();  // floats are never valid here
    v.t = J::Int;
    v.i = std::stoll(s.substr(start, p - start));
    return v;
  }
};

J parse_json(const std::string &text) {
  Parser parser{text};
  J v = parser.value(0);
  parser.ws();
  if (parser.p != text.size()) throw Error("unsupported platform firmware manifest");
  return v;
}

std::string quote(const std::string &s) {  // ensure_ascii, as Python's json.dumps
  std::string out = "\"";
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    if (c == '"') { out += "\\\""; ++i; }
    else if (c == '\\') { out += "\\\\"; ++i; }
    else if (c == '\n') { out += "\\n"; ++i; }
    else if (c == '\r') { out += "\\r"; ++i; }
    else if (c == '\t') { out += "\\t"; ++i; }
    else if (c < 0x20 || c == 0x7f) { char b[8]; snprintf(b, sizeof b, c == 0x7f ? "\x7f" : "\\u%04x", c); out += b; ++i; }
    else if (c < 0x80) { out += static_cast<char>(c); ++i; }
    else {
      unsigned cp = 0;
      int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
      cp = c & (0x3F >> n);
      size_t k = 1;
      for (; k <= static_cast<size_t>(n) && i + k < s.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 63);
      i += k;
      char b[16];
      if (cp >= 0x10000) { cp -= 0x10000; snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF)); }
      else snprintf(b, sizeof b, "\\u%04x", cp);
      out += b;
    }
  }
  return out + "\"";
}

// An object written with sorted keys. `indent` < 0 is the compact form with ", " and ": " separators.
struct W {
  std::string out;
  int indent;
  void nl(int level) { if (indent >= 0) { out += '\n'; out += std::string(level * indent, ' '); } }
  void sep() { out += indent >= 0 ? "," : ", "; }
  void obj(const std::vector<std::pair<std::string, std::string>> &members, int level) {  // members: key, rendered value
    auto sorted = members;
    std::sort(sorted.begin(), sorted.end());
    if (sorted.empty()) { out += "{}"; return; }
    out += '{';
    for (size_t k = 0; k < sorted.size(); ++k) {
      if (k) sep();
      nl(level + 1);
      out += quote(sorted[k].first) + ": " + sorted[k].second;
    }
    nl(level);
    out += '}';
  }
};

std::string render_object(const std::vector<std::pair<std::string, std::string>> &members, int indent, int level) {
  W w{"", indent};
  w.obj(members, level);
  return w.out;
}

std::string source_json(const SourceInfo &s, int indent, int level) {
  return render_object({{"SHA256", quote(s.sha256)}, {"bytes", std::to_string(s.bytes)}, {"name", quote(s.name)}}, indent, level);
}

// ---- text helpers

bool line_break(char c) { return c == '\n' || c == '\r' || c == '\x0b' || c == '\x0c' || c == '\x1c' || c == '\x1d' || c == '\x1e'; }
bool space(char c) { return c == ' ' || c == '\t' || line_break(c) || c == '\x1f'; }
std::string strip(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && space(s[a])) ++a;
  while (b > a && space(s[b - 1])) --b;
  return s.substr(a, b - a);
}
std::vector<std::string> split_lines(const std::string &text, bool keepends) {  // str.splitlines for ASCII text
  std::vector<std::string> lines;
  size_t start = 0;
  for (size_t i = 0; i < text.size();) {
    if (!line_break(text[i])) { ++i; continue; }
    size_t end = i + (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n' ? 2 : 1);
    lines.push_back(text.substr(start, (keepends ? end : i) - start));
    start = i = end;
  }
  if (start < text.size()) lines.push_back(text.substr(start));
  return lines;
}
std::string ascii(const std::string &bytes) {
  for (unsigned char c : bytes) if (c >= 0x80) throw Error("unsupported firmware configuration");
  return bytes;
}

bool is_hex64(const std::string &s) {
  if (s.size() != 64) return false;
  for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

struct Node { dev_t dev; ino_t ino; off_t size; struct timespec mtime, ctime; };
Node node_of(const struct stat &st) { return {st.st_dev, st.st_ino, st.st_size, st.st_mtim, st.st_ctim}; }
bool same(const Node &a, const Node &b) {
  return a.dev == b.dev && a.ino == b.ino && a.size == b.size && a.mtime.tv_sec == b.mtime.tv_sec &&
         a.mtime.tv_nsec == b.mtime.tv_nsec && a.ctime.tv_sec == b.ctime.tv_sec && a.ctime.tv_nsec == b.ctime.tv_nsec;
}

bool is_symlink(const std::string &p) { struct stat st; return lstat(p.c_str(), &st) == 0 && S_ISLNK(st.st_mode); }
bool exists(const std::string &p) { struct stat st; return lstat(p.c_str(), &st) == 0; }
bool is_dir(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }

std::vector<std::string> split_path(const std::string &name) {
  std::vector<std::string> parts;
  size_t s = 0;
  for (;;) {
    size_t e = name.find('/', s);
    parts.push_back(name.substr(s, e == std::string::npos ? std::string::npos : e - s));
    if (e == std::string::npos) break;
    s = e + 1;
  }
  return parts;
}

void make_dirs(const std::string &path) {
  std::string cur;
  for (size_t i = 0; i <= path.size(); ++i) {
    if (i == path.size() || path[i] == '/') {
      if (!cur.empty() && mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) throw Error("cannot create " + cur);
    }
    if (i < path.size()) cur += path[i];
  }
}

std::string dirname_of(const std::string &p) {
  size_t k = p.rfind('/');
  return k == std::string::npos ? "." : k == 0 ? "/" : p.substr(0, k);
}
std::string basename_of(const std::string &p) { size_t k = p.rfind('/'); return k == std::string::npos ? p : p.substr(k + 1); }

void write_new(const std::string &path, const std::string &data, mode_t mode, bool sync) {
  int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, mode);
  if (fd < 0) throw Error("cannot create " + path);
  size_t done = 0;
  while (done < data.size()) {
    ssize_t n = write(fd, data.data() + done, data.size() - done);
    if (n <= 0) { close(fd); throw Error("cannot write " + path); }
    done += n;
  }
  if (sync) fsync(fd);
  close(fd);
}

void remove_tree(const std::string &path) {
  struct stat st;
  if (lstat(path.c_str(), &st) != 0) return;
  if (S_ISDIR(st.st_mode)) {
    if (DIR *d = opendir(path.c_str())) {
      while (dirent *e = readdir(d)) {
        std::string n = e->d_name;
        if (n != "." && n != "..") remove_tree(path + "/" + n);
      }
      closedir(d);
    }
    chmod(path.c_str(), 0700);
    rmdir(path.c_str());
  } else unlink(path.c_str());
}

std::vector<std::string> list_dir(const std::string &path) {
  std::vector<std::string> names;
  DIR *d = opendir(path.c_str());
  if (!d) throw Error("cannot read directory " + path);
  while (dirent *e = readdir(d)) {
    std::string n = e->d_name;
    if (n != "." && n != "..") names.push_back(n);
  }
  closedir(d);
  std::sort(names.begin(), names.end());
  return names;
}

}  // namespace

const Board &board_spec(const std::string &board) {
  for (auto &b : boards()) if (b.key == board) return b;
  throw Error("unsupported Raspberry Pi board: " + board);
}

std::optional<std::string> product_board(const std::string &product) {
  for (auto &b : boards()) if (has(b.products, product)) return b.key;
  return std::nullopt;
}

std::string digest(const std::string &data) { return davisual_util::sha256_hex(data); }

void arm_loader(const std::string &d) {
  auto le = [&](size_t at, int n) { uint32_t v = 0; for (int k = n - 1; k >= 0; --k) v = v << 8 | static_cast<unsigned char>(d[at + k]); return v; };
  if (d.size() < 64 || d[0] != 'M' || d[1] != 'Z') throw Error("AArch64 PE EFI loader required");
  size_t offset = le(60, 4);
  if (offset < 64 || offset > d.size() - 24 || d.compare(offset, 4, std::string("PE\0\0", 4)) != 0 || le(offset + 4, 2) != 0xaa64)
    throw Error("AArch64 PE EFI loader required");
}

std::string relative(const std::string &name, const std::string &board) {
  const Board &spec = board_spec(board);
  if (name.empty() || name.size() > 240 || name[0] == '/') throw Error("unsafe platform firmware path");
  auto parts = split_path(name);
  for (auto &p : parts) {
    if (p.empty() || p == "." || p == "..") throw Error("unsafe platform firmware path");
    for (char c : p) if (!(isalnum(static_cast<unsigned char>(c)) && static_cast<unsigned char>(c) < 0x80) && c != '_' && c != '.' && c != '-') throw Error("unsafe platform firmware path");
  }
  if (!(has(spec.required, name) || has(spec.optional, name) || (parts.size() > 1 && has(spec.directories, parts[0]))))
    throw Error("path outside " + spec.name + " first-stage payload: " + name);
  return name;
}

std::string checked(const std::string &root, const std::string &name) {
  if (is_symlink(root) || !is_dir(root)) throw Error("regular directory required: " + root);
  std::string path = root;
  if (name.empty()) return path;
  for (auto &part : split_path(name)) {
    if (part.empty() || part == "." || part == ".." || part.find('/') != std::string::npos) throw Error("unsafe destination");
    path += "/" + part;
    if (is_symlink(path)) throw Error("symlink in platform firmware path");
    if (exists(path) && path != root + "/" + name && !is_dir(path)) throw Error("non-directory platform firmware parent");
  }
  return path;
}

std::string read_file(const std::string &path, size_t limit) {
  // A nonblocking open lets fstat reject a FIFO without waiting for its writer.
  int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0) throw Error("cannot open " + path);
  struct Closer { int fd; ~Closer() { close(fd); } } closer{fd};
  struct stat before;
  if (fstat(fd, &before) != 0 || !S_ISREG(before.st_mode) || before.st_size <= 0 || static_cast<size_t>(before.st_size) > limit)
    throw Error("bounded regular platform firmware file required");
  std::string data;
  data.resize(limit + 1);
  size_t got = 0;
  while (got < data.size()) {
    ssize_t n = read(fd, &data[got], data.size() - got);
    if (n <= 0) break;
    got += n;
  }
  data.resize(got);
  struct stat after, path_st;
  if (data.size() != static_cast<size_t>(before.st_size) || fstat(fd, &after) != 0 || !same(node_of(after), node_of(before)) ||
      lstat(path.c_str(), &path_st) != 0 || !same(node_of(path_st), node_of(before)))
    throw Error("platform firmware input changed during read");
  return data;
}

void config_files(const Files &files, const std::string &board) {
  const Board &spec = board_spec(board);
  std::vector<std::pair<std::string, std::string>> options;
  for (auto &raw : split_lines(ascii(files.at("config.txt")), false)) {
    std::string line = strip(raw);
    if (line.empty() || line[0] == '#') continue;
    size_t eq = line.find('=');
    if (eq == std::string::npos) throw Error("unsupported " + spec.name + " firmware configuration");
    std::string key = line.substr(0, eq), value = line.substr(eq + 1);
    if (!has(spec.directives, key)) throw Error("unsupported " + spec.name + " firmware directive: " + key);
    options.push_back({key, value});
    if (key == "dtoverlay") {
      std::string overlay = "overlays/" + value.substr(0, value.find(',')) + ".dtbo";
      relative(overlay, board);
      if (!files.count(overlay)) throw Error("referenced " + spec.name + " overlay missing");
    }
  }
  for (auto &item : spec.selects) {
    int exact = 0, same_key = 0;
    for (auto &o : options) { if (o == item) ++exact; if (o.first == item.first) ++same_key; }
    if (exact != 1 || same_key != 1) throw Error(spec.name + " UEFI configuration does not select the staged firmware");
  }
}

Files override_config(Files files, const std::string &board) {
  const Board &spec = board_spec(board);
  if (spec.overrides.empty()) return files;
  auto lines = split_lines(ascii(files.at("config.txt")), true);
  for (auto &[key, value] : spec.overrides) {
    std::vector<size_t> hits;
    for (size_t i = 0; i < lines.size(); ++i) {
      std::string stripped = strip(lines[i]);
      std::string head = stripped.substr(0, stripped.find('='));
      size_t first = lines[i].find_first_not_of(" \t\n\r\x0b\x0c\x1c\x1d\x1e\x1f");
      bool comment = first != std::string::npos && lines[i][first] == '#';
      if (head == key && !comment) hits.push_back(i);
    }
    if (hits.size() != 1) throw Error(spec.name + " firmware configuration must set " + key + " exactly once");
    std::string &l = lines[hits[0]];
    size_t body = l.find_last_not_of("\r\n");
    std::string ending = body == std::string::npos ? l : l.substr(body + 1);
    if (ending.empty()) ending = "\n";
    l = key + "=" + value + ending;
  }
  std::string joined;
  for (auto &l : lines) joined += l;
  files["config.txt"] = joined;
  return files;
}

Files firmware_members(const std::string &raw, const std::string &board) {
  const Board &spec = board_spec(board);
  struct archive *a = archive_read_new();
  archive_read_support_format_zip(a);
  if (archive_read_open_memory(a, raw.data(), raw.size()) != ARCHIVE_OK) {
    std::string why = archive_error_string(a) ? archive_error_string(a) : "unreadable";
    archive_read_free(a);
    throw Error("firmware ZIP is unreadable: " + why);
  }
  struct Free { struct archive *a; ~Free() { archive_read_free(a); } } guard{a};
  Files files;
  std::set<std::string> folded;
  size_t total = 0, members = 0;
  struct archive_entry *entry;
  for (;;) {
    int rc = archive_read_next_header(a, &entry);
    if (rc == ARCHIVE_EOF) break;
    if (rc != ARCHIVE_OK && rc != ARCHIVE_WARN) throw Error(std::string("firmware ZIP is unreadable: ") + (archive_error_string(a) ? archive_error_string(a) : "error"));
    if (++members > 256) throw Error("firmware ZIP has too many members");
    const char *p = archive_entry_pathname(entry);
    std::string name = p ? p : "";
    mode_t type = archive_entry_filetype(entry);
    if (type == AE_IFDIR) continue;  // directories are implied by the validated file paths
    if (type != AE_IFREG) throw Error("special member in firmware ZIP: " + name);
    relative(name, board);
    std::string lower = name;
    for (auto &c : lower) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    if (!folded.insert(lower).second) throw Error("duplicate firmware ZIP member: " + name);
    int64_t size = archive_entry_size_is_set(entry) ? archive_entry_size(entry) : -1;
    if (size < 0) throw Error("firmware ZIP member size mismatch: " + name);
    total += static_cast<size_t>(size);
    if (total > MAX_BYTES) throw Error("firmware ZIP payload too large");
    std::string data(static_cast<size_t>(size), '\0');
    size_t got = 0;
    while (got < data.size()) {
      la_ssize_t n = archive_read_data(a, &data[got], data.size() - got);
      if (n <= 0) break;
      got += n;
    }
    if (got != data.size()) throw Error("firmware ZIP member size mismatch: " + name);
    files[name] = std::move(data);
  }
  std::string missing;
  for (auto &r : spec.required) if (!files.count(r)) missing += (missing.empty() ? "" : ", ") + r;
  if (!missing.empty()) {
    std::vector<std::string> names;
    for (auto &r : spec.required) if (!files.count(r)) names.push_back(r);
    std::sort(names.begin(), names.end());
    missing.clear();
    for (auto &n : names) missing += (missing.empty() ? "" : ", ") + n;
    throw Error("firmware ZIP lacks " + spec.name + " boot inputs: " + missing);
  }
  config_files(files, board);
  files = override_config(files, board);
  config_files(files, board);
  return files;
}

std::string manifest_json(const Manifest &m, bool indent) {
  int ind = indent ? 2 : -1;
  std::vector<std::pair<std::string, std::string>> fs;
  for (auto &[name, e] : m.files)
    fs.push_back({name, render_object({{"SHA256", quote(e.second)}, {"bytes", std::to_string(e.first)}}, ind, 2)});
  return render_object({{"ABI", quote(ABI)},
                        {"files", render_object(fs, ind, 1)},
                        {"helper_SHA256", quote(m.helper_sha256)},
                        {"installer_SHA256", quote(m.installer_sha256)},
                        {"platform", quote(m.platform)},
                        {"schema", quote(SCHEMA)},
                        {"source", source_json(m.source, ind, 1)}},
                       ind, 0);
}

Manifest load(const std::string &bundle, const std::string &abi, bool shared, const std::optional<std::string> &product,
              const Bound &bound, Files *files_out) {
  if (abi != ABI || shared)
    throw Error("Raspberry Pi firmware handoff requires aarch64 and a fresh whole-disk ESP; shared ESP support is unqualified");
  J m = parse_json(read_file(checked(bundle, "manifest.json"), 65536));
  static const std::set<std::string> keys = {"schema", "platform", "ABI", "source", "helper_SHA256", "installer_SHA256", "files"};
  std::set<std::string> have;
  for (auto &kv : m.o) have.insert(kv.first);
  auto str = [&](const char *k) -> const std::string & {
    const J *v = m.get(k);
    if (!v || v->t != J::Str) throw Error("unsupported platform firmware manifest");
    return v->s;
  };
  if (m.t != J::Obj || have != keys || str("schema") != SCHEMA || str("ABI") != ABI) throw Error("unsupported platform firmware manifest");
  std::string board;
  for (auto &b : boards()) if (b.platform == str("platform")) board = b.key;
  auto top = list_dir(bundle);
  if (board.empty() || top != std::vector<std::string>{"files", "manifest.json"}) throw Error("unsupported platform firmware manifest");
  const Board &spec = board_spec(board);
  if (product && product_board(*product) != std::optional<std::string>(board))
    // A medium for one board never boots another; refuse rather than copy firmware the target cannot start.
    throw Error("this medium carries " + spec.name + " firmware, not firmware for '" + *product + "'");
  const J &src = *m.get("source");
  std::set<std::string> src_keys;
  for (auto &kv : src.o) src_keys.insert(kv.first);
  const J *sname = src.get("name"), *sbytes = src.get("bytes"), *ssha = src.get("SHA256");
  if (src.t != J::Obj || src_keys != std::set<std::string>{"name", "bytes", "SHA256"} || sname->t != J::Str || sbytes->t != J::Int ||
      sbytes->i <= 0 || static_cast<size_t>(sbytes->i) > MAX_BYTES)
    throw Error("invalid firmware source manifest");
  for (const std::string *v : {&str("helper_SHA256"), &str("installer_SHA256"), &ssha->s})
    if (ssha->t != J::Str || !is_hex64(*v)) throw Error("invalid platform firmware digest");
  if (digest(read_file(bound.helper, MAX_HELPER)) != str("helper_SHA256") ||
      digest(read_file(bound.installer, 262144)) != str("installer_SHA256"))
    throw Error("platform firmware installer implementation differs from manifest");
  const J *entries = m.get("files");
  if (entries->t != J::Obj || entries->o.size() < 1 || entries->o.size() > 128) throw Error("incomplete or excessive platform firmware files");
  for (auto &r : spec.required) if (!entries->get(r)) throw Error("incomplete or excessive platform firmware files");
  Files files;
  std::set<std::string> names;
  size_t total = 0;
  Manifest out;
  out.platform = str("platform");
  out.source = {sname->s, sbytes->i, ssha->s};
  out.helper_sha256 = str("helper_SHA256");
  out.installer_sha256 = str("installer_SHA256");
  for (auto &[name, entry] : entries->o) {
    relative(name, board);
    std::string lower = name;
    for (auto &c : lower) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    const J *eb = entry.get("bytes"), *es = entry.get("SHA256");
    if (!names.insert(lower).second || entry.t != J::Obj || entry.o.size() != 2 || !eb || !es) throw Error("duplicate or invalid firmware entry");
    std::string data = read_file(checked(bundle, "files/" + name));
    if (eb->t != J::Int || es->t != J::Str || eb->i != static_cast<int64_t>(data.size()) || es->s != digest(data))
      throw Error("platform firmware file digest mismatch: " + name);
    total += data.size();
    if (total > MAX_BYTES) throw Error("platform firmware payload too large");
    out.files[name] = {eb->i, es->s};
    files[name] = std::move(data);
  }
  // Every file under files/ must be manifested; links and special nodes are refused.
  std::set<std::string> actual;
  std::vector<std::string> pending = {""};
  while (!pending.empty()) {
    std::string rel = pending.back();
    pending.pop_back();
    std::string dir = bundle + "/files" + (rel.empty() ? "" : "/" + rel);
    for (auto &n : list_dir(dir)) {
      std::string child = rel.empty() ? n : rel + "/" + n, full = bundle + "/files/" + child;
      struct stat st;
      if (lstat(full.c_str(), &st) != 0) throw Error("cannot read " + full);
      if (S_ISLNK(st.st_mode)) throw Error("symlink in platform firmware payload");
      if (S_ISREG(st.st_mode)) actual.insert(child);
      else if (S_ISDIR(st.st_mode)) pending.push_back(child);
      else throw Error("special node in platform firmware payload");
    }
  }
  std::set<std::string> manifested;
  for (auto &kv : files) manifested.insert(kv.first);
  if (actual != manifested) throw Error("unmanifested platform firmware files");
  config_files(files, board);
  if (files_out) *files_out = std::move(files);
  return out;
}

Manifest stage(const std::string &root, const std::string &firmware, const std::string &expected, const std::string &board) {
  const Board &spec = board_spec(board);
  std::string abi = read_file(checked(root, "usr/local/share/daemonarchy-installer/ABI"), 128);
  if (strip(abi) != ABI) throw Error("Raspberry Pi firmware staging requires the aarch64 live root");
  if (!is_hex64(expected)) throw Error("a SHA-256 pin is required for the firmware ZIP");
  std::string raw = read_file(firmware, MAX_BYTES);
  if (digest(raw) != expected) throw Error("firmware ZIP digest differs from its pin");
  arm_loader(read_file(checked(root, "boot/loader.efi")));
  // Bind the live root's own installer copies; the overlay put them there.
  std::string helper = read_file(checked(root, std::string(LIBEXEC) + "/platform-boot"), MAX_HELPER);
  std::string installer = read_file(checked(root, std::string(LIBEXEC) + "/install"), 262144);
  Files files = firmware_members(raw, board);
  std::string bundle = checked(root, RELATIVE);
  if (exists(bundle)) throw Error("platform firmware staging destination already exists");
  Manifest m;
  m.platform = spec.platform;
  m.source = {basename_of(firmware), static_cast<int64_t>(raw.size()), expected};
  m.helper_sha256 = digest(helper);
  m.installer_sha256 = digest(installer);
  for (auto &[n, d] : files) m.files[n] = {static_cast<int64_t>(d.size()), digest(d)};
  // Build the complete bundle beside its destination and move it in only when it is whole.
  std::string parent = dirname_of(bundle);
  make_dirs(parent);
  std::string tmpl = parent + "/.platform-boot.XXXXXX";
  std::vector<char> buf(tmpl.begin(), tmpl.end());
  buf.push_back(0);
  if (!mkdtemp(buf.data())) throw Error("cannot create staging directory");
  std::string candidate = buf.data();
  try {
    for (auto &[name, data] : files) {
      std::string path = candidate + "/files/" + name;
      make_dirs(dirname_of(path));
      write_new(path, data, 0644, false);
    }
    write_new(candidate + "/manifest.json", manifest_json(m, true) + "\n", 0644, false);
    std::vector<std::string> pending = {candidate};
    while (!pending.empty()) {
      std::string d = pending.back();
      pending.pop_back();
      for (auto &n : list_dir(d)) {
        std::string p = d + "/" + n;
        if (is_dir(p)) { pending.push_back(p); chmod(p.c_str(), 0755); } else chmod(p.c_str(), 0444);
      }
    }
    chmod(candidate.c_str(), 0755);
    if (rename(candidate.c_str(), bundle.c_str()) != 0) throw Error("cannot move the staged payload into place");
  } catch (...) {
    remove_tree(candidate);
    throw;
  }
  if (digest(read_file(firmware, MAX_BYTES)) != expected) {
    remove_tree(bundle);
    throw Error("firmware ZIP changed during staging");
  }
  return m;
}

std::string install(const std::string &bundle, const std::string &target, const std::string &abi, bool shared,
                    const std::optional<std::string> &product, const Bound &bound) {
  Files files;
  Manifest m = load(bundle, abi, shared, product, bound, &files);
  char resolved[4096];
  if (realpath(target.c_str(), resolved) && std::string(resolved) == "/") throw Error("offline installation target required");
  std::string esp = checked(target, "boot/efi");
  if (!is_dir(esp)) throw Error("mounted fresh target ESP required");
  // The Pi firmware hands off to the generic removable-media loader that the installer has just written; it must be the
  // target's own AArch64 loader.
  std::string loader = read_file(checked(target, "boot/loader.efi"));
  arm_loader(loader);
  if (read_file(checked(esp, "EFI/BOOT/BOOTAA64.EFI")) != loader) throw Error("target fallback EFI loader differs from the installed loader");
  for (auto &n : list_dir(esp))
    if (n != "EFI" || is_symlink(esp + "/" + n) || !is_dir(esp + "/" + n)) throw Error("target ESP contains preexisting platform files");
  // Validate the complete source and destination set before the first write.
  for (auto &kv : files)
    if (exists(checked(esp, kv.first))) throw Error("target firmware destination already exists");
  std::vector<std::string> created;
  for (auto &[name, data] : files) {
    std::string path = checked(esp, name);
    make_dirs(dirname_of(path));
    write_new(path, data, 0644, true);
    if (read_file(path) != data) throw Error("target firmware readback mismatch");
    created.push_back(name);
  }
  std::string list = "[", hashes;
  std::vector<std::pair<std::string, std::string>> hs;
  for (size_t i = 0; i < created.size(); ++i) list += (i ? ", " : "") + quote(created[i]);
  list += "]";
  for (auto &[n, d] : files) hs.push_back({n, quote(digest(d))});
  return render_object({{"files", list},
                        {"files_SHA256", render_object(hs, -1, 0)},
                        {"loader_SHA256", quote(digest(loader))},
                        {"physical_boot_qualified", "false"},
                        {"platform", quote(m.platform)},
                        {"schema", quote("daemonarchy/platform-boot-install@1")},
                        {"shared_ESP_modified", "false"},
                        {"source", source_json(m.source, -1, 0)}},
                       -1, 0);
}

std::string self_path() {
#if defined(__FreeBSD__)
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1};
  char path[4096];
  size_t len = sizeof path;
  if (sysctl(mib, 4, path, &len, nullptr, 0) == 0) return path;
  return "";
#else
  char path[4096];
  ssize_t n = readlink("/proc/self/exe", path, sizeof path - 1);
  if (n <= 0) return "";
  path[n] = 0;
  return path;
#endif
}

int main_cli(int argc, char **argv) {
  try {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty()) throw Error("usage: platform-boot stage|check|install ...");
    std::string op = args[0];
    std::map<std::string, std::string> opt;
    for (size_t i = 1; i < args.size(); i += 2) {
      if (args[i].rfind("--", 0) != 0 || i + 1 >= args.size()) throw Error("bad arguments");
      opt[args[i]] = args[i + 1];
    }
    auto need = [&](const char *k) -> const std::string & {
      auto it = opt.find(k);
      if (it == opt.end()) throw Error(std::string("missing ") + k);
      return it->second;
    };
    Bound bound{self_path(), ""};
    bound.installer = dirname_of(bound.helper) + "/install";
    std::string result;
    if (op == "stage") {
      const std::string &board = need("--board");
      board_spec(board);
      result = manifest_json(stage(need("--root"), need("--firmware-zip"), need("--sha256"), board), false);
    } else if (op == "check" || op == "install") {
      const std::string &sh = need("--shared");
      if (sh != "true" && sh != "false") throw Error("bad --shared");
      std::optional<std::string> product = need("--product");
      if (op == "check") result = manifest_json(load(need("--bundle"), need("--abi"), sh == "true", product, bound), false);
      else {
#if defined(__FreeBSD__)
        bool native = geteuid() == 0;
#else
        bool native = false;
#endif
        if (!native) throw Error("native privileged installer required");
        result = install(need("--bundle"), need("--target"), need("--abi"), sh == "true", product, bound);
      }
    } else throw Error("usage: platform-boot stage|check|install ...");
    std::cout << result << "\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "platform-boot: " << e.what() << "\n";
    return 1;
  }
}

}  // namespace platform_boot
