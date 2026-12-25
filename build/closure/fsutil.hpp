// SPDX-License-Identifier: BSD-2-Clause
// Small file and string helpers for the repository check tools (build/closure). POSIX and C++17 only.
#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace repo {

namespace fs = std::filesystem;

inline bool exists(const std::string& p) {
  std::error_code ec;
  return fs::exists(p, ec);
}
inline bool is_dir(const std::string& p) {
  std::error_code ec;
  return fs::is_directory(p, ec);
}
inline bool is_file(const std::string& p) {
  std::error_code ec;
  return fs::is_regular_file(p, ec);
}
inline std::string join(const std::string& a, const std::string& b) {
  if (a.empty()) return b;
  if (a.back() == '/') return a + b;
  return a + "/" + b;
}
inline bool read_file(const std::string& p, std::string* out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}
inline bool write_file(const std::string& p, const std::string& s) {
  std::error_code ec;
  fs::create_directories(fs::path(p).parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f << s;
  return static_cast<bool>(f);
}
inline std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t i = 0;
  for (;;) {
    size_t j = s.find(sep, i);
    if (j == std::string::npos) {
      out.push_back(s.substr(i));
      return out;
    }
    out.push_back(s.substr(i, j - i));
    i = j + 1;
  }
}
// The lines of a text file as Python's text mode would give them: "\n", "\r\n" and "\r" end a line; the last line may lack one.
inline std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> out;
  std::string cur;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c == '\r') {
      if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
      out.push_back(cur);
      cur.clear();
    } else if (c == '\n') {
      out.push_back(cur);
      cur.clear();
    } else {
      cur.push_back(c);
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}
inline std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}
inline std::string ltrim(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && isspace(static_cast<unsigned char>(s[a]))) ++a;
  return s.substr(a);
}
inline bool starts_with(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
inline bool ends_with(const std::string& s, const std::string& p) { return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0; }
inline std::string basename_of(const std::string& p) {
  size_t i = p.rfind('/');
  return i == std::string::npos ? p : p.substr(i + 1);
}
inline std::string re_escape(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (!(isalnum(static_cast<unsigned char>(c)) || c == '_')) out.push_back('\\');
    out.push_back(c);
  }
  return out;
}
// Names in a directory, sorted (os.listdir plus sorted()). Empty if it cannot be read.
inline std::vector<std::string> listdir(const std::string& d) {
  std::vector<std::string> out;
  std::error_code ec;
  for (fs::directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec)) out.push_back(it->path().filename().string());
  std::sort(out.begin(), out.end());
  return out;
}
// Every regular file below dir (symbolic links to directories are not followed, as os.walk does), as paths starting with dir.
inline std::vector<std::string> walk_files(const std::string& dir) {
  std::vector<std::string> out;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e2;
    if (!it->is_directory(e2)) out.push_back(it->path().string());
  }
  std::sort(out.begin(), out.end());
  return out;
}
// True when every byte sequence is valid UTF-8 (Python raised UnicodeDecodeError and skipped such a file).
inline bool valid_utf8(const std::string& s) {
  size_t i = 0, n = s.size();
  while (i < n) {
    unsigned char c = s[i];
    int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (!len || i + len > n) return false;
    for (int k = 1; k < len; ++k)
      if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
    i += len;
  }
  return true;
}

}  // namespace repo
