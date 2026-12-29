#include "hwprobe.h"

#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __FreeBSD__
#include <sys/disk.h>
#endif

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace hwprobe {
namespace {

std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::vector<std::string> lines(const std::string &t) {
  std::vector<std::string> out;
  std::istringstream in(t);
  std::string l;
  while (std::getline(in, l)) out.push_back(l);
  return out;
}
bool starts(const std::string &s, const std::string &p) { return s.rfind(p, 0) == 0; }
std::string lower(std::string s) {
  for (auto &c : s) c = (char)tolower((unsigned char)c);
  return s;
}
bool contains_ci(const std::string &h, const std::string &n) { return lower(h).find(lower(n)) != std::string::npos; }
uint64_t parse_u64(const std::string &s) {
  uint64_t v = 0;
  for (char c : s) { if (!isdigit((unsigned char)c)) break; v = v * 10 + (uint64_t)(c - '0'); }
  return v;
}
uint32_t le32(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
uint64_t le64(const unsigned char *p) { return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32; }
uint16_t le16(const unsigned char *p) { return (uint16_t)(p[0] | p[1] << 8); }

void json_string(std::string &out, const std::string &s) {
  out += '"';
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else if (c >= 0x80) out += '?';   // the consumers read ASCII; model strings from firmware are not guaranteed UTF-8
        else out += (char)c;
    }
  }
  out += '"';
}

void dump(const Json &j, std::string &out, bool pretty, int depth) {
  auto nl = [&](int d) { if (pretty) { out += '\n'; out.append((size_t)d * 2, ' '); } };
  switch (j.type) {
    case Json::Null: out += "null"; break;
    case Json::Bool: out += j.b ? "true" : "false"; break;
    case Json::Int: out += std::to_string(j.i); break;
    case Json::Str: json_string(out, j.s); break;
    case Json::Arr:
      out += '[';
      for (size_t k = 0; k < j.a.size(); k++) { if (k) out += ','; nl(depth + 1); dump(j.a[k], out, pretty, depth + 1); }
      if (!j.a.empty()) nl(depth);
      out += ']';
      break;
    case Json::Obj:
      out += '{';
      for (size_t k = 0; k < j.o.size(); k++) {
        if (k) out += ',';
        nl(depth + 1);
        json_string(out, j.o[k].first);
        out += pretty ? ": " : ":";
        dump(j.o[k].second, out, pretty, depth + 1);
      }
      if (!j.o.empty()) nl(depth);
      out += '}';
      break;
  }
}

Json jarr(const std::vector<std::string> &v) {
  Json j = Json::array();
  for (auto &s : v) j.push(Json::str(s));
  return j;
}
const char *tri(Tri t) { return t == Tri::Yes ? "yes" : t == Tri::No ? "no" : "unknown"; }

}  // namespace

std::string Json::dump(bool pretty) const {
  std::string out;
  hwprobe::dump(*this, out, pretty, 0);
  if (pretty) out += '\n';
  return out;
}

std::string hex4(unsigned v) {
  char b[16];
  snprintf(b, sizeof b, "%04x", v);
  return b;
}

std::string human_size(uint64_t bytes) {
  char b[48];
  const char *unit[] = {"B", "KiB", "MiB", "GiB", "TiB"};
  double v = (double)bytes;
  int u = 0;
  while (v >= 1024 && u < 4) { v /= 1024; u++; }
  if (u == 0) snprintf(b, sizeof b, "%llu B", (unsigned long long)bytes);
  else snprintf(b, sizeof b, "%.1f %s", v, unit[u]);
  return b;
}

