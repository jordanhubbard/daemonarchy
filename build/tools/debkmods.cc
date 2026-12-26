// SPDX-License-Identifier: BSD-2-Clause
// debkmods: extract and SHA-256-verify the unmodified 4K-page Linux 6.12 VideoCore .ko modules from the pinned Raspberry Pi OS
// linux-image-6.12.96+rpt-rpi-v8_arm64.deb (pkgs/drivers-gpu/rpi-videocore-linux). Reads the ar archive, takes data.tar.xz, decompresses it with
// xz(1) (in the FreeBSD base system and on every Linux host; no dpkg-deb or binutils), walks the tar and decompresses and checks only the wanted members.
//
//   debkmods EXTRACT DEB-OR-DIR OUT.ko... [--sha256-file FILE] [--table FILE]
//
// --table FILE replaces the pinned modules (a test hook): lines `NAME<TAB>MEMBER<TAB>SHA256`.
//
// The sha256 file has one `HASH  NAME` line per output, in the order given.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <sys/stat.h>

#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"
#include "util.h"

namespace {
struct Fail { std::string msg; };
[[noreturn]] void die(const std::string &m) { throw Fail{m}; }

std::map<std::string, std::pair<std::string, std::string>> kExpected = {
    {"drm_shmem_helper.ko", {"lib/modules/6.12.96+rpt-rpi-v8/kernel/drivers/gpu/drm/drm_shmem_helper.ko.xz", "26640ecda4c65af04e3bc7ea7ede308dab4afba24de6b96c83cddf5428653ef3"}},
    {"drm_dma_helper.ko", {"lib/modules/6.12.96+rpt-rpi-v8/kernel/drivers/gpu/drm/drm_dma_helper.ko.xz", "2ededf16c051103b945a0ec93c49995ee135f3c55b942a72f2619a26cb275573"}},
    {"v3d.ko", {"lib/modules/6.12.96+rpt-rpi-v8/kernel/drivers/gpu/drm/v3d/v3d.ko.xz", "011c107b9531fd666dd1d1ce87137432a67674c27b56e486d395d791125f91c3"}},
    {"vc4.ko", {"lib/modules/6.12.96+rpt-rpi-v8/kernel/drivers/gpu/drm/vc4/vc4.ko.xz", "fa055f493471d4f3e050a8b72f955d126edecfe9ee905d29ab840858adef3435"}},
};

std::string read_file(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) die("cannot read " + p);
  std::ostringstream o;
  o << f.rdbuf();
  return o.str();
}

std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

std::string find_data_tar_xz(const std::string &deb) {
  if (deb.compare(0, 8, "!<arch>\n") != 0) die("not a valid Debian ar archive");
  size_t off = 8;
  while (off + 60 <= deb.size()) {
    if (deb.compare(off + 58, 2, "`\n") != 0) die("corrupt ar member header at offset " + std::to_string(off));
    std::string name = trim(deb.substr(off, 16));
    while (!name.empty() && name.back() == '/') name.pop_back();
    size_t size = std::stoul(trim(deb.substr(off + 48, 10)));
    size_t start = off + 60, end = start + size;
    if (end > deb.size()) die("truncated ar member " + name);
    if (name == "data.tar.xz") return deb.substr(start, size);
    off = end + (size & 1);
  }
  die("data.tar.xz member not found in .deb archive");
}

std::string xz_decode(const std::string &in, const std::string &what) {
  std::string out;
  if (bt::run_pipe({"xz", "-dc"}, in, &out) != 0) die("xz -dc failed on " + what);
  return out;
}

size_t octal(const char *p, size_t n) {   // a tar number: octal text, or base-256 when the top bit is set
  if (static_cast<unsigned char>(p[0]) & 0x80) {
    size_t v = static_cast<unsigned char>(p[0]) & 0x7f;
    for (size_t i = 1; i < n; i++) v = (v << 8) | static_cast<unsigned char>(p[i]);
    return v;
  }
  size_t v = 0;
  for (size_t i = 0; i < n && p[i] >= '0' && p[i] <= '7'; i++) v = v * 8 + (p[i] - '0');
  return v;
}

std::string pax_path(const std::string &rec) {   // "LEN key=value\n" records
  size_t p = 0;
  while (p < rec.size()) {
    size_t sp = rec.find(' ', p);
    if (sp == std::string::npos) break;
    size_t len = std::stoul(rec.substr(p, sp - p));
    if (len == 0 || p + len > rec.size()) break;
    std::string kv = rec.substr(sp + 1, p + len - sp - 2);
    if (kv.compare(0, 5, "path=") == 0) return kv.substr(5);
    p += len;
  }
  return "";
}

std::string clean(std::string n) {
  while (n.compare(0, 2, "./") == 0) n = n.substr(2);
  return n;
}

