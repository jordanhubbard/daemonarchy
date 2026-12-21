#include "layout.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;

namespace dnix {
namespace {

bool is_mode(const std::string &m) {
  if (m.size() < 3 || m.size() > 4) return false;
  for (char c : m) if (c < '0' || c > '7') return false;
  return true;
}

std::vector<std::string> split(const std::string &line, int maxsplit) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && isspace((unsigned char)line[i])) i++;
    if (i >= line.size()) break;
    if ((int)out.size() == maxsplit) {
      out.push_back(line.substr(i));
      break;
    }
    size_t j = i;
    while (j < line.size() && !isspace((unsigned char)line[j])) j++;
    out.push_back(line.substr(i, j - i));
    i = j;
  }
  return out;
}

std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

void check_dest(const std::string &d, const std::string &where) {
  bool dotdot = false;
  std::stringstream ss(d);
  for (std::string part; std::getline(ss, part, '/');) if (part == "..") dotdot = true;
  if (d.empty() || d[0] == '/' || dotdot || d.find('\0') != std::string::npos || d.back() == '/')
    throw Error(where + ": destination '" + d + "' must be relative, without .. and not a directory");
}

void no_symlink_parent(const std::string &target, const std::string &dest, const std::string &where) {
  std::string cur = target;
  std::vector<std::string> parts;
  std::stringstream ss(dest);
  for (std::string p; std::getline(ss, p, '/');) parts.push_back(p);
  for (size_t i = 0; i + 1 < parts.size(); i++) {
    cur += "/" + parts[i];
    std::error_code ec;
    if (fs::is_symlink(cur, ec)) throw Error(where + ": " + dest + " passes through a symbolic link (" + parts[i] + ")");
  }
}

void make_dirs(const std::string &p) {
  std::error_code ec;
  fs::create_directories(p, ec);
  if (ec) throw Error(p + ": " + ec.message());
}

std::string slurp(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw Error(path + ": cannot read");
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void copy_file_mode(const std::string &src, const std::string &dst, mode_t mode) {
  std::string tmp = dst + ".dist-" + std::to_string(getpid());
  int in = open(src.c_str(), O_RDONLY | O_CLOEXEC);
  if (in < 0) throw Error(src + ": " + strerror(errno));
  int out = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (out < 0) { close(in); throw Error(tmp + ": " + strerror(errno)); }
  char buf[1 << 16];
  bool ok = true;
  for (;;) {
    ssize_t n = read(in, buf, sizeof buf);
    if (n < 0) { ok = false; break; }
    if (n == 0) break;
    for (ssize_t off = 0; off < n;) {
      ssize_t w = write(out, buf + off, n - off);
      if (w < 0) { ok = false; break; }
      off += w;
    }
    if (!ok) break;
  }
  close(in);
  ok = ok && fchmod(out, mode) == 0 && close(out) == 0;
  if (!ok) { unlink(tmp.c_str()); throw Error(dst + ": " + strerror(errno)); }
  if (rename(tmp.c_str(), dst.c_str()) != 0) { int e = errno; unlink(tmp.c_str()); throw Error(dst + ": " + strerror(e)); }
}

}  // namespace

std::vector<LayoutEntry> parse_install_manifest(const std::string &text, const std::string &where) {
  std::vector<LayoutEntry> out;
  std::stringstream ss(text);
  std::string raw;
  int n = 0;
  while (std::getline(ss, raw)) {
    n++;
    std::string line = trim(raw);
    if (line.empty() || line[0] == '#') continue;
    auto parts = split(line, 3);
    auto bad = [&](const char *why) { throw Error(where + ":" + std::to_string(n) + ": " + why); };
    const std::string &kind = parts[0];
    if (kind == "f") {
      if (parts.size() != 4 || !is_mode(parts[1]) || !is_mode(parts[2])) bad("bad entry");
      out.push_back({'f', parts[3], parts[2]});
    } else if (kind == "d") {
      if (parts.size() != 3 || !is_mode(parts[1])) bad("needs a mode and a destination");
      out.push_back({'d', parts[2], parts[1]});
    } else if (kind == "h" || kind == "s") {
      if (parts.size() != 3) bad("needs a destination and a target");
      out.push_back({kind[0], parts[1], parts[2]});
    } else {
      bad("unknown entry");
    }
  }
  return out;
}