std::string run_capture(const std::vector<std::string> &argv, int *status) {
  if (status) *status = -1;
  int out[2];
  if (pipe(out) != 0) return "";
  pid_t pid = fork();
  if (pid < 0) { close(out[0]); close(out[1]); return ""; }
  if (pid == 0) {
    dup2(out[1], 1);
    int n = open("/dev/null", O_RDWR);
    if (n >= 0) { dup2(n, 2); dup2(n, 0); }
    close(out[0]); close(out[1]);
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(out[1]);
  std::string text;
  char b[4096];
  ssize_t n;
  while ((n = read(out[0], b, sizeof b)) != 0) { if (n < 0) { if (errno == EINTR) continue; break; } text.append(b, (size_t)n); }
  close(out[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  if (status) *status = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
  return text;
}

std::string read_file(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// ------------------------------------------------------------------ PCI

std::vector<PciDevice> parse_pciconf(const std::string &text) {
  static const std::regex head("^(\\S+)@(\\S+?):\\s+class=0x([0-9a-fA-F]+)\\s.*");
  static const std::regex kv("^\\s+(vendor|device|class|subclass)\\s+=\\s+'?(.*?)'?\\s*$");
  std::vector<PciDevice> out;
  for (auto &line : lines(text)) {
    std::smatch m;
    if (line.find('@') != std::string::npos && std::regex_match(line, m, head)) {
      PciDevice d;
      d.name = m[1];
      d.location = m[2];
      d.cls = (uint32_t)std::stoul(m[3], nullptr, 16);
      auto field = [&](const char *key) -> long {
        size_t p = line.find(std::string(key) + "=0x");
        if (p == std::string::npos) return -1;
        return (long)std::stoul(line.substr(p + strlen(key) + 3), nullptr, 16);
      };
      long v = field("vendor"), dv = field("device"), sv = field("subvendor"), sd = field("subdevice");
      if (v >= 0 && dv >= 0) { d.vendor = (uint16_t)v; d.device = (uint16_t)dv; }
      else {   // the older "chip=0xDDDDVVVV card=0xSSSSVVVV" form
        long chip = field("chip"), card = field("card");
        if (chip >= 0) { d.vendor = (uint16_t)(chip & 0xffff); d.device = (uint16_t)(chip >> 16); }
        if (card >= 0) { sv = card & 0xffff; sd = card >> 16; }
      }
      if (sv >= 0 && sd >= 0) { d.subvendor = (uint16_t)sv; d.subdevice = (uint16_t)sd; d.has_subsystem = true; }
      out.push_back(d);
    } else if (!out.empty() && std::regex_match(line, m, kv)) {
      PciDevice &d = out.back();
      if (m[1] == "vendor") d.vendor_name = m[2];
      else if (m[1] == "device") d.device_name = m[2];
      else if (m[1] == "class") d.class_name = m[2];
      else d.subclass_name = m[2];
    }
  }
  for (auto &d : out) d.role = pci_role(d);
  return out;
}

std::string pci_role(const PciDevice &d) {
  if (d.vendor == 0x106b && (d.device == 0x1801 || d.device == 0x1802)) return "apple-t2";
  if (d.vendor == 0x14e4 && d.device == 0x4464) return "wifi";
  unsigned major = d.cls >> 16, minor = (d.cls >> 8) & 0xff;
  if (major == 0x03) return "gpu";
  if (major == 0x02) {
    if (minor == 0x80) return "wifi";
    std::string n = d.vendor_name + " " + d.device_name;
    if (contains_ci(n, "wireless") || contains_ci(n, "wi-fi") || contains_ci(n, "wifi") || contains_ci(n, "802.11") || contains_ci(n, "wlan")) return "wifi";
    return "ethernet";
  }
  if (major == 0x01 && minor == 0x08) return "nvme";
  if (major == 0x01 && minor == 0x06) return "sata";
  if (major == 0x01 && minor == 0x04) return "raid";
  if (major == 0x0c && minor == 0x03) return "usb";
  if (major == 0x04) return "audio";
  if (major == 0x06) return "bridge";
  return "other";
}

// ------------------------------------------------------------------ storage text

std::vector<GeomDisk> parse_geom_disks(const std::string &text) {
  std::vector<GeomDisk> out;
  GeomDisk cur;
  bool have = false;
  for (auto &line : lines(text)) {
    std::string s = trim(line);
    if (starts(s, "Geom name:")) {
      if (have) out.push_back(cur);
      cur = GeomDisk();
      cur.name = trim(s.substr(10));
      have = !cur.name.empty();
    } else if (!have) {
      continue;
    } else if (starts(s, "Mediasize:")) {
      cur.size = parse_u64(trim(s.substr(10)));
    } else if (starts(s, "Sectorsize:")) {
      cur.sector = (uint32_t)parse_u64(trim(s.substr(11)));
    } else if (starts(s, "descr:")) {
      cur.descr = trim(s.substr(6));
    } else if (starts(s, "ident:")) {
      cur.ident = trim(s.substr(6));
    } else if (starts(s, "rotationrate:")) {
      cur.rotation = trim(s.substr(13));
    }
  }
  if (have) out.push_back(cur);
  return out;
}

std::vector<CamDevice> parse_camcontrol_devlist(const std::string &text) {
  static const std::regex bus("^scbus\\d+ on (\\S+) bus \\d+:.*");
  static const std::regex dev("^<(.*)>\\s+at scbus\\d+ target \\S+ lun \\S+ \\((.*)\\)\\s*$");
  std::vector<CamDevice> out;
  std::string cur;
  for (auto &line : lines(text)) {
    std::smatch m;
    if (std::regex_match(line, m, bus)) { cur = m[1]; continue; }
    if (!std::regex_match(line, m, dev)) continue;
    std::string model = m[1], names = m[2];
    std::istringstream in(names);
    std::string n;
    while (std::getline(in, n, ',')) {
      n = trim(n);
      if (n.empty() || starts(n, "pass")) continue;
      CamDevice c;
      c.name = n;
      c.model = trim(model);
      c.bus = cur;
      c.usb = starts(cur, "umass-sim");
      out.push_back(c);
    }
  }
  return out;
}

std::vector<NvmeController> parse_nvmecontrol_devlist(const std::string &text) {
  static const std::regex ctl("^\\s*(nvme\\d+):\\s*(.*?)\\s*$");
  static const std::regex ns("^\\s+(nvme\\d+ns\\d+)\\s+\\((\\d+)MB\\).*");
  std::vector<NvmeController> out;
  for (auto &line : lines(text)) {
    std::smatch m;
    if (std::regex_match(line, m, ns)) {
      if (!out.empty()) out.back().namespaces.emplace_back(m[1], parse_u64(m[2]) * 1048576ULL);
    } else if (std::regex_match(line, m, ctl)) {
      NvmeController c;
      c.name = m[1];
      c.model = m[2];
      out.push_back(c);
    }
  }
  return out;
}

// ------------------------------------------------------------------ the disk scan

namespace {

struct Dev {
  int fd = -1;
  uint64_t size = 0;
  uint32_t sector = 512;
  ~Dev() { if (fd >= 0) close(fd); }
  // sector-aligned read (device nodes require it); false when short
  bool read(uint64_t off, size_t len, std::string &out) const {
    out.clear();
    if (len == 0) return true;
    if (size && off >= size) return false;
    if (size && off + len > size) len = (size_t)(size - off);
    uint64_t a = off - off % sector;
    size_t span = (size_t)(((off + len - a) + sector - 1) / sector * sector);
    std::string buf(span, '\0');
    size_t got = 0;
    while (got < span) {
      ssize_t n = pread(fd, &buf[got], span - got, (off_t)(a + got));
      if (n < 0) { if (errno == EINTR) continue; return false; }
      if (n == 0) break;
      got += (size_t)n;
    }
    if (got < (size_t)(off - a) + len) return false;
    out = buf.substr((size_t)(off - a), len);
    return true;
  }
};

const unsigned char *u8(const std::string &s) { return reinterpret_cast<const unsigned char *>(s.data()); }

struct GuidName { const char *guid, *name; };
const GuidName kGpt[] = {
    {"C12A7328-F81F-11D2-BA4B-00A0C93EC93B", "efi"},
    {"E3C9E316-0B5C-4DB8-817D-F92DF00215AE", "ms-reserved"},
    {"EBD0A0A2-B9E5-4433-87C0-68B6B72699C7", "ms-basic-data"},
    {"DE94BBA4-06D1-4D40-A16A-BFD50179D6AC", "ms-recovery"},
    {"5808C8AA-7E8F-42E0-85D2-E1E90434CFB3", "ms-ldm-metadata"},
    {"AF9B60A0-1431-4F62-BC68-3311714A69AD", "ms-ldm-data"},
    {"E75CAF8F-F680-4CEE-AFA3-B001E56EFC2D", "ms-storage-spaces"},
    {"516E7CB4-6ECF-11D6-8FF8-00022D09712B", "freebsd-legacy"},
    {"516E7CB5-6ECF-11D6-8FF8-00022D09712B", "freebsd-swap"},
    {"516E7CB6-6ECF-11D6-8FF8-00022D09712B", "freebsd-ufs"},
    {"516E7CB8-6ECF-11D6-8FF8-00022D09712B", "freebsd-vinum"},
    {"516E7CBA-6ECF-11D6-8FF8-00022D09712B", "freebsd-zfs"},
    {"83BD6B9D-7F41-11DC-BE0B-001560B84F0F", "freebsd-boot"},
    {"0FC63DAF-8483-4772-8E79-3D69D8477DE4", "linux-data"},
    {"0657FD6D-A4AB-43C4-84E5-0933C84B4F4F", "linux-swap"},
    {"A19D880F-05FC-4D3B-A006-743F0F84911E", "linux-raid"},
    {"E6D6D379-F507-44C2-A23C-238F2A3DF928", "linux-lvm"},
    {"4F68BCE3-E8CD-4DB1-96E7-FBCAF984B709", "linux-root"},
    {"BC13C2FF-59E6-4262-A352-B275FD6F7172", "linux-boot"},
    {"933AC7E1-2EB4-4F13-B844-0E14E2AEF915", "linux-home"},
    {"7C3457EF-0000-11AA-AA11-00306543ECAC", "apple-apfs"},
    {"48465300-0000-11AA-AA11-00306543ECAC", "apple-hfs"},
    {"426F6F74-0000-11AA-AA11-00306543ECAC", "apple-boot"},
    {"21686148-6449-6E6F-744E-656564454649", "bios-boot"},
};

std::string guid_text(const unsigned char *p) {   // mixed endian: the first three fields are little-endian
  char b[40];
  snprintf(b, sizeof b, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", p[3], p[2], p[1], p[0], p[5], p[4], p[7], p[6], p[8], p[9],
           p[10], p[11], p[12], p[13], p[14], p[15]);
  return b;
}

std::string mbr_type(unsigned t) {
  switch (t) {
    case 0x01: case 0x04: case 0x06: case 0x0e: return "fat";
    case 0x0b: case 0x0c: return "fat32";
    case 0x07: return "ntfs-exfat";
    case 0x27: return "ms-recovery";
    case 0x82: return "linux-swap";
    case 0x83: return "linux-data";
    case 0xa5: return "freebsd";
    case 0xa6: return "openbsd";
    case 0xa9: return "netbsd";
    case 0xaf: return "apple-hfs";
    case 0xee: return "gpt-protective";
    case 0xef: return "efi";
    case 0xfd: return "linux-raid";
    case 0x8e: return "linux-lvm";
    default: { char b[8]; snprintf(b, sizeof b, "0x%02x", t); return b; }
  }
}

// ---- a minimal FAT reader: the vendor directories under /EFI of an EFI system partition
struct Fat {
  const Dev &dev;
  uint64_t base;
  uint32_t bps = 0, spc = 0, reserved = 0, nfats = 0, root_entries = 0, fatsz = 0, root_cluster = 0;
  bool fat32 = false;
  uint64_t data_start = 0, root_start = 0;
  Fat(const Dev &d, uint64_t b) : dev(d), base(b) {}
  bool init(const std::string &bs) {
    if (bs.size() < 64) return false;
    const unsigned char *p = u8(bs);
    bps = le16(p + 11); spc = p[13]; reserved = le16(p + 14); nfats = p[16]; root_entries = le16(p + 17);
    uint32_t fatsz16 = le16(p + 22);
    if (bps < 512 || bps > 4096 || (bps & (bps - 1)) || spc == 0 || nfats == 0 || reserved == 0) return false;
    fat32 = fatsz16 == 0;
    if (fat32) { if (bs.size() < 48) return false; fatsz = le32(p + 36); root_cluster = le32(p + 44); }
    else fatsz = fatsz16;
    uint64_t root_sectors = ((uint64_t)root_entries * 32 + bps - 1) / bps;
    root_start = reserved + (uint64_t)nfats * fatsz;
    data_start = root_start + root_sectors;
    return true;
  }
  uint64_t cluster_off(uint32_t c) const { return base + (data_start + (uint64_t)(c - 2) * spc) * bps; }
  uint32_t next(uint32_t c) const {
    std::string b;
    if (fat32) {
      if (!dev.read(base + (uint64_t)reserved * bps + (uint64_t)c * 4, 4, b)) return 0x0fffffff;
      return le32(u8(b)) & 0x0fffffff;
    }
    if (!dev.read(base + (uint64_t)reserved * bps + (uint64_t)c * 2, 2, b)) return 0xffff;   // FAT16 (FAT12 is not followed)
    return le16(u8(b));
  }
  struct Entry { std::string name; bool dir; uint32_t cluster; };
  // the entries of a directory; cluster 0 = the FAT12/16 root directory
  std::vector<Entry> list(uint32_t cluster) const {
    std::vector<Entry> out;
    std::string data;
    if (cluster == 0 && !fat32) {
      if (!dev.read(base + root_start * bps, std::min<size_t>((size_t)root_entries * 32, 1 << 20), data)) return out;
    } else {
      uint32_t c = cluster == 0 ? root_cluster : cluster;
      for (int n = 0; n < 16 && c >= 2 && c < 0x0ffffff0; n++) {
        std::string part;
        if (!dev.read(cluster_off(c), (size_t)spc * bps, part)) break;
        data += part;
        c = next(c);
        if (!fat32 && c >= 0xfff0) break;
      }
    }
    std::vector<std::u16string> pieces;
    for (size_t o = 0; o + 32 <= data.size(); o += 32) {
      const unsigned char *e = u8(data) + o;
      if (e[0] == 0) break;
      if (e[0] == 0xe5) { pieces.clear(); continue; }
      if (e[11] == 0x0f) {
        std::u16string part;
        static const int offs[] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
        for (int k : offs) { char16_t ch = (char16_t)le16(e + k); if (ch == 0 || ch == 0xffff) break; part += ch; }
        pieces.push_back(part);
        continue;
      }
      if (e[11] & 0x08) { pieces.clear(); continue; }   // volume label
      std::string name;
      if (!pieces.empty()) {
        for (auto it = pieces.rbegin(); it != pieces.rend(); ++it) for (char16_t ch : *it) name += ch < 0x80 ? (char)ch : '?';
      } else {
        name = trim(std::string((const char *)e, 8));
        std::string ext = trim(std::string((const char *)e + 8, 3));
        if (!ext.empty()) name += "." + ext;
      }
      pieces.clear();
      if (name == "." || name == "..") continue;
      out.push_back({name, (e[11] & 0x10) != 0, (uint32_t)le16(e + 26) | (uint32_t)le16(e + 20) << 16});
    }
    return out;
  }
};

std::vector<std::string> efi_vendor_dirs(const Dev &dev, uint64_t off, const std::string &bs) {
  std::vector<std::string> out;
  Fat fat(dev, off);
  if (!fat.init(bs)) return out;
  for (auto &e : fat.list(0)) {
    if (!e.dir || lower(e.name) != "efi") continue;
    for (auto &v : fat.list(e.cluster)) if (v.dir) out.push_back(v.name);
  }
  return out;
}

bool at(const std::string &s, size_t pos, const char *lit, size_t n) { return s.size() >= pos + n && memcmp(s.data() + pos, lit, n) == 0; }

// what is at the start of a volume; `known` is what the partition type already says
void sniff(const Dev &dev, uint64_t off, uint64_t size, Partition &p, bool want_efi_dirs) {
  std::string b;
  if (!dev.read(off, 4096, b)) return;
  const unsigned char *u = u8(b);
  if (at(b, 3, "NTFS    ", 8)) p.fs = "ntfs";
  else if (at(b, 3, "-FVE-FS-", 8)) p.fs = "bitlocker";
  else if (at(b, 3, "EXFAT   ", 8)) p.fs = "exfat";
  else if (at(b, 3, "ReFS\0\0\0\0", 8)) p.fs = "refs";
  else if (b.size() > 512 && u[510] == 0x55 && u[511] == 0xaa && (at(b, 82, "FAT32", 5) || at(b, 54, "FAT1", 4) || at(b, 54, "FAT ", 4))) {
    p.fs = at(b, 82, "FAT32", 5) ? "fat32" : "fat16";
    if (want_efi_dirs || p.type == "efi") p.boot_dirs = efi_vendor_dirs(dev, off, b);
  }
  else if (at(b, 0, "LUKS\xba\xbe", 6)) p.fs = "luks";
  else if (at(b, 32, "NXSB", 4)) p.fs = "apfs";
  else if (at(b, 0, "XFSB", 4)) p.fs = "xfs";
  else if (b.size() >= 4096 && at(b, 4086, "SWAPSPACE2", 10)) p.fs = "swap";
  else if (b.size() >= 1082 && u[1080] == 0x53 && u[1081] == 0xef) p.fs = "ext";
  else if (b.size() >= 1026 && (at(b, 1024, "H+", 2) || at(b, 1024, "HX", 2))) p.fs = "hfs+";
  else if (le32(u) == 0xa92b4efc || (b.size() >= 4100 && le32(u + 4096) == 0xa92b4efc)) p.fs = "linux-raid";
  if (p.fs.empty()) {
    std::string s;
    if (dev.read(off + 65536 + 1372, 4, s) && le32(u8(s)) == 0x19540119) p.fs = "ufs2";
    else if (dev.read(off + 8192 + 1372, 4, s) && le32(u8(s)) == 0x00011954) p.fs = "ufs1";
    else if (dev.read(off + 65536 + 64, 8, s) && at(s, 0, "_BHRfS_M", 8)) p.fs = "btrfs";
  }
  if (p.fs.empty() && p.type == "freebsd-zfs") p.fs = "zfs";
  (void)size;
}

void raid_markers(const Dev &dev, std::vector<std::string> &out) {
  std::string s;
  uint64_t sz = dev.size, sec = dev.sector;
  if (sz < 1 << 20) return;
  auto add = [&](const char *n) { if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n); };
  // mdraid: superblock 1.1 at 0, 1.2 at 4 KiB, 1.0 at the end minus 8 KiB (4 KiB aligned), 0.90 in the last 64 KiB-aligned block
  if (dev.read(0, 4, s) && le32(u8(s)) == 0xa92b4efc) add("mdraid");
  if (dev.read(4096, 4, s) && le32(u8(s)) == 0xa92b4efc) add("mdraid");
  if (dev.read((sz - 8192) & ~4095ULL, 4, s) && le32(u8(s)) == 0xa92b4efc) add("mdraid");
  if (dev.read((sz & ~65535ULL) - 65536, 4, s) && le32(u8(s)) == 0xa92b4efc) add("mdraid");
  // Intel Matrix (IMSM) anchor: the second-last sector
  if (dev.read(sz - 2 * sec, 24, s) && at(s, 0, "Intel Raid ISM Cfg Sig. ", 24)) add("imsm");
  // SNIA DDF anchor header: the last sector, big-endian magic
  if (dev.read(sz - sec, 4, s) && s.size() == 4 && u8(s)[0] == 0xde && u8(s)[1] == 0x11 && u8(s)[2] == 0xde && u8(s)[3] == 0x11) add("ddf");
  // FreeBSD gmirror / graid3 / gstripe labels: the last sector
  if (dev.read(sz - sec, 12, s) && at(s, 0, "GEOM::MIRROR", 12)) add("gmirror");
  if (dev.read(sz - sec, 10, s) && at(s, 0, "GEOM::RAID", 10)) add("graid3");
}

std::string part_label(const std::string &disk, const DiskScan &sc, const Partition &p) {
  return disk + (sc.scheme == "mbr" ? "s" : "p") + std::to_string(p.index);
}

}  // namespace

DiskScan scan_disk(const std::string &path, uint32_t sector) {
  DiskScan sc;
  sc.scheme = "unreadable";
  Dev dev;
  dev.fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (dev.fd < 0) return sc;
  struct stat st;
  if (fstat(dev.fd, &st) != 0) return sc;
  uint32_t dev_sector = 0;
  if (S_ISREG(st.st_mode)) dev.size = (uint64_t)st.st_size;
  else {
#ifdef __FreeBSD__
    off_t sz = 0;
    u_int ss = 0;
    if (ioctl(dev.fd, DIOCGMEDIASIZE, &sz) == 0) dev.size = (uint64_t)sz;
    if (ioctl(dev.fd, DIOCGSECTORSIZE, &ss) == 0) dev_sector = ss;
#endif
    if (!dev.size) { off_t e = lseek(dev.fd, 0, SEEK_END); if (e > 0) dev.size = (uint64_t)e; }
  }
  if (sector) dev.sector = sector;
  else if (dev_sector) dev.sector = dev_sector;
  else {   // an image file: 512 unless the GPT header says 4096
    dev.sector = 512;
    std::string b;
    if (!(dev.read(512, 8, b) && at(b, 0, "EFI PART", 8)) && dev.read(4096, 8, b) && at(b, 0, "EFI PART", 8)) dev.sector = 4096;
  }
  sc.scheme = "none";
  std::string lba0, lba1;
  if (!dev.read(0, dev.sector, lba0)) return sc;
  dev.read(dev.sector, dev.sector, lba1);
  const uint64_t S = dev.sector;
  auto efi_dirs_wanted = [](const Partition &p) { return p.type == "efi"; };

  if (at(lba1, 0, "EFI PART", 8) && lba1.size() >= 92) {
    sc.scheme = "gpt";
    const unsigned char *h = u8(lba1);
    uint64_t backup = le64(h + 32), entries_lba = le64(h + 72);
    uint32_t n = le32(h + 80), esz = le32(h + 84);
    std::string tail;
    if (!(backup == dev.size / S - 1 && dev.read(backup * S, 8, tail) && at(tail, 0, "EFI PART", 8))) sc.corrupt_backup = true;   // the backup header belongs in the last sector (a grown disk leaves it behind)
    if (n > 0 && n <= 4096 && esz >= 128 && esz <= 1024) {
      std::string ents;
      if (dev.read(entries_lba * S, (size_t)n * esz, ents)) {
        for (uint32_t k = 0; k < n; k++) {
          const unsigned char *e = u8(ents) + (size_t)k * esz;
          static const unsigned char zero[16] = {0};
          if (memcmp(e, zero, 16) == 0) continue;
          Partition p;
          p.index = (int)k + 1;
          uint64_t first = le64(e + 32), last = le64(e + 40);
          if (last < first) continue;
          p.offset = first * S;
          p.size = (last - first + 1) * S;
          std::string g = guid_text(e);
          p.type = g;
          for (auto &t : kGpt) if (g == t.guid) p.type = t.name;
          for (int c = 0; c < 36; c++) { char16_t ch = (char16_t)le16(e + 56 + c * 2); if (!ch) break; p.label += ch < 0x80 ? (char)ch : '?'; }
          sniff(dev, p.offset, p.size, p, efi_dirs_wanted(p));
          sc.partitions.push_back(p);
        }
      }
    }
  } else if (lba0.size() >= 512 && u8(lba0)[510] == 0x55 && u8(lba0)[511] == 0xaa) {
    // a FAT or NTFS boot sector also ends in 55 AA: a real MBR has sane entries and no filesystem signature at offset 3
    bool vbr = at(lba0, 3, "NTFS    ", 8) || at(lba0, 3, "EXFAT   ", 8) || at(lba0, 3, "-FVE-FS-", 8) || at(lba0, 82, "FAT32", 5) || at(lba0, 54, "FAT1", 4);
    if (!vbr) {
      sc.scheme = "mbr";
      uint64_t ext_base = 0;
      int logical = 5;
      auto add_primary = [&](const unsigned char *e, int idx, uint64_t base) {
        unsigned t = e[4];
        uint64_t start = le32(e + 8), n = le32(e + 12);
        if (t == 0 || n == 0) return false;
        Partition p;
        p.index = idx;
        p.offset = (base + start) * S;
        p.size = n * S;
        p.type = mbr_type(t);
        p.boot_flag = e[0] == 0x80;
        sniff(dev, p.offset, p.size, p, t == 0xef);
        if (p.type == "ntfs-exfat") p.type = p.fs == "exfat" ? "exfat" : "ntfs";
        sc.partitions.push_back(p);
        return true;
      };
      for (int k = 0; k < 4; k++) {
        const unsigned char *e = u8(lba0) + 446 + 16 * k;
        if (e[4] == 0x05 || e[4] == 0x0f || e[4] == 0x85) { if (!ext_base) ext_base = le32(e + 8); continue; }
        if (e[4] == 0xee) continue;
        add_primary(e, k + 1, 0);
      }
      if (ext_base) {   // the chain of extended boot records
        uint64_t ebr = ext_base;
        for (int hop = 0; hop < 32; hop++) {
          std::string b;
          if (!dev.read(ebr * S, dev.sector, b) || b.size() < 512 || u8(b)[510] != 0x55 || u8(b)[511] != 0xaa) break;
          const unsigned char *e = u8(b) + 446;
          if (e[4] && le32(e + 12)) add_primary(e, logical++, ebr);
          const unsigned char *nx = u8(b) + 446 + 16;
          if (!(nx[4] == 0x05 || nx[4] == 0x0f || nx[4] == 0x85)) break;
          ebr = ext_base + le32(nx + 8);
        }
      }
    }
  }
  if (sc.scheme == "none") {
    Partition whole;
    sniff(dev, 0, dev.size, whole, true);
    sc.whole_fs = whole.fs;
    if (whole.fs == "ntfs" || whole.fs == "bitlocker") sc.bitlocker = whole.fs == "bitlocker";
  }
  raid_markers(dev, sc.raid);

  // what is installed
  std::set<std::string> sys;
  bool ms_marker = false, ntfs = false;
  for (auto &p : sc.partitions) {
    if (p.fs == "bitlocker") sc.bitlocker = true;
    if (p.type == "ms-reserved" || p.type == "ms-recovery") ms_marker = true;
    if (p.fs == "ntfs" || p.fs == "bitlocker" || p.fs == "refs") {
      ntfs = true;
      if (sc.scheme == "mbr" && p.boot_flag) ms_marker = true;   // the active NTFS partition of a BIOS-booted Windows
    }
    for (auto &d : p.boot_dirs) {
      std::string l = lower(d);
      if (l == "microsoft") { ms_marker = true; sys.insert("Windows"); }
      else if (l == "boot" || l == "tools" || l == "hp" || l == "dell" || l == "lenovo" || l == "asus" || l == "acer" || l == "msi" || l == "samsung" || l == "toshiba") continue;   // firmware and OEM recovery directories, not an operating system
      else if (l == "daemonarchy" || l == "freebsd") sys.insert("Daemonarchy/FreeBSD");
      else if (l == "apple") sys.insert("macOS");
      else sys.insert("Linux or other (" + d + ")");
    }
    if (p.fs == "apfs" || p.fs == "hfs+") sys.insert("macOS");
    if (p.fs == "ext" || p.fs == "btrfs" || p.fs == "xfs" || p.type == "linux-root") sys.insert("Linux");
    if (p.fs == "ufs2" || p.fs == "ufs1" || p.fs == "zfs") sys.insert("Daemonarchy/FreeBSD");
  }
  if (ms_marker && ntfs) sys.insert("Windows");
  if (ms_marker && !ntfs) {
    bool recovery_only = false;
    for (auto &p : sc.partitions) if (p.type == "ms-reserved" || p.type == "ms-recovery") recovery_only = true;
    if (recovery_only) sys.insert("Windows");
  }
  sc.windows = sys.count("Windows") > 0;
  sc.systems.assign(sys.begin(), sys.end());
  return sc;
}

std::string describe_windows(const std::string &disk, const std::string &model, uint64_t size, const DiskScan &scan) {
  if (!scan.windows) return "";
  std::string t = disk + " (" + (model.empty() ? "" : model + ", ") + human_size(size) + ") has Windows on it:";
  std::vector<std::string> bits;
  for (auto &p : scan.partitions) {
    std::string n = part_label(disk, scan, p);
    bool ms_dir = std::find(p.boot_dirs.begin(), p.boot_dirs.end(), "Microsoft") != p.boot_dirs.end();
    if (p.type == "efi") bits.push_back(n + " EFI system partition" + (ms_dir ? " with the Windows boot manager" : ""));
    else if (p.type == "ms-recovery") bits.push_back(n + " Windows recovery partition (" + human_size(p.size) + ")");   // before the filesystem: it is NTFS too
    else if (p.fs == "bitlocker") bits.push_back(n + " BitLocker-encrypted volume (" + human_size(p.size) + ")");
    else if (p.fs == "ntfs") bits.push_back(n + " NTFS volume" + (p.label.empty() ? "" : " \"" + p.label + "\"") + " (" + human_size(p.size) + ")");
  }
  for (size_t i = 0; i < bits.size(); i++) t += (i ? "; " : " ") + bits[i];
  t += ". Installing on this disk erases Windows and everything else on it";
  if (scan.bitlocker) t += "; the BitLocker recovery key does not help after that";
  return t + ".";
}

// ------------------------------------------------------------------ GPU choice

std::vector<GpuId> parse_gpu_ids(const std::string &text) {
  std::vector<GpuId> out;
  for (auto &l : lines(text)) {
    std::string s = trim(l);
    if (s.empty() || s[0] == '#') continue;
    std::istringstream in(s);
    GpuId g;
    if (in >> g.vendor >> g.device >> g.subvendor >> g.subdevice >> g.module) { in >> g.family; out.push_back(g); }
  }
  return out;
}

GpuChoice gpu_select(const std::vector<PciDevice> &pci, const std::vector<GpuId> &ids, const std::string &arch, const std::string &product) {
  GpuChoice c;
  auto note = [&](const std::string &n) { c.notes.push_back(n); };
  auto add_module = [&](const std::string &m) { if (std::find(c.modules.begin(), c.modules.end(), m) == c.modules.end()) c.modules.push_back(m); };
  static const std::set<std::string> guc{"7d40", "7d41", "7d45", "7d51", "7d55", "7d60", "7d67", "7dd1", "7dd5"};
  static const std::set<std::string> navi14{"7340", "7341", "7347", "734f"};
  for (auto &d : pci) {
    if ((d.cls >> 16) != 0x03) continue;
    std::string v = hex4(d.vendor), dv = hex4(d.device), sv = d.has_subsystem ? hex4(d.subvendor) : "-", sd = d.has_subsystem ? hex4(d.subdevice) : "-";
    std::string id = v + ":" + dv;
    std::string module, family;
    if (arch != "amd64" && !(v == "1af4" && dv == "1050")) { note("GPU " + id + ": no " + arch + " KMS driver is packaged in this image."); continue; }
    if (v == "8086") module = "i915kms";
    else if (v == "1af4") { if (dv == "1050") module = "virtio_gpu_drm"; }
    else if (v == "1002" || v == "10de") {
      for (auto &g : ids)
        if (g.vendor == v && g.device == dv && (g.subvendor == "*" || g.subvendor == sv) && (g.subdevice == "*" || g.subdevice == sd)) { module = g.module; family = g.family; break; }
      if (v == "1002" && module.empty()) module = "amdgpu";   // newer AMD devices are found by IP discovery, not by PCI id
    }
    if (v == "8086" && guc.count(dv)) c.intel_guc = true;
    if (module == "nvidia-drm") { c.nvidia = true; c.vulkan = true; }
    else if (module == "amdgpu" || module == "i915kms") { c.other = true; c.vulkan = true; }
    else if (module == "radeonkms") c.other = true;
    else if (module == "virtio_gpu_drm") { c.other = true; c.virtio = true; note("VirtIO graphics: Mesa renders in software (llvmpipe) unless the host provides VirGL 3D."); }
    else { note("GPU " + id + ": no supported desktop driver in this image."); continue; }
    if (module == "radeonkms") note("GPU " + id + ": legacy Radeon (" + family + "); KMS selection is not Hyprland qualification.");
    add_module(module);
    if (v == "1002" && navi14.count(dv)) c.navi14 = true;
  }
  if (arch == "aarch64" && c.modules.empty() && (product == "Raspberry Pi 4 Model B" || product == "Raspberry Pi 5 Model B")) {
    c.modules.push_back("efifb_drm");
    c.other = true;
    c.firmware_framebuffer = true;
    note("Raspberry Pi UEFI display: fixed firmware mode with software rendering.");
  }
  if (c.nvidia) c.modules.insert(c.modules.begin(), {"linux", "linux64"});   // linux.ko must be loaded before nvidia.ko
  return c;
}

// ------------------------------------------------------------------ firmware

Tri parse_efivar_byte(const std::string &text) {
  std::string t = text;
  while (!t.empty() && (t.back() == '\n' || t.back() == ' ')) t.pop_back();
  if (t.size() == 1) {
    unsigned char c = (unsigned char)t[0];
    if (c == 1 || c == '1') return Tri::Yes;
    if (c == 0 || c == '0') return Tri::No;
    return Tri::Unknown;
  }
  if (t.empty() && !text.empty() && text[0] == 0) return Tri::No;   // a raw 0 byte was trimmed away above
  std::string d;
  for (char c : t) if (!isspace((unsigned char)c)) d += c;
  if (d == "1") return Tri::Yes;
  if (d == "0") return Tri::No;
  return Tri::Unknown;
}

Firmware firmware_state(const std::string &bootmethod, const std::string &tunable, const std::string &sb, bool sb_present, const std::string &sm, bool sm_present) {
  Firmware f;
  f.method = bootmethod;
  if (bootmethod != "UEFI") { f.secure_boot = Tri::No; return f; }
  if (tunable == "1") f.secure_boot = Tri::Yes;
  else if (tunable == "0") f.secure_boot = Tri::No;
  f.secure_boot_variable = sb_present;
  if (sm_present) f.setup_mode = parse_efivar_byte(sm);
  if (tunable == "1" || tunable == "0") return f;
  if (!sb_present) {
    // Firmware that exposes no SecureBoot variable (plain OVMF.fd, older PCs, some Mac EFI) cannot enforce signatures: Secure Boot counts as off.
    f.secure_boot = Tri::No;
    f.note = "The firmware has no SecureBoot variable; treating Secure Boot as off.";
    return f;
  }
  f.secure_boot = parse_efivar_byte(sb);
  if (f.secure_boot == Tri::Unknown) f.note = "Cannot determine firmware Secure Boot state.";
  return f;
}

// ------------------------------------------------------------------ the live machine

Inputs collect_live() {
  Inputs in;
  struct utsname u;
  if (uname(&u) == 0) {
    std::string m = u.machine;
    in.arch = (m == "x86_64" || m == "amd64") ? "amd64" : (m == "arm64" || m == "aarch64") ? "aarch64" : m;
  }
  auto sysctl = [](const char *n) { return trim(run_capture({"sysctl", "-n", "-q", n})); };
  in.cpu_model = sysctl("hw.model");
  in.ncpu = (int)parse_u64(sysctl("hw.ncpu"));
  in.ram = parse_u64(sysctl("hw.physmem"));
  in.bootmethod = sysctl("machdep.bootmethod");
  for (auto &l : lines(run_capture({"kenv"}))) {
    static const std::regex re("^(smbios\\.[A-Za-z0-9._]+)=\"(.*)\"$");
    std::smatch m;
    if (std::regex_match(l, m, re)) in.smbios[std::string(m[1]).substr(7)] = m[2];
    else if (starts(l, "daemonarchy_secureboot=")) in.secureboot_tunable = trim(l.substr(23)), in.secureboot_tunable.erase(std::remove(in.secureboot_tunable.begin(), in.secureboot_tunable.end(), '"'), in.secureboot_tunable.end());
  }
  in.pciconf = run_capture({"pciconf", "-lv"});
  in.geom_disks = run_capture({"geom", "disk", "list"});
  in.camcontrol = run_capture({"camcontrol", "devlist", "-v"});
  in.nvmecontrol = run_capture({"nvmecontrol", "devlist"});
  if (in.bootmethod == "UEFI") {
    int st = 0;
    in.secureboot_var = run_capture({"efivar", "-p", "-N", "-b", "-n", "8be4df61-93ca-11d2-aa0d-00e098032b8c-SecureBoot"}, &st);
    in.secureboot_var_present = st == 0;
    in.setupmode_var = run_capture({"efivar", "-p", "-N", "-b", "-n", "8be4df61-93ca-11d2-aa0d-00e098032b8c-SetupMode"}, &st);
    in.setupmode_var_present = st == 0;
  }
  struct stat sb;
  in.tpm_present = stat("/dev/tpm0", &sb) == 0;
  for (const char *n : {"dev.tpmcrb.0.%desc", "dev.tpm.0.%desc", "dev.tpm_tis.0.%desc"}) {
    std::string d = sysctl(n);
    if (!d.empty()) { in.tpm_present = true; in.tpm_desc = d; break; }
  }
  std::istringstream names(sysctl("kern.disks"));
  std::string n;
  while (names >> n) in.disk_names.push_back(n);
  const char *env = getenv("DAEMONARCHY_GPU_IDS");
  for (std::string p : {std::string(env ? env : ""), std::string("/usr/share/daemonarchy/gpu-ids")}) {
    if (p.empty()) continue;
    in.gpu_ids = read_file(p);
    if (!in.gpu_ids.empty()) break;
  }
  return in;
}

// ------------------------------------------------------------------ the document

namespace {

Json pci_json(const PciDevice &d) {
  Json j = Json::object();
  j.set("name", Json::str(d.name)).set("location", Json::str(d.location)).set("role", Json::str(d.role));
  j.set("class", Json::str("0x" + hex4(d.cls >> 8))).set("id", Json::str(hex4(d.vendor) + ":" + hex4(d.device)));
  if (d.has_subsystem) j.set("subsystem", Json::str(hex4(d.subvendor) + ":" + hex4(d.subdevice)));
  j.set("vendor", Json::str(d.vendor_name)).set("device", Json::str(d.device_name));
  return j;
}

Json partition_json(const std::string &disk, const DiskScan &sc, const Partition &p) {
  Json j = Json::object();
  j.set("name", Json::str(part_label(disk, sc, p))).set("index", Json::num(p.index));
  j.set("offset", Json::num((int64_t)p.offset)).set("size", Json::num((int64_t)p.size)).set("type", Json::str(p.type));
  if (!p.label.empty()) j.set("label", Json::str(p.label));
  if (!p.fs.empty()) j.set("fs", Json::str(p.fs));
  if (!p.boot_dirs.empty()) j.set("boot_dirs", jarr(p.boot_dirs));
  return j;
}

}  // namespace

Json build_inventory(const Inputs &in) {
  Json doc = Json::object();
  doc.set("schema", Json::str("daemonarchy/hwprobe@1"));
  doc.set("arch", Json::str(in.arch));
  Json cpu = Json::object();
  cpu.set("model", Json::str(in.cpu_model)).set("count", Json::num(in.ncpu));
  doc.set("cpu", cpu);
  doc.set("ram_bytes", Json::num((int64_t)in.ram));

  auto sm = [&](const char *k) { auto it = in.smbios.find(k); return it == in.smbios.end() ? std::string() : it->second; };
  std::string maker = sm("system.maker"), product = sm("system.product");
  std::vector<PciDevice> pci = parse_pciconf(in.pciconf);
  bool t2 = false, bcm4364 = false;
  for (auto &d : pci) {
    if (d.role == "apple-t2") t2 = true;
    if (d.vendor == 0x14e4 && d.device == 0x4464 && d.has_subsystem && d.subvendor == 0x106b && d.subdevice == 0x07bf) bcm4364 = true;
  }
  bool is_apple = maker == "Apple Inc." || starts(product, "MacBook") || starts(product, "iMac") || starts(product, "Macmini") || starts(product, "MacPro");
  bool pi = starts(product, "Raspberry Pi") || starts(maker, "Raspberry Pi") || contains_ci(sm("system.family"), "raspberry");
  Json board = Json::object();
  board.set("maker", Json::str(maker)).set("product", Json::str(product)).set("version", Json::str(sm("system.version"))).set("family", Json::str(sm("system.family")));
  board.set("bios_vendor", Json::str(sm("bios.vendor"))).set("bios_version", Json::str(sm("bios.version")));
  board.set("kind", Json::str(pi ? "raspberry-pi" : is_apple ? "apple" : "generic"));
  doc.set("board", board);
  Json apple = Json::object();
  apple.set("is_apple", Json::boolean(is_apple)).set("model", Json::str(is_apple ? product : ""));
  apple.set("t2", Json::boolean(t2)).set("bcm4364_wifi", Json::boolean(bcm4364));
  apple.set("needs_wifi_firmware", Json::boolean(product == "MacBookPro16,1" && bcm4364));   // the radio has no firmware in the base system
  doc.set("apple", apple);

  Firmware fw = firmware_state(in.bootmethod, in.secureboot_tunable, in.secureboot_var, in.secureboot_var_present, in.setupmode_var, in.setupmode_var_present);
  Json f = Json::object();
  f.set("method", Json::str(fw.method)).set("secure_boot", Json::str(tri(fw.secure_boot))).set("secure_boot_variable", Json::boolean(fw.secure_boot_variable));
  f.set("setup_mode", Json::str(tri(fw.setup_mode)));
  if (!fw.note.empty()) f.set("note", Json::str(fw.note));
  doc.set("firmware", f);
  Json tpm = Json::object();
  tpm.set("present", Json::boolean(in.tpm_present)).set("description", Json::str(in.tpm_desc));
  doc.set("tpm", tpm);

  Json pj = Json::array(), eth = Json::array(), wifi = Json::array(), gpus = Json::array();
  for (auto &d : pci) {
    pj.push(pci_json(d));
    if (d.role == "ethernet") eth.push(pci_json(d));
    if (d.role == "wifi") wifi.push(pci_json(d));
    if (d.role == "gpu") gpus.push(pci_json(d));
  }
  doc.set("pci", pj);
  Json net = Json::object();
  net.set("ethernet", eth).set("wifi", wifi);
  doc.set("network", net);
  Json gpu = Json::object();
  gpu.set("devices", gpus);
  GpuChoice gc = gpu_select(pci, parse_gpu_ids(in.gpu_ids), in.arch, product);
  Json choice = Json::object();
  choice.set("modules", jarr(gc.modules)).set("nvidia", Json::boolean(gc.nvidia)).set("vulkan", Json::boolean(gc.vulkan)).set("virtio", Json::boolean(gc.virtio));
  choice.set("intel_guc", Json::boolean(gc.intel_guc)).set("navi14", Json::boolean(gc.navi14)).set("firmware_framebuffer", Json::boolean(gc.firmware_framebuffer));
  choice.set("notes", jarr(gc.notes)).set("table_loaded", Json::boolean(!in.gpu_ids.empty()));
  gpu.set("selection", choice);
  doc.set("gpu", gpu);

  // storage
  std::vector<GeomDisk> geom = parse_geom_disks(in.geom_disks);
  std::vector<CamDevice> cam = parse_camcontrol_devlist(in.camcontrol);
  std::vector<NvmeController> nvme = parse_nvmecontrol_devlist(in.nvmecontrol);
  std::set<std::string> used_ns;
  Json disks = Json::array(), removable = Json::array(), nv = Json::array();
  std::vector<std::pair<std::string, std::string>> names;   // disk name, device path
  for (auto &n : in.disk_names) {
    if (starts(n, "cd") || starts(n, "md") || starts(n, "zvol")) continue;
    names.emplace_back(n, in.dev_dir + "/" + n);
  }
  for (auto &img : in.image_files) {
    std::string base = img.substr(img.find_last_of('/') == std::string::npos ? 0 : img.find_last_of('/') + 1);
    names.emplace_back(base, img);
  }
  for (auto &nm : names) {
    const std::string &n = nm.first;
    GeomDisk g;
    for (auto &x : geom) if (x.name == n) g = x;
    const CamDevice *c = nullptr;
    for (auto &x : cam) if (x.name == n) c = &x;
    DiskScan sc = scan_disk(nm.second);
    uint64_t size = g.size;
    if (!size) { struct stat st; if (stat(nm.second.c_str(), &st) == 0 && S_ISREG(st.st_mode)) size = (uint64_t)st.st_size; }
    std::string transport = starts(n, "nda") || starts(n, "nvd") ? "nvme" : starts(n, "ada") ? "sata" : starts(n, "mmcsd") ? "sd" : starts(n, "vtbd") ? "virtio" : c && c->usb ? "usb" : starts(n, "da") ? "scsi" : "other";
    bool rem = transport == "usb" || transport == "sd";
    std::string model = !g.descr.empty() ? g.descr : c ? c->model : "";
    Json d = Json::object();
    d.set("name", Json::str(n)).set("path", Json::str(nm.second)).set("model", Json::str(model)).set("ident", Json::str(g.ident));
    d.set("size_bytes", Json::num((int64_t)size)).set("sector_size", Json::num(g.sector)).set("transport", Json::str(transport)).set("removable", Json::boolean(rem));
    d.set("rotational", Json::str(g.rotation == "0" ? "no" : g.rotation.empty() || g.rotation == "unknown" ? "unknown" : "yes"));
    if (transport == "nvme") {
      for (auto &ctl : nvme)
        for (auto &ns : ctl.namespaces) {
          if (used_ns.count(ns.first) || ns.second / 1048576 != size / 1048576) continue;
          if (!g.descr.empty() && g.descr != ctl.model) continue;
          Json nj = Json::object();
          nj.set("controller", Json::str(ctl.name)).set("namespace", Json::str(ns.first)).set("size_bytes", Json::num((int64_t)ns.second));
          d.set("nvme", nj);
          used_ns.insert(ns.first);
          goto matched;
        }
    matched:;
    }
    d.set("scheme", Json::str(sc.scheme));
    if (sc.corrupt_backup) d.set("backup_table_missing", Json::boolean(true));
    Json parts = Json::array();
    for (auto &p : sc.partitions) parts.push(partition_json(n, sc, p));
    d.set("partitions", parts);
    if (!sc.whole_fs.empty()) d.set("whole_disk_fs", Json::str(sc.whole_fs));
    d.set("raid_metadata", jarr(sc.raid));
    d.set("systems", jarr(sc.systems));
    d.set("windows", Json::boolean(sc.windows)).set("bitlocker", Json::boolean(sc.bitlocker));
    d.set("notice", Json::str(describe_windows(n, model, size, sc)));
    disks.push(d);
    if (rem) removable.push(Json::str(n));
  }
  for (auto &ctl : nvme) {
    Json cj = Json::object();
    cj.set("controller", Json::str(ctl.name)).set("model", Json::str(ctl.model));
    Json nsj = Json::array();
    for (auto &ns : ctl.namespaces) { Json e = Json::object(); e.set("name", Json::str(ns.first)).set("size_bytes", Json::num((int64_t)ns.second)); nsj.push(e); }
    cj.set("namespaces", nsj);
    nv.push(cj);
  }
  doc.set("disks", disks);
  doc.set("removable_media", removable);
  doc.set("nvme", nv);
  return doc;
}

}  // namespace hwprobe