// name -> contents for the members in `want` (cleaned names).
std::map<std::string, std::string> tar_members(const std::string &tar, const std::map<std::string, int> &want) {
  std::map<std::string, std::string> got;
  size_t off = 0;
  std::string next_name;
  while (off + 512 <= tar.size() && got.size() < want.size()) {
    const char *h = tar.data() + off;
    if (std::string(h, 512).find_first_not_of('\0') == std::string::npos) break;
    size_t size = octal(h + 124, 12);
    char type = h[156];
    std::string name(h, strnlen(h, 100));
    if (strncmp(h + 257, "ustar", 5) == 0) {
      std::string prefix(h + 345, strnlen(h + 345, 155));
      if (!prefix.empty()) name = prefix + "/" + name;
    }
    size_t body = off + 512;
    if (body + size > tar.size()) die("truncated tar member " + name);
    std::string data = tar.substr(body, size);
    off = body + ((size + 511) & ~size_t(511));
    if (type == 'L') { next_name = std::string(data.c_str()); continue; }   // GNU long name: applies to the next entry
    if (type == 'x') { std::string p = pax_path(data); if (!p.empty()) next_name = p; continue; }
    if (type == 'g') continue;
    if (!next_name.empty()) { name = next_name; next_name.clear(); }
    name = clean(name);
    if ((type == '0' || type == '\0') && want.count(name)) got[name] = data;
  }
  return got;
}

void mkdir_p(const std::string &d) {
  for (size_t i = 1; i <= d.size(); i++) if (i == d.size() || d[i] == '/') mkdir(d.substr(0, i).c_str(), 0755);
}

int run(int argc, char **argv) {
  std::vector<std::string> pos;
  std::string shafile;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--sha256-file" && i + 1 < argc) shafile = argv[++i];
    else if (a == "--table" && i + 1 < argc) {
      kExpected.clear();
      std::istringstream in(read_file(argv[++i]));
      for (std::string l; std::getline(in, l);) {
        size_t t1 = l.find('\t'), t2 = t1 == std::string::npos ? t1 : l.find('\t', t1 + 1);
        if (t2 != std::string::npos) kExpected[l.substr(0, t1)] = {l.substr(t1 + 1, t2 - t1 - 1), l.substr(t2 + 1)};
      }
    }
    else pos.push_back(a);
  }
  if (pos.size() < 3 || pos[0] != "EXTRACT") die("usage: debkmods EXTRACT <deb-or-dir> <out1.ko> [out2.ko ...] [--sha256-file FILE]");
  std::string deb_path = pos[1];
  struct stat st;
  if (stat(deb_path.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
    std::vector<std::string> debs;
    std::vector<std::string> todo = {deb_path};
    while (!todo.empty()) {
      std::string d = todo.back();
      todo.pop_back();
      for (const auto &n : bt::list_dir(d)) {
        std::string p = d + "/" + n;
        struct stat s2;
        if (stat(p.c_str(), &s2) != 0) continue;
        if (S_ISDIR(s2.st_mode)) todo.push_back(p);
        else if (n.size() > 4 && n.compare(n.size() - 4, 4, ".deb") == 0) debs.push_back(p);
      }
    }
    if (debs.size() != 1) die("expected exactly 1 .deb in " + deb_path + ", found " + std::to_string(debs.size()));
    deb_path = debs[0];
  }
  std::vector<std::string> outs(pos.begin() + 2, pos.end());
  std::map<std::string, int> want;
  for (const auto &o : outs) {
    std::string base = o.substr(o.rfind('/') == std::string::npos ? 0 : o.rfind('/') + 1);
    auto it = kExpected.find(base);
    if (it == kExpected.end()) die("unknown output module " + base);
    want[it->second.first] = 1;
  }
  std::string tar = xz_decode(find_data_tar_xz(read_file(deb_path)), "data.tar.xz");
  auto members = tar_members(tar, want);
  tar.clear();
  std::string sums;
  for (const auto &o : outs) {
    std::string base = o.substr(o.rfind('/') == std::string::npos ? 0 : o.rfind('/') + 1);
    const auto &ex = kExpected.at(base);
    auto it = members.find(ex.first);
    if (it == members.end()) die("missing module in .deb archive: " + base);
    // Some upstream kernels ship plain .ko members rather than .ko.xz.
    // The pinned table names the archive member; always verify extracted bytes.
    const auto &member = ex.first;
    std::string ko = member.size() >= 3 && member.compare(member.size() - 3, 3, ".xz") == 0
        ? xz_decode(it->second, base) : it->second;
    std::string got = dnix::hex(dnix::sha256(ko.data(), ko.size()));
    if (got != ex.second) die(base + " sha256 mismatch: expected " + ex.second + ", got " + got);
    if (o.find('/') != std::string::npos) mkdir_p(o.substr(0, o.rfind('/')));
    std::ofstream f(o, std::ios::binary);
    f.write(ko.data(), static_cast<std::streamsize>(ko.size()));
    if (!f) die("cannot write " + o);
    sums += got + "  " + base + "\n";
  }
  if (!shafile.empty()) {
    std::ofstream f(shafile);
    f << sums;
    if (!f) die("cannot write " + shafile);
  }
  return 0;
}
}  // namespace

int main(int argc, char **argv) {
  try { return run(argc, argv); }
  catch (const Fail &f) { fprintf(stderr, "debkmods: %s\n", f.msg.c_str()); return 1; }
  catch (const std::exception &e) { fprintf(stderr, "debkmods: %s\n", e.what()); return 1; }
}
