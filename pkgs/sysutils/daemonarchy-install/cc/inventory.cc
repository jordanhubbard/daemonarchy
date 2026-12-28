#include "inventory.h"

#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <regex>
#include <set>
#include <sstream>

namespace dinst {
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
std::vector<std::string> words(const std::string &l) {
  std::vector<std::string> out;
  std::istringstream in(l);
  std::string w;
  while (in >> w) out.push_back(w);
  return out;
}
bool starts(const std::string &s, const std::string &p) { return s.rfind(p, 0) == 0; }

// disk name of a device (nda0p1, da0s1a, ada0): "" when it is not one
std::string disk_name(const std::string &dev) {
  static const std::regex re("^([a-z]+[0-9]+)(?:(?:p|s)[0-9]+[a-z]?)?$");
  std::smatch m;
  return std::regex_match(dev, m, re) ? m[1].str() : "";
}
std::string disk_of(const std::string &device, const std::map<std::string, std::string> &labels) {
  auto it = labels.find(device);
  return disk_name(it == labels.end() ? device : it->second);
}

// stdout of a command; its failure is not an error (an empty answer)
std::string capture(const std::vector<std::string> &argv) {
  int out[2];
  if (pipe(out) != 0) return "";
  pid_t pid = fork();
  if (pid < 0) { close(out[0]); close(out[1]); return ""; }
  if (pid == 0) {
    dup2(out[1], 1);
    int n = open("/dev/null", 0);
    if (n >= 0) { dup2(n, 2); }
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
  int st;
  waitpid(pid, &st, 0);
  return text;
}

}  // namespace

std::vector<GeomDisk> parse_geom_disks(const std::string &text) {
  std::vector<GeomDisk> out;
  std::string name, descr;
  int64_t size = 0;
  bool have = false;
  for (auto &line : lines(text)) {
    std::string s = trim(line);
    if (starts(s, "Geom name:")) {
      if (have) out.push_back({name, size, descr});
      name = trim(s.substr(10));
      size = 0;
      descr.clear();
      have = !name.empty();
    } else if (starts(s, "Mediasize:")) {
      std::string v = trim(s.substr(10));
      size = 0;
      for (char c : v) { if (!isdigit((unsigned char)c)) break; size = size * 10 + (c - '0'); }
    } else if (starts(s, "descr:")) {
      descr = trim(s.substr(6));
    }
  }
  if (have) out.push_back({name, size, descr});
  return out;
}

std::map<std::string, std::string> parse_label_status(const std::string &text) {
  std::map<std::string, std::string> out;
  auto ls = lines(text);
  for (size_t i = 1; i < ls.size(); i++) {
    auto f = words(ls[i]);
    if (f.size() >= 3) out[f[0]] = f[2];
  }
  return out;
}

std::vector<std::pair<std::string, std::string>> parse_mounts(const std::string &text) {
  static const std::regex re("^(\\S+) on (\\S+) \\((\\S+?)[,)]");
  std::vector<std::pair<std::string, std::string>> out;
  for (auto &line : lines(text)) {
    std::smatch m;
    if (!std::regex_search(line, m, re)) continue;
    std::string dev = m[1], mp = m[2], fs = m[3];
    if (starts(dev, "/dev/") && !starts(dev, "/dev/fd") && !starts(dev, "/dev/md")) out.emplace_back(dev.substr(5), mp);
    else if (fs == "zfs") out.emplace_back("zfs:" + dev, mp);
  }
  return out;
}

std::vector<std::string> parse_zpool_devices(const std::string &text) {
  static const std::set<std::string> skip{"NAME", "mirror", "raidz1", "raidz2", "raidz3", "spares", "logs", "cache"};
  std::vector<std::string> devs;
  bool inside = false;
  for (auto &line : lines(text)) {
    std::string t = trim(line);
    if (starts(t, "config:")) { inside = true; continue; }
    if (starts(t, "errors:")) inside = false;
    if (inside && (starts(line, "\t ") || starts(line, "\t\t"))) {
      auto w = words(line);
      std::string name = w.empty() ? "" : w[0];
      if (!name.empty() && !skip.count(name) && !starts(name, "mirror-") && !starts(name, "raidz")) {
        if (starts(name, "/dev/")) name = name.substr(5);
        devs.push_back(name);
      }
    }
  }
  return devs;
}

std::pair<std::vector<Disk>, std::vector<std::string>> build_inventory(const std::vector<GeomDisk> &geom, const std::map<std::string, std::string> &labels,
                                                                     const std::vector<std::pair<std::string, std::string>> &mounts,
                                                                     const std::vector<std::string> &pool_devices) {
  std::map<std::string, std::vector<std::pair<std::string, std::string>>> mounted;
  std::set<std::string> root_disks, pooled;
  std::vector<std::string> unknown;
  for (auto &m : mounts) {
    if (starts(m.first, "zfs:")) continue;
    std::string disk = disk_of(m.first, labels);
    if (disk.empty()) { unknown.push_back(m.first); continue; }
    auto it = labels.find(m.first);
    mounted[disk].emplace_back(it == labels.end() ? m.first : it->second, m.second);
    if (m.second == "/" || m.second == "/cdrom") root_disks.insert(disk);
  }
  for (auto &d : pool_devices) pooled.insert(disk_of(d, labels));
  std::vector<Disk> disks;
  for (auto &g : geom) {
    Disk d;
    d.name = g.name;
    d.size = g.size;
    d.model = g.descr;
    d.is_install_medium = root_disks.count(g.name) > 0;
    for (auto &pm : mounted[g.name]) d.partitions.push_back({pm.first, 0, "", pm.second});
    if (pooled.count(g.name) && !d.in_use()) d.partitions.push_back({g.name, 0, "freebsd-zfs", "(imported pool)"});
    disks.push_back(d);
  }
  return {disks, unknown};
}

std::map<std::string, std::string> &disk_notices() {
  static std::map<std::string, std::string> notices;
  return notices;
}

void apply_scan(Disk &disk, const hwprobe::DiskScan &scan, bool removable) {
  disk.removable = removable;
  for (auto &p : scan.partitions) {
    std::string name = disk.name + (scan.scheme == "mbr" ? "s" : "p") + std::to_string(p.index);
    std::string kind = p.fs.empty() ? p.type : p.fs;
    bool found = false;
    for (auto &q : disk.partitions)
      if (q.name == name) { q.size = (int64_t)p.size; if (q.kind.empty()) q.kind = kind; found = true; }
    if (!found) disk.partitions.push_back({name, (int64_t)p.size, kind, ""});
  }
  if (!scan.windows) return;
  std::string notice = hwprobe::describe_windows(disk.name, disk.model, (uint64_t)disk.size, scan);
  disk_notices()[disk.name] = notice;
  disk.model += std::string(disk.model.empty() ? "" : "  ") + "[has Windows" + (scan.bitlocker ? ", BitLocker" : "") + "]";
}

void enrich_from_disks(std::vector<Disk> &disks, const std::string &dev_root) {
  std::vector<hwprobe::CamDevice> cam = hwprobe::parse_camcontrol_devlist(capture({"camcontrol", "devlist", "-v"}));
  for (auto &d : disks) {
    bool usb = false;
    for (auto &c : cam) if (c.name == d.name) usb = c.usb;
    bool removable = usb || starts(d.name, "mmcsd");
    apply_scan(d, hwprobe::scan_disk(dev_root + "/" + d.name), removable);
  }
}

std::pair<std::vector<Disk>, std::vector<std::string>> inventory_from_system() {
  auto inv = build_inventory(parse_geom_disks(capture({"geom", "disk", "list"})), parse_label_status(capture({"geom", "label", "status"})),
                             parse_mounts(capture({"mount"})), parse_zpool_devices(capture({"zpool", "status"})));
  enrich_from_disks(inv.first);
  return inv;
}

int64_t machine_ram() {
  std::string out = trim(capture({"sysctl", "-n", "hw.physmem"}));
  if (out.empty()) throw std::runtime_error("cannot read hw.physmem");
  return std::stoll(out);
}

}  // namespace dinst