std::vector<Record> lay_out(const std::string &store_dir, std::vector<std::string> bases, const std::string &target, bool allow_overwrite,
                            const std::map<std::string, std::string> *owners, Placed *placed) {
  std::sort(bases.begin(), bases.end());
  std::map<std::string, std::string> owner;
  if (owners) owner = *owners;
  std::vector<Record> records;
  struct Link { char kind; std::string a, b, base; };
  std::vector<Link> links;
  for (const auto &base : bases) {
    std::string mpath = store_dir + "/" + base + "/nix-support/install-manifest";
    struct stat st;
    if (stat(mpath.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;      // installs nothing outside the store
    for (const auto &e : parse_install_manifest(slurp(mpath), base + "/nix-support/install-manifest")) {
      std::string where = base + ": " + e.dest;
      check_dest(e.dest, where);
      if (e.kind == 'd') {
        no_symlink_parent(target, e.dest + "/x", where);
        make_dirs(target + "/" + e.dest);
        if (chmod((target + "/" + e.dest).c_str(), (mode_t)std::stoi(e.arg, nullptr, 8)) != 0) throw Error(where + ": " + strerror(errno));
        continue;
      }
      if (owner.count(e.dest) && !allow_overwrite) throw Error(e.dest + " is installed by both " + owner[e.dest] + " and " + base);
      owner[e.dest] = base;
      if (e.kind == 'f') {
        no_symlink_parent(target, e.dest, where);
        std::string src = store_dir + "/" + base + "/" + e.dest, dst = target + "/" + e.dest;
        struct stat ls;
        if (lstat(src.c_str(), &ls) != 0 || !S_ISREG(ls.st_mode)) throw Error(base + ": " + e.dest + " is not a regular file in the package");
        make_dirs(fs::path(dst).parent_path().string());
        copy_file_mode(src, dst, (mode_t)std::stoi(e.arg, nullptr, 8));
        records.push_back({e.arg, e.dest, base});
        if (placed) placed->files.push_back(records.back());
      } else {
        if (e.kind == 'h') check_dest(e.arg, where);
        links.push_back({e.kind, e.dest, e.arg, base});
      }
    }
  }
  for (const auto &l : links) {
    no_symlink_parent(target, l.a, l.base + ": " + l.a);
    std::string dst = target + "/" + l.a;
    make_dirs(fs::path(dst).parent_path().string());
    struct stat ls;
    if (lstat(dst.c_str(), &ls) == 0) unlink(dst.c_str());
    int rc = l.kind == 's' ? symlink(l.b.c_str(), dst.c_str()) : link((target + "/" + l.b).c_str(), dst.c_str());
    if (rc != 0) throw Error(dst + ": " + strerror(errno));
    if (placed) placed->links.push_back(l.a);
  }
  return records;
}

void write_records(const std::string &target, const std::string &set_digest, std::vector<std::string> bases, std::vector<Record> records,
                   const std::vector<std::string> &more_sets) {
  std::string d = target + "/" + kRecordDir;
  make_dirs(d);
  std::sort(bases.begin(), bases.end());
  std::ofstream c(d + "/closure");
  c << "# set " << set_digest << "\n";
  for (auto &s : more_sets) c << "# set " << s << "\n";
  for (auto &b : bases) c << b << "\n";
  std::sort(records.begin(), records.end(), [](const Record &a, const Record &b) { return a.dest < b.dest; });
  std::ofstream f(d + "/files");
  for (auto &r : records) f << r.mode << " " << r.dest << " " << r.base << "\n";
  if (!c || !f) throw Error(d + ": cannot write the install records");
}

std::vector<LayoutEntry> package_entries(const std::string &store_dir, const std::string &base) {
  std::string mpath = store_dir + "/" + base + "/nix-support/install-manifest";
  struct stat st;
  if (stat(mpath.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return {};
  std::vector<LayoutEntry> out;
  for (auto &e : parse_install_manifest(slurp(mpath), base + "/nix-support/install-manifest")) {
    check_dest(e.dest, base + ": " + e.dest);
    out.push_back(e);
  }
  return out;
}

Records read_records(const std::string &target) {
  Records r;
  std::string d = target + "/" + kRecordDir;
  std::ifstream c(d + "/closure"), f(d + "/files");
  std::string line;
  while (std::getline(c, line)) {
    line = trim(line);
    if (line.rfind("# set ", 0) == 0) r.sets.push_back(trim(line.substr(6)));
    else if (!line.empty() && line[0] != '#') r.closure.push_back(line);
  }
  while (std::getline(f, line)) {
    auto p = split(line, -1);
    if (p.size() == 3) r.files.push_back({p[0], p[1], p[2]});
  }
  return r;
}

std::vector<std::string> verify_records(const std::string &target, const std::string &store_dir) {
  std::string d = target + "/" + kRecordDir;
  std::ifstream c(d + "/closure"), f(d + "/files");
  if (!c || !f) return {"install records missing: " + d};
  std::vector<std::string> problems;
  std::string line;
  while (std::getline(c, line)) {
    line = trim(line);
    if (line.empty() || line[0] == '#') continue;
    struct stat st;
    if (stat((store_dir + "/" + line).c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) problems.push_back("store path missing: " + line);
  }
  while (std::getline(f, line)) {
    auto p = split(line, -1);
    if (p.size() != 3) continue;
    struct stat st;
    if (lstat((target + "/" + p[1]).c_str(), &st) != 0) {
      problems.push_back("file missing: " + p[1] + " (from " + p[2] + ")");
      continue;
    }
    if ((st.st_mode & 07777) != (mode_t)std::stoi(p[0], nullptr, 8)) {
      char got[16];
      snprintf(got, sizeof got, "%o", (unsigned)(st.st_mode & 07777));
      problems.push_back("mode of " + p[1] + " is " + got + ", expected " + p[0]);
    }
  }
  return problems;
}

}  // namespace dnix
