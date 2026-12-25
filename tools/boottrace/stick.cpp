// SPDX-License-Identifier: BSD-2-Clause
#include "stick.hpp"

#include "decode.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdarg>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <regex>
#include <sstream>

namespace bt {

const std::string TAG = "Daemonarchy boottrace stick v1\n";
const std::string LABEL = "DATRACE";
const std::string EMPTY = "(empty trace slot)\n";
const std::string MAP_NAME = "SLOTS.MAP";
static const std::string MAP_TAG = "Daemonarchy DATRACE block map v1";

namespace {

using Bad = std::invalid_argument;  // Python's ValueError

std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
  char buf[2048];
  va_list ap;
  va_start(ap, f);
  vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  return buf;
}

uint16_t le16(const std::string& d, size_t o) { return uint16_t((uint8_t)d.at(o) | (uint8_t)d.at(o + 1) << 8); }
uint32_t le32(const std::string& d, size_t o) {
  return (uint32_t)le16(d, o) | (uint32_t)le16(d, o + 2) << 16;
}
uint64_t le64(const std::string& d, size_t o) { return (uint64_t)le32(d, o) | (uint64_t)le32(d, o + 4) << 32; }

std::string upper(std::string s) {
  for (auto& c : s) c = (char)toupper((unsigned char)c);
  return s;
}

std::string rstrip(const std::string& s, const char* chars) {
  size_t e = s.find_last_not_of(chars);
  return e == std::string::npos ? "" : s.substr(0, e + 1);
}
std::string strip(const std::string& s) {
  const char* ws = " \t\n\r\f\v";
  size_t b = s.find_first_not_of(ws);
  return b == std::string::npos ? "" : s.substr(b, s.find_last_not_of(ws) - b + 1);
}

std::vector<std::string> splitlines(const std::string& t) {
  std::vector<std::string> out;
  std::string cur;
  for (size_t i = 0; i < t.size(); i++) {
    if (t[i] == '\n' || t[i] == '\r') {
      out.push_back(cur);
      cur.clear();
      if (t[i] == '\r' && i + 1 < t.size() && t[i + 1] == '\n') i++;
    } else {
      cur += t[i];
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

std::vector<std::string> split(const std::string& t, char c) {
  std::vector<std::string> out;
  size_t at = 0;
  for (;;) {
    size_t n = t.find(c, at);
    out.push_back(t.substr(at, n == std::string::npos ? n : n - at));
    if (n == std::string::npos) return out;
    at = n + 1;
  }
}

std::optional<std::string> slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return std::nullopt;
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void fsync_write(int fd, const std::string& data) {
  size_t done = 0;
  while (done < data.size()) {
    ssize_t n = ::write(fd, data.data() + done, data.size() - done);
    if (n <= 0) throw std::runtime_error(std::string("write: ") + strerror(errno));
    done += n;
  }
  fsync(fd);
}

struct Fd {
  int fd;
  explicit Fd(int f) : fd(f) {}
  ~Fd() { if (fd >= 0) close(fd); }
  Fd(const Fd&) = delete;
  Fd(Fd&& o) noexcept : fd(o.fd) { o.fd = -1; }
};

Fd open_or_throw(const std::string& path, int flags) {
  Fd f(open(path.c_str(), flags));
  if (f.fd < 0) throw std::runtime_error(path + ": " + strerror(errno));
  return f;
}

struct Proc {
  int rc;
  std::string out, err;
};

// Run a command with MTOOLS_SKIP_CHECK=1 (as the Python tool did); stdout and stderr land in temp files.
Proc run(const std::vector<std::string>& argv, bool mtools = true) {
  char o[] = "/tmp/stick-out-XXXXXX", e[] = "/tmp/stick-err-XXXXXX";
  int fo = mkstemp(o), fe = mkstemp(e);
  if (fo < 0 || fe < 0) throw std::runtime_error("mkstemp failed");
  pid_t pid = fork();
  if (pid < 0) throw std::runtime_error("fork failed");
  if (pid == 0) {
    int in = open("/dev/null", O_RDONLY);
    dup2(in, 0);
    dup2(fo, 1);
    dup2(fe, 2);
    if (mtools) {
      setenv("MTOOLS_SKIP_CHECK", "1", 1);
      setenv("MTOOLS_NO_VFAT", "0", 1);
    }
    std::vector<char*> a;
    for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  int st = 0;
  waitpid(pid, &st, 0);
  Proc p;
  p.rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
  p.out = slurp(o).value_or("");
  p.err = slurp(e).value_or("");
  close(fo); close(fe);
  unlink(o); unlink(e);
  return p;
}

std::vector<std::string> list_directory(const std::string& p) {
  std::vector<std::string> out;
  if (DIR* d = opendir(p.c_str())) {
    while (dirent* e = readdir(d))
      if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) out.push_back(e->d_name);
    closedir(d);
  }
  return out;
}

uint64_t file_size(const std::string& path) {
  struct stat st;
  if (stat(path.c_str(), &st) != 0) throw std::runtime_error(path + ": " + strerror(errno));
  return st.st_size;
}

bool is_dir(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool exists(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0;
}

}  // namespace

std::string padded(const std::string& data, size_t size) {
  if (data.size() > size) throw Bad("content does not fit its preallocated file");
  return data + std::string(size - data.size(), '\n');
}

uint32_t fnv1a(const std::string& data) {
  uint32_t h = 2166136261u;
  for (unsigned char b : data) h = (h ^ b) * 16777619u;
  return h;
}

std::vector<Experiment> parse_experiments(const std::string& text) {
  static const std::regex header(R"(\[([A-Za-z0-9_.-]{1,48})\])"), setting(R"([A-Za-z0-9_.-]+\s*=.*)"),
      unset(R"(unset\s+[A-Za-z0-9_.-]+)"), readconf(R"(read-conf\s+\S+)");
  std::vector<Experiment> exps;
  bool have = false;
  for (auto& raw : splitlines(text)) {
    std::string line = strip(raw);
    if (line.empty() || line[0] == '#') continue;
    std::smatch m;
    if (std::regex_match(line, m, header)) {
      exps.push_back({m[1], {}});
      have = true;
      continue;
    }
    if (!have) throw Bad("settings must follow an [experiment] header");
    bool printable = std::all_of(line.begin(), line.end(), [](unsigned char c) { return c >= 32 && c <= 126; });
    if (line.size() > 79 || !printable) throw Bad("line too long or not printable ASCII: '" + line + "'");
    if (!(std::regex_match(line, setting) || std::regex_match(line, unset) || std::regex_match(line, readconf)))
      throw Bad("not name=value, unset or read-conf: '" + line + "'");
    exps.back().lines.push_back(line);
  }
  if (exps.size() > 9999) throw Bad("at most 9999 experiments");
  return exps;
}

GptPart gpt_partition(const std::string& image, const std::string& name) {
  Fd f = open_or_throw(image, O_RDONLY);
  auto rd = [&](uint64_t off, size_t n) {
    std::string b(n, '\0');
    ssize_t got = pread(f.fd, b.data(), n, off);
    if (got < 0) got = 0;
    b.resize(got);
    return b;
  };
  std::string hdr = rd(512, 92);
  if (hdr.compare(0, 8, "EFI PART") != 0) throw Bad(image + ": no GPT");
  uint64_t lba = le64(hdr, 72);
  uint32_t count = le32(hdr, 80), size = le32(hdr, 84);
  std::string table = rd(lba * 512, (size_t)count * size);
  for (uint32_t i = 0; i < count && (i + 1) * (size_t)size <= table.size(); i++) {
    std::string e = table.substr((size_t)i * size, size);
    if (e.compare(0, 16, std::string(16, '\0')) == 0) continue;
    uint64_t first = le64(e, 32), last = le64(e, 40);
    std::string pname;
    for (size_t k = 56; k + 1 < 128 && k + 1 < e.size(); k += 2) {
      uint16_t u = le16(e, k);
      if (!u) break;
      pname += u < 0x80 ? (char)u : '?';
    }
    if (pname == name) return {int(i + 1), first, last - first + 1};
  }
  throw Bad(image + ": no GPT partition named " + name);
}

// ---- FAT32
Fat32::Fat32(int fd, uint64_t part_off) : fd_(fd), part_off_(part_off) {
  std::string bs = pread_(0, 512);
  bps = le16(bs, 11);
  spc = (uint8_t)bs[13];
  reserved = le16(bs, 14);
  nfats = (uint8_t)bs[16];
  fatsz = le32(bs, 36);
  root = le32(bs, 44);
  uint64_t total = le16(bs, 19) ? le16(bs, 19) : le32(bs, 32);
  if (bs.compare(510, 2, "\x55\xaa") != 0 || bs.compare(82, 5, "FAT32") != 0 ||
      !(bps == 512 || bps == 1024 || bps == 2048 || bps == 4096) || spc == 0 || fatsz == 0)
    throw Bad("DATRACE is not a FAT32 volume");
  cluster = (uint64_t)bps * spc;
  data_off = (uint64_t)(reserved + nfats * fatsz) * bps;
  nclusters = (total * bps - data_off) / cluster;
  fat_ = pread_((uint64_t)reserved * bps, (size_t)fatsz * bps);
}

std::string Fat32::pread_(uint64_t off, size_t size) const {
  std::string b(size, '\0');
  size_t done = 0;
  while (done < size) {
    ssize_t n = pread(fd_, b.data() + done, size - done, part_off_ + off + done);
    if (n <= 0) throw Bad("short read");
    done += n;
  }
  return b;
}

uint32_t Fat32::next(uint32_t c) const {
  if ((uint64_t)c * 4 + 4 > fat_.size()) throw Bad("bad cluster chain");
  return le32(fat_, (size_t)c * 4) & 0x0FFFFFFF;
}

std::vector<uint32_t> Fat32::chain(uint32_t first) const {
  std::vector<uint32_t> out;
  uint32_t c = first;
  while (c >= 2 && c < 0x0FFFFFF7) {
    if (c >= nclusters + 2 || out.size() > nclusters) throw Bad("bad cluster chain");
    out.push_back(c);
    c = next(c);
  }
  return out;
}

std::vector<Fat32::Entry> Fat32::entries(uint32_t first) const {
  std::string data;
  for (uint32_t c : chain(first)) data += pread_(offset(c), cluster);
  std::vector<Entry> out;
  for (size_t i = 0; i + 32 <= data.size(); i += 32) {
    std::string e = data.substr(i, 32);
    unsigned char e0 = e[0], attr = e[11];
    if (e0 == 0) break;
    if (e0 == 0xE5 || attr == 0x0F || (attr & 0x08)) continue;
    std::string name = rstrip(e.substr(0, 8), " \t\n\r\f\v"), ext = rstrip(e.substr(8, 3), " \t\n\r\f\v");
    uint32_t clus = (uint32_t)le16(e, 20) << 16 | le16(e, 26);
    out.push_back({upper(name + (ext.empty() ? "" : "." + ext)), attr, clus, le32(e, 28)});
  }
  return out;
}

std::optional<std::tuple<uint32_t, uint32_t, bool>> Fat32::lookup(const std::string& path) const {
  uint32_t cur = root;
  std::vector<std::string> parts;
  for (auto& p : split(upper(path), '/'))
    if (!p.empty()) parts.push_back(p);
  for (size_t i = 0; i < parts.size(); i++) {
    bool found = false;
    for (auto& e : entries(cur)) {
      if (e.name != parts[i]) continue;
      if (i == parts.size() - 1) return std::make_tuple(e.cluster, e.size, bool(e.attr & 0x10));
      cur = e.cluster;
      found = true;
      break;
    }
    if (!found) return std::nullopt;
  }
  return std::nullopt;
}

std::vector<std::string> Fat32::listdir(const std::string& path) const {
  auto hit = lookup(path);
  std::vector<std::string> out;
  if (!hit || !std::get<2>(*hit)) return out;
  for (auto& e : entries(std::get<0>(*hit)))
    if (e.name[0] != '.') out.push_back(e.name);
  return out;
}

std::pair<uint64_t, uint64_t> Fat32::extent(const std::string& path) const {
  auto hit = lookup(path);
  if (!hit || std::get<2>(*hit)) throw Bad(path + ": missing");
  uint32_t first = std::get<0>(*hit), size = std::get<1>(*hit);
  auto ch = chain(first);
  for (size_t i = 0; i < ch.size(); i++)
    if (ch[i] != first + i) throw Bad(path + ": not contiguous");
  if (size == 0 || ch.size() * cluster < size) throw Bad(path + ": not preallocated");
  return {offset(first), size};
}

// ---- the block map
std::string make_map(uint64_t part_lba, uint64_t part_sectors, uint64_t data_off,
                     const std::vector<std::tuple<std::string, uint64_t, uint64_t>>& files) {
  std::string text = MAP_TAG + fmt("\npart_lba=%llu\npart_sectors=%llu\ndata_off=%llu\n", (unsigned long long)part_lba,
                                   (unsigned long long)part_sectors, (unsigned long long)data_off);
  for (auto& f : files)
    text += fmt("file=%s off=%llu size=%llu\n", std::get<0>(f).c_str(), (unsigned long long)std::get<1>(f),
                (unsigned long long)std::get<2>(f));
  return text + fmt("sum=%08x\n", fnv1a(text));
}

ParsedMap parse_map(const std::string& in) {
  for (unsigned char c : in)
    if (c >= 0x80) throw Bad("block map is not ASCII");
  size_t last = in.find_last_not_of(std::string("\n\0", 2));  // rstrip("\n\0")
  std::string text = last == std::string::npos ? "" : in.substr(0, last + 1);
  auto lines = split(text, '\n');
  if (lines[0] != MAP_TAG) throw Bad("not a v1 block map");
  static const std::regex sumre("sum=([0-9a-f]{1,8})"), kre("(part_lba|part_sectors|data_off)=([0-9]+)"),
      fre("file=([!-~]+) off=([0-9]+) size=([0-9]+)");
  std::smatch m;
  std::string body = text.substr(0, text.size() - lines.back().size());
  if (!std::regex_match(lines.back(), m, sumre) || std::stoul(m[1], nullptr, 16) != fnv1a(body))
    throw Bad("block map checksum mismatch");
  ParsedMap out;
  bool have_lba = false, have_sectors = false, have_data = false;
  for (size_t i = 1; i + 1 < lines.size(); i++) {
    const std::string& line = lines[i];
    std::smatch k, f;
    if (std::regex_match(line, k, kre)) {
      uint64_t v = std::stoull(k[2]);
      if (k[1] == "part_lba") { out.part_lba = v; have_lba = true; }
      else if (k[1] == "part_sectors") { out.part_sectors = v; have_sectors = true; }
      else { out.data_off = v; have_data = true; }
    } else if (std::regex_match(line, f, fre) && f[1].str().find('\\') == std::string::npos) {
      if (!have_data || !have_sectors) throw Bad("block map is missing fields");
      uint64_t off = std::stoull(f[2]), size = std::stoull(f[3]);
      if (off % 512 || off < out.data_off || !(size > 0 && size <= MAP_SIZE) || off + size > out.part_sectors * 512)
        throw Bad("extent outside the data area: " + line);
      for (auto& kv : out.files)
        if (off < kv.second.first + kv.second.second && kv.second.first < off + size)
          throw Bad("overlapping extents: " + line);
      out.files[upper(f[1])] = {off, size};
    } else {
      throw Bad("bad block map line: '" + line + "'");
    }
  }
  if (out.files.empty() || !have_lba || !have_sectors || !have_data) throw Bad("block map is missing fields");
  return out;
}

namespace {
std::pair<std::string, std::pair<uint64_t, uint64_t>> compute_map(const std::string& image) {
  GptPart p = gpt_partition(image);
  Fd f = open_or_throw(image, O_RDONLY);
  Fat32 fat(f.fd, p.first * 512);
  std::vector<std::string> names{"STATE.TXT"};
  auto traces = fat.listdir("TRACES");
  std::sort(traces.begin(), traces.end());
  static const std::regex slot(R"(\d{4}\.TXT)");
  for (auto& n : traces)
    if (std::regex_match(n, slot)) names.push_back("TRACES/" + n);
  std::vector<std::tuple<std::string, uint64_t, uint64_t>> files;
  for (auto& n : names) {
    auto e = fat.extent(n);
    files.emplace_back(n, e.first, e.second);
  }
  return {make_map(p.first, p.count, fat.data_off, files), fat.extent(MAP_NAME)};
}
}  // namespace

std::string write_map(const std::string& image) {
  auto [text, ext] = compute_map(image);
  if (text.size() > ext.second) throw Bad(MAP_NAME + " is too small for the map");
  GptPart p = gpt_partition(image);
  {
    Fd f = open_or_throw(image, O_RDWR);
    std::string data = padded(text, ext.second);
    if (pwrite(f.fd, data.data(), data.size(), p.first * 512 + ext.first) != (ssize_t)data.size())
      throw std::runtime_error("short write to " + image);
    fsync(f.fd);
  }
  check_map(image);
  return text;
}

ParsedMap check_map(const std::string& image) {
  auto [text, ext] = compute_map(image);
  GptPart p = gpt_partition(image);
  Fd f = open_or_throw(image, O_RDONLY);
  std::string stored(ext.second, '\0');
  if (pread(f.fd, stored.data(), stored.size(), p.first * 512 + ext.first) != (ssize_t)stored.size())
    throw Bad("short read");
  ParsedMap parsed = parse_map(stored);
  if (rstrip(stored, "\n") != rstrip(text, "\n")) throw Bad("SLOTS.MAP does not match the files on the volume");
  return parsed;
}

// ---- Volume
Volume::Volume(const std::string& target) {
  if (is_dir(target)) {
    dir = target;
    return;
  }
  image_ = target;
  GptPart p = gpt_partition(target);
  part_off_ = p.first * 512;
  spec_ = target + "@@" + std::to_string(part_off_);
  try {
    map = check_map(target);
  } catch (const Bad& e) {
    if (read(MAP_NAME)) throw Exit(target + ": " + MAP_NAME + " is invalid (" + e.what() + "); run write-map");
  }
}

void Volume::rewrite(const std::string& path, const std::string& raw, size_t size) {
  std::string data = padded(raw, size);
  if (dir) {
    std::string p = *dir + "/" + path;
    if (exists(p) && file_size(p) == size) {  // no truncation: same clusters
      Fd f = open_or_throw(p, O_RDWR);
      fsync_write(f.fd, data);
    } else {
      write(path, data);
    }
    return;
  }
  const std::pair<uint64_t, uint64_t>* ext = nullptr;
  if (map) {
    auto it = map->files.find(upper(path));
    if (it != map->files.end()) ext = &it->second;
  }
  if (!ext) {
    write(path, data);
    return;
  }
  if (ext->second != size)
    throw Bad(path + ": SLOTS.MAP says " + std::to_string(ext->second) + " bytes, expected " + std::to_string(size));
  Fd f = open_or_throw(image_, O_RDWR);
  if (pwrite(f.fd, data.data(), data.size(), part_off_ + ext->first) != (ssize_t)data.size())
    throw std::runtime_error("short write to " + image_);
  fsync(f.fd);
}

std::optional<std::string> Volume::read(const std::string& path) {
  if (dir) return slurp(*dir + "/" + path);
  Proc r = run({"mtype", "-i", spec_, "::/" + path});
  if (r.rc == 0) return r.out;
  return std::nullopt;
}

void Volume::write(const std::string& path, const std::string& data) {
  if (dir) {
    std::string p = *dir + "/" + path;
    auto slash = path.rfind('/');
    if (slash != std::string::npos) {
      std::string d = *dir;
      for (auto& part : split(path.substr(0, slash), '/')) {
        d += "/" + part;
        ::mkdir(d.c_str(), 0777);
      }
    }
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << data;
    if (!f) throw std::runtime_error(p + ": cannot write");
    return;
  }
  char t[] = "/tmp/stick-data-XXXXXX";
  int fd = mkstemp(t);
  if (fd < 0) throw std::runtime_error("mkstemp failed");
  try {
    fsync_write(fd, data);
  } catch (...) { close(fd); unlink(t); throw; }
  close(fd);
  Proc r = run({"mcopy", "-o", "-i", spec_, t, "::/" + path});
  unlink(t);
  if (r.rc) throw std::runtime_error(r.err);
}

void Volume::mkdir(const std::string& path) {
  if (dir) ::mkdir((*dir + "/" + path).c_str(), 0777);
  else run({"mmd", "-i", spec_, "::/" + path});
}

std::vector<std::string> Volume::listdir(const std::string& path) {
  std::vector<std::string> out;
  if (dir) {
    std::string p = *dir + "/" + path;
    if (!exists(p)) return out;
    for (auto& n : list_directory(p)) out.push_back(upper(n));
    std::sort(out.begin(), out.end());
    return out;
  }
  Proc r = run({"mdir", "-b", "-i", spec_, "::/" + path});
  for (auto& l : splitlines(r.out)) {
    std::string s = strip(l);
    if (s.empty()) continue;
    auto slash = s.rfind('/');
    out.push_back(upper(slash == std::string::npos ? s : s.substr(slash + 1)));
  }
  std::sort(out.begin(), out.end());
  return out;
}

void Volume::remove(const std::string& path) {
  if (dir) unlink((*dir + "/" + path).c_str());
  else run({"mdel", "-i", spec_, "::/" + path});
}

// ---- commands
namespace {

std::string read_str(Volume& v, const std::string& p) { return v.read(p).value_or(""); }

struct State {
  long next = 1, traces = 0;
  std::string pending;
  long epoch = 0;
};

long to_int(const std::string& s, long dflt) {
  if (s.empty()) return dflt;
  size_t used = 0;
  long v = std::stol(s, &used);  // like int(): throws on junk
  if (used != s.size()) throw Bad("invalid literal for int(): '" + s + "'");
  return v;
}

State read_state(Volume& vol) {
  std::string raw = read_str(vol, "STATE.TXT");
  std::map<std::string, std::string> kv;
  for (auto& l : splitlines(raw)) {
    auto eq = l.find('=');
    if (eq != std::string::npos) kv[l.substr(0, eq)] = l.substr(eq + 1);
  }
  State s;
  s.next = to_int(strip(kv["next"]), 1);
  s.traces = to_int(strip(kv["traces"]), 0);
  s.pending = kv["pending"];
  s.epoch = to_int(strip(kv["epoch"]), 0);
  return s;
}

long new_epoch() {
  std::random_device rd;
  return 1 + (long)(((uint64_t)rd() << 32 | rd()) % ((1ULL << 31) - 1));
}

void write_state(Volume& vol, const State& s) {
  std::string text = fmt("next=%ld\ntraces=%ld\npending=%s\n", s.next, s.traces, s.pending.c_str());
  if (s.epoch) text += fmt("epoch=%ld\n", s.epoch);
  vol.rewrite("STATE.TXT", text, STATE_SIZE);
}

void empty_slots(Volume& vol) {
  for (int i = 1; i <= SLOTS; i++) vol.rewrite(fmt("TRACES/%04d.TXT", i), EMPTY, SLOT_SIZE);
}

[[noreturn]] void die(const std::string& m) { throw Exit(m); }

void cmd_add_partition(const std::string& image, long size_mib, std::ostream& out) {
  try {
    gpt_partition(image);
    die(image + " already has a " + LABEL + " partition");
  } catch (const Bad&) {
  }
  if (truncate(image.c_str(), file_size(image) + (uint64_t)size_mib * 1024 * 1024) != 0)
    throw std::runtime_error(image + ": " + strerror(errno));
  if (run({"sgdisk", "-e", image}, false).rc) die("sgdisk -e failed");
  if (run({"sgdisk", "-n", "0:0:0", "-t", "0:0700", "-c", "0:" + LABEL, image}, false).rc) die("sgdisk -n failed");
  GptPart p = gpt_partition(image);
  char dirt[] = "/tmp/stick-fat-XXXXXX";
  if (!mkdtemp(dirt)) throw std::runtime_error("mkdtemp failed");
  std::string fs = std::string(dirt) + "/fat.img";
  try {
    { std::ofstream(fs, std::ios::binary); }
    if (truncate(fs.c_str(), p.count * 512) != 0) throw std::runtime_error("truncate failed");
    if (run({"mkfs.fat", "-F", "32", "-n", LABEL, fs}, false).rc) die("mkfs.fat failed");
    Fd src = open_or_throw(fs, O_RDONLY), dst = open_or_throw(image, O_RDWR);
    std::string buf(1 << 20, '\0');
    uint64_t off = 0;
    for (ssize_t n; (n = pread(src.fd, buf.data(), buf.size(), off)) > 0; off += n)
      if (pwrite(dst.fd, buf.data(), n, p.first * 512 + off) != n) throw std::runtime_error("short write");
  } catch (...) {
    unlink(fs.c_str());
    rmdir(dirt);
    throw;
  }
  unlink(fs.c_str());
  rmdir(dirt);
  out << image << ": partition " << p.num << " " << LABEL << ", " << p.count * 512 / 1048576 << " MiB FAT32\n";
}

void cmd_init(const std::string& target, std::ostream& out) {
  Volume vol(target);
  vol.write("DATRACE.TAG", TAG);
  vol.mkdir("QUEUE");
  vol.mkdir("TRACES");
  vol.mkdir("DUMPS");
  empty_slots(vol);
  State s;
  s.epoch = new_epoch();
  write_state(vol, s);
  if (!vol.read(MAP_NAME)) vol.write(MAP_NAME, padded("(block map not written yet)\n", MAP_SIZE));
  if (!vol.dir) {
    write_map(target);
    out << "initialized: " << SLOTS << " trace slots, empty queue, " << MAP_NAME << " written\n";
  } else {
    out << "initialized: " << SLOTS << " trace slots, empty queue; run write-map on the device for raw loader writes\n";
  }
}

void cmd_queue(const std::string& target, const std::string& file, bool reset, std::ostream& out) {
  Volume vol(target);
  if (read_str(vol, "DATRACE.TAG") != TAG) die("not an initialized DATRACE volume; run init first");
  auto text = slurp(file);
  if (!text) die(file + ": cannot read");
  auto exps = parse_experiments(*text);
  for (auto& n : vol.listdir("QUEUE")) vol.remove("QUEUE/" + n);
  State state = read_state(vol);
  if (reset) {
    empty_slots(vol);
    state.traces = 0;
  }
  int i = 0;
  for (auto& e : exps) {
    std::string body = "# experiment: " + e.name + "\n";
    for (size_t k = 0; k < e.lines.size(); k++) body += (k ? "\n" : "") + e.lines[k];
    vol.write(fmt("QUEUE/%04d.CNF", ++i), body + "\n");
  }
  state.next = 1;
  state.pending.clear();
  state.epoch = new_epoch();
  write_state(vol, state);
  if (vol.map) check_map(target);
  out << "queued " << exps.size() << " experiments; traces continue after " << state.traces << "\n";
}

void cmd_keys(const std::string& target, const std::string& keyfile, bool replace, std::ostream& out) {
  Volume vol(target);
  if (read_str(vol, "DATRACE.TAG") != TAG) die("not an initialized DATRACE volume");
  auto text = slurp(keyfile);
  if (!text) die(keyfile + ": cannot read");
  std::vector<std::string> lines;
  for (auto& raw : splitlines(*text)) {
    std::string line = strip(raw);
    if (line.empty() || line[0] == '#') continue;
    bool typed = line.rfind("ssh-", 0) == 0 || line.rfind("ecdsa-", 0) == 0 || line.rfind("sk-", 0) == 0;
    if (line.find("PRIVATE KEY") != std::string::npos || !typed)
      die(keyfile + ": not a public key line: " + line.substr(0, 30) + "...");
    lines.push_back(line);
  }
  if (lines.empty()) die(keyfile + ": no public keys");
  std::vector<std::string> merged;
  if (!replace)
    for (auto& l : splitlines(read_str(vol, "KEYS/authorized_keys")))
      if (!strip(l).empty()) merged.push_back(l);
  std::vector<std::string> old = merged;
  for (auto& l : lines)
    if (std::find(old.begin(), old.end(), l) == old.end()) merged.push_back(l);
  vol.mkdir("KEYS");
  std::string body;
  for (size_t i = 0; i < merged.size(); i++) body += (i ? "\n" : "") + merged[i];
  vol.write("KEYS/authorized_keys", body + "\n");
  out << "KEYS/authorized_keys now holds " << merged.size() << " key(s)\n";
}

void cmd_network(const std::string& target, std::ostream& out) {
  Volume vol(target);
  auto addr = vol.read("ADDRESS.TXT");
  if (!addr) die("no ADDRESS.TXT: no boot has handed over to the debugger");
  out << *addr;
  out << "host key file on the stick: " << (vol.read("KEYS/ssh_host_ed25519_key.pub") ? "yes" : "no") << "\n";
}

void cmd_status(const std::string& target, std::ostream& out) {
  Volume vol(target);
  State s = read_state(vol);
  size_t queued = 0;
  for (auto& n : vol.listdir("QUEUE"))
    if (n.size() >= 4 && n.compare(n.size() - 4, 4, ".CNF") == 0) queued++;
  out << fmt("next experiment: %04ld of %zu; pending: %s; traces filed: %ld; epoch ", s.next, queued,
             s.pending.empty() ? "-" : s.pending.c_str(), s.traces)
      << (s.epoch ? std::to_string(s.epoch) : "-") << "\n";
  if (!vol.dir)
    out << "block map: "
        << (vol.map ? std::to_string(vol.map->files.size()) + " files, raw loader writes"
                    : "none (loader uses the FAT driver)")
        << "\n";
}

void cmd_traces(const std::string& target, const std::string& outdir, bool all, std::ostream& out) {
  Volume vol(target);
  std::vector<std::string> names;
  for (auto& n : vol.listdir("TRACES"))
    if (n.size() >= 4 && n.compare(n.size() - 4, 4, ".TXT") == 0) names.push_back(n);
  if (!outdir.empty()) {
    std::string d;
    for (auto& part : split(outdir, '/')) {
      d += part + "/";
      if (!part.empty()) ::mkdir(d.c_str(), 0777);
    }
  }
  if ((int)names.size() >= SLOTS) {
    long n = read_state(vol).traces;
    if ((long)names.size() > n) names.resize(n);
  }
  int shown = 0;
  for (auto& name : names) {
    std::string raw = read_str(vol, "TRACES/" + name);
    
    std::string text = rstrip(utf8_replace(raw), "\n") + "\n";
    if (text.compare(0, EMPTY.size(), EMPTY) == 0) continue;
    shown++;
    auto [exp, status, last, loader] = summarize(text);
    out << name << ": experiment " << exp << "\n    " << status << "\n    last step: " << last << "\n";
    if (!loader.empty()) out << "    loader: " << loader << "\n";
    if (all) out << text << "\n";
    if (!outdir.empty()) {
      std::ofstream f(outdir + "/" + name, std::ios::binary);
      f << text;
    }
  }
  if (!shown) out << "no traces filed\n";
}

void cmd_esp(const std::string& image, std::ostream& out) {  // first sector and count of the EFI system partition
  static const unsigned char ESP[16] = {0x28, 0x73, 0x2a, 0xc1, 0x1f, 0xf8, 0xd2, 0x11,
                                         0xba, 0x4b, 0x00, 0xa0, 0xc9, 0x3e, 0xc9, 0x3b};
  Fd f = open_or_throw(image, O_RDONLY);
  std::string hdr(92, '\0');
  if (pread(f.fd, hdr.data(), 92, 512) != 92 || hdr.compare(0, 8, "EFI PART") != 0) die("no GPT");
  uint64_t lba = le64(hdr, 72);
  uint32_t count = le32(hdr, 80), size = le32(hdr, 84);
  std::string table((size_t)count * size, '\0');
  ssize_t got = pread(f.fd, table.data(), table.size(), lba * 512);
  table.resize(got < 0 ? 0 : got);
  for (uint32_t i = 0; (i + 1) * (size_t)size <= table.size(); i++) {
    if (table.compare((size_t)i * size, 16, std::string((const char*)ESP, 16)) == 0) {
      uint64_t first = le64(table, (size_t)i * size + 32), last = le64(table, (size_t)i * size + 40);
      out << first << " " << last - first + 1 << "\n";
      return;
    }
  }
  die("no EFI system partition");
}

}  // namespace



std::tuple<std::string, std::string, std::string, std::string> summarize(const std::string& text) {
  auto find = [&](const std::string& prefix) -> std::optional<std::string> {
    size_t at = 0;
    while (at <= text.size()) {
      size_t nl = text.find('\n', at);
      std::string line = text.substr(at, nl == std::string::npos ? nl : nl - at);
      if (line.compare(0, prefix.size(), prefix) == 0) return line.substr(prefix.size());
      if (nl == std::string::npos) break;
      at = nl + 1;
    }
    return std::nullopt;
  };
  auto exp = find("experiment: "), status = find("Status: "), last = find("Last step: "), nv = find("nvram: "),
       loader = find("loader now: ");
  return {exp.value_or("?"), status ? *status : nv.value_or("?"), last.value_or(""), loader.value_or("")};
}

std::vector<std::string> ring(const std::string& text) {
  static const std::regex head(R"(NVRAM breadcrumb ring, [0-9]+ newest \(oldest first\):)");
  std::vector<std::string> lines = split(text, '\n'), out;
  for (size_t i = 0; i + 1 < lines.size(); i++) {  // lines[i] ends in a newline
    if (!std::regex_match(lines[i], head)) continue;
    for (size_t j = i + 1; j + 1 < lines.size() && lines[j].rfind("  ", 0) == 0; j++) out.push_back(strip(lines[j]));
    return out;
  }
  return out;
}

int stick_main(const std::vector<std::string>& argv, std::ostream& out) {
  if (argv.empty()) die("usage: stick COMMAND ... (add-partition init write-map check-map queue status traces keys network esp)");
  const std::string& cmd = argv[0];
  std::vector<std::string> pos;
  bool flag_reset = false, flag_all = false, flag_replace = false;
  std::string opt_out;
  long size_mib = 256;
  for (size_t i = 1; i < argv.size(); i++) {
    const std::string& a = argv[i];
    if (a == "--reset-traces" && cmd == "queue") flag_reset = true;
    else if (a == "--all" && cmd == "traces") flag_all = true;
    else if (a == "--replace" && cmd == "keys") flag_replace = true;
    else if (a == "--out" && cmd == "traces" && i + 1 < argv.size()) opt_out = argv[++i];
    else if (a == "--size-mib" && cmd == "add-partition" && i + 1 < argv.size()) size_mib = to_int(argv[++i], 256);
    else if (a.size() > 1 && a[0] == '-') die("stick " + cmd + ": unknown option " + a);
    else pos.push_back(a);
  }
  auto need = [&](size_t n) {
    if (pos.size() != n) die("stick " + cmd + ": wrong number of arguments");
  };
  try {
    if (cmd == "add-partition") { need(1); cmd_add_partition(pos[0], size_mib, out); }
    else if (cmd == "init") { need(1); cmd_init(pos[0], out); }
    else if (cmd == "status") { need(1); cmd_status(pos[0], out); }
    else if (cmd == "write-map") {
      need(1);
      std::string text = write_map(pos[0]);
      size_t n = 0;
      for (size_t at = 0; (at = text.find("file=", at)) != std::string::npos; at += 5) n++;
      out << pos[0] << ": " << MAP_NAME << " lists " << n << " contiguous files\n";
    } else if (cmd == "check-map") {
      need(1);
      ParsedMap m = check_map(pos[0]);
      out << pos[0] << ": " << MAP_NAME << " ok, " << m.files.size() << " files, partition at sector " << m.part_lba << "\n";
    } else if (cmd == "keys") { need(2); cmd_keys(pos[0], pos[1], flag_replace, out); }
    else if (cmd == "network") { need(1); cmd_network(pos[0], out); }
    else if (cmd == "queue") { need(2); cmd_queue(pos[0], pos[1], flag_reset, out); }
    else if (cmd == "traces") { need(1); cmd_traces(pos[0], opt_out, flag_all, out); }
    else if (cmd == "esp") { need(1); cmd_esp(pos[0], out); }
    else die("stick: unknown command " + cmd);
  } catch (const Exit&) {
    throw;
  } catch (const std::exception& e) {
    throw Exit(std::string("stick ") + cmd + ": " + e.what());
  }
  return 0;
}

}  // namespace bt
