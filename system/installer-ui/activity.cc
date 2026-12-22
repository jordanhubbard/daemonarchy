#include "activity.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <regex>
#include <sstream>

#ifdef __FreeBSD__
#include <sys/types.h>
#include <sys/devicestat.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <net/if.h>
#include <net/if_mib.h>
#include <net/if_types.h>
#include <cstring>
#endif

namespace dainstall {

const std::vector<std::string> Activity::kChannels = {"disk_write", "disk_read", "iops", "net_rx", "net_tx", "cpu",
                                                      "zfs_write"};

bool skip_disk(const std::string &name) {
  for (const char *p : {"md", "cd", "pass", "ses", "xpt"})
    if (name.rfind(p, 0) == 0) return true;
  return false;
}

namespace {

#ifdef __FreeBSD__
class FreeBSDCounters : public CounterSource {
 public:
  FreeBSDCounters() {
    if (number("kern.devstat.version") != DEVSTAT_VERSION) throw std::runtime_error("unsupported devstat version");
    pagesize_ = number("hw.pagesize");
  }
  std::vector<std::pair<uint64_t, uint64_t>> cpu() override {
    std::string data = raw("kern.cp_times");
    size_t n = data.size() / sizeof(long);
    const long *v = reinterpret_cast<const long *>(data.data());
    std::vector<std::pair<uint64_t, uint64_t>> out;
    for (size_t i = 0; i + 5 <= n && out.size() < 256; i += 5) {
      uint64_t total = 0;
      for (int k = 0; k < 5; k++) total += (uint64_t)v[i + k];
      out.push_back({total - (uint64_t)v[i + 4], total});  // CPUSTATES: user nice sys intr idle
    }
    return out;
  }
  MemoryInfo memory() override {
    MemoryInfo m;
    m.total = number("vm.stats.vm.v_page_count") * pagesize_;
    uint64_t free = (number("vm.stats.vm.v_free_count") + number("vm.stats.vm.v_inactive_count")) * pagesize_;
    m.used = m.total > free ? m.total - free : 0;
    try { m.arc = number("kstat.zfs.misc.arcstats.size"); } catch (const std::exception &) {}
    return m;
  }
  std::map<std::string, DiskCounters> disks() override {
    std::string data = raw("kern.devstat.all");
    std::map<std::string, DiskCounters> out;
    if (data.size() < sizeof(long) || (data.size() - sizeof(long)) % sizeof(struct devstat))
      throw std::runtime_error("devstat layout mismatch");
    for (size_t off = sizeof(long); off < data.size(); off += sizeof(struct devstat)) {
      struct devstat st;
      memcpy(&st, data.data() + off, sizeof st);
      std::string name = std::string(st.device_name, strnlen(st.device_name, DEVSTAT_NAME_LEN)) + std::to_string(st.unit_number);
      // DEVSTAT_TYPE_PASS = 0x100; only direct-access disks count.
      if ((st.device_type & 0x100) || (st.device_type & 0xf) != 0 || skip_disk(name)) continue;
      out[name] = {st.bytes[DEVSTAT_READ], st.bytes[DEVSTAT_WRITE], st.operations[DEVSTAT_READ], st.operations[DEVSTAT_WRITE]};
    }
    return out;
  }
  std::map<std::string, NetCounters> network() override {
    std::map<std::string, NetCounters> out;
    uint64_t count = number("net.link.generic.system.ifcount");
    for (uint64_t index = 1; index <= std::min<uint64_t>(count, 256); index++) {
      int mib[6] = {CTL_NET, PF_LINK, NETLINK_GENERIC, IFMIB_IFDATA, (int)index, IFDATA_GENERAL};
      struct ifmibdata d;
      size_t len = sizeof d;
      if (sysctl(mib, 6, &d, &len, nullptr, 0) != 0 || len < sizeof d) continue;
      if (d.ifmd_data.ifi_type == IFT_LOOP || !(d.ifmd_flags & IFF_UP)) continue;  // loopback and down interfaces
      out[std::string(d.ifmd_name, strnlen(d.ifmd_name, IFNAMSIZ))] = {d.ifmd_data.ifi_ibytes, d.ifmd_data.ifi_obytes};
    }
    return out;
  }
  std::optional<uint64_t> zfs_written(const std::string &pool) override {
    static const std::regex ok("^[A-Za-z][A-Za-z0-9_.:-]{0,63}$");
    if (!std::regex_match(pool, ok)) return std::nullopt;
    FILE *p = popen(("sysctl -q kstat.zfs." + pool + ".dataset 2>/dev/null").c_str(), "r");
    if (!p) return std::nullopt;
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, p)) > 0 && text.size() < (1 << 22)) text.append(buf, n);
    pclose(p);
    static const std::regex w("\\.nwritten: (\\d+)");
    uint64_t sum = 0;
    bool any = false;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), w); it != std::sregex_iterator(); ++it) {
      sum += std::stoull((*it)[1]);
      any = true;
    }
    return any ? std::optional<uint64_t>(sum) : std::nullopt;
  }

 private:
  static std::string raw(const char *name) {
    for (int attempt = 0; attempt < 3; attempt++) {
      size_t size = 0;
      if (sysctlbyname(name, nullptr, &size, nullptr, 0) != 0) throw std::runtime_error(name);
      size += 4096;
      std::string buf(size, '\0');
      if (sysctlbyname(name, buf.data(), &size, nullptr, 0) == 0) { buf.resize(size); return buf; }
      if (errno != ENOMEM) throw std::runtime_error(name);
    }
    throw std::runtime_error(name);
  }
  static uint64_t number(const char *name) {
    std::string d = raw(name);
    if (d.size() == 4) { uint32_t v; memcpy(&v, d.data(), 4); return v; }
    if (d.size() == 8) { uint64_t v; memcpy(&v, d.data(), 8); return v; }
    throw std::runtime_error(std::string(name) + ": unexpected size");
  }
  uint64_t pagesize_ = 4096;
};
#endif

class LinuxCounters : public CounterSource {
 public:
  LinuxCounters() {
    if (!std::ifstream("/proc/stat")) throw std::runtime_error("no /proc");
  }
  std::vector<std::pair<uint64_t, uint64_t>> cpu() override {
    std::ifstream f("/proc/stat");
    std::vector<std::pair<uint64_t, uint64_t>> rows;
    std::string line;
    while (std::getline(f, line) && rows.size() < 256) {
      if (line.rfind("cpu", 0) != 0 || line.size() < 4 || !isdigit((unsigned char)line[3])) continue;
      std::istringstream in(line);
      std::string name;
      in >> name;
      std::vector<uint64_t> v;
      for (uint64_t x; in >> x;) v.push_back(x);
      if (v.size() < 4) continue;
      uint64_t total = 0;
      for (auto x : v) total += x;
      uint64_t idle = v[3] + (v.size() > 4 ? v[4] : 0);
      rows.push_back({total - idle, total});
    }
    return rows;
  }
  MemoryInfo memory() override {
    std::ifstream f("/proc/meminfo");
    std::map<std::string, uint64_t> info;
    std::string line;
    while (std::getline(f, line)) {
      auto colon = line.find(':');
      if (colon == std::string::npos) continue;
      std::istringstream in(line.substr(colon + 1));
      uint64_t v = 0;
      in >> v;
      info[line.substr(0, colon)] = v * 1024;
    }
    MemoryInfo m;
    m.total = info["MemTotal"];
    uint64_t avail = info["MemAvailable"];
    m.used = m.total > avail ? m.total - avail : 0;
    return m;
  }
  std::map<std::string, DiskCounters> disks() override {
    std::ifstream f("/proc/diskstats");
    static const std::regex ok("(?:[sv]d[a-z]+|xvd[a-z]+|nvme\\d+n\\d+|mmcblk\\d+)");
    std::map<std::string, DiskCounters> out;
    std::string line;
    while (std::getline(f, line)) {
      std::istringstream in(line);
      std::vector<std::string> fl;
      for (std::string w; in >> w;) fl.push_back(w);
      if (fl.size() < 10 || !std::regex_match(fl[2], ok)) continue;
      out[fl[2]] = {std::stoull(fl[5]) * 512, std::stoull(fl[9]) * 512, std::stoull(fl[3]), std::stoull(fl[7])};
    }
    return out;
  }
  std::map<std::string, NetCounters> network() override {
    std::ifstream f("/proc/net/dev");
    std::map<std::string, NetCounters> out;
    std::string line;
    int n = 0;
    while (std::getline(f, line)) {
      if (n++ < 2) continue;
      auto colon = line.find(':');
      if (colon == std::string::npos) continue;
      std::string name = line.substr(0, colon);
      name.erase(0, name.find_first_not_of(' '));
      std::istringstream in(line.substr(colon + 1));
      std::vector<uint64_t> v;
      for (uint64_t x; in >> x;) v.push_back(x);
      if (name == "lo" || v.size() < 9) continue;
      out[name] = {v[0], v[8]};
    }
    return out;
  }
};

std::string num(double v) {
  if (!std::isfinite(v)) return "null";
  char b[40];
  snprintf(b, sizeof b, "%.17g", v);
  return b;
}
std::string quote(const std::string &s) {
  std::string o = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
    else if (c < 0x20 || c >= 0x7f) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
    else o += (char)c;
  }
  return o + "\"";
}

}  // namespace

std::unique_ptr<CounterSource> counters() {
#ifdef __FreeBSD__
  try { return std::make_unique<FreeBSDCounters>(); } catch (const std::exception &) {}
#endif
  try { return std::make_unique<LinuxCounters>(); } catch (const std::exception &) {}
  return nullptr;
}

Activity::Activity(std::shared_ptr<CounterSource> source, double interval, size_t hist, Clock clock)
    : source_(std::move(source)), interval_(interval), history_(hist), clock_(std::move(clock)),
      last_(-std::numeric_limits<double>::infinity()) {
  for (auto &c : kChannels) { history[c]; peaks[c] = 0.0; }
  if (!source_) error_ = "Activity counters unavailable on this system";
  error = error_;
}

bool Activity::sample(const std::string &disk, const std::string &pool, std::optional<double> at) {
  double now = at ? *at : clock_();
  if (!source_ || now - last_ < interval_) return false;
  last_ = now;
  Raw raw;
  try {
    raw.cpu = source_->cpu();
    raw.disks = source_->disks();
    raw.net = source_->network();
    raw.memory = source_->memory();
  } catch (const std::exception &e) {
    error_ = clean(std::string("Activity counters unavailable: ") + e.what(), 120);
    error = error_;
    return false;
  }
  error_.clear();
  error.clear();
  auto prev = std::move(previous_);
  previous_ = std::make_pair(now, raw);
  if (!prev) return false;
  double elapsed = now - prev->first;
  if (elapsed <= 0) return false;
  const Raw &old = prev->second;
  ActivityValues v;
  for (size_t i = 0; i < raw.cpu.size() && i < old.cpu.size(); i++) {
    double span = (double)raw.cpu[i].second - (double)old.cpu[i].second;
    v.cores.push_back(span > 0 ? std::max(0.0, std::min(1.0, ((double)raw.cpu[i].first - (double)old.cpu[i].first) / span)) : 0.0);
  }
  std::vector<std::string> names;
  if (!disk.empty() && raw.disks.count(disk)) names = {disk};
  else for (auto &kv : raw.disks) if (!skip_disk(kv.first)) names.push_back(kv.first);
  const auto &rdisks = raw.disks;
  const auto &rnet = raw.net;
  auto dd = [&](auto field) {
    double total = 0;
    for (auto &k : names) {
      auto a = old.disks.find(k), b = rdisks.find(k);
      if (a != old.disks.end() && b != rdisks.end() && b->second.*field > a->second.*field)
        total += (double)(b->second.*field - a->second.*field);
    }
    return total / elapsed;
  };
  v.disk_read = dd(&DiskCounters::read_bytes);
  v.disk_write = dd(&DiskCounters::write_bytes);
  v.iops = dd(&DiskCounters::reads) + dd(&DiskCounters::writes);
  auto nd = [&](auto field) {
    double total = 0;
    for (auto &kv : rnet) {
      auto a = old.net.find(kv.first);
      if (a != old.net.end() && kv.second.*field > a->second.*field) total += (double)(kv.second.*field - a->second.*field);
    }
    return total / elapsed;
  };
  v.net_rx = nd(&NetCounters::rx);
  v.net_tx = nd(&NetCounters::tx);
  std::string busiest;
  double best = -1e300;
  for (auto &kv : raw.net) {  // max by growth; ties keep the first name in sorted order, as Python's max does
    auto a = old.net.find(kv.first);
    double growth = (double)(kv.second.rx + kv.second.tx) - (a != old.net.end() ? (double)(a->second.rx + a->second.tx) : 0.0);
    if (growth > best) { best = growth; busiest = kv.first; }
  }
  double sum = 0;
  for (double c : v.cores) sum += c;
  v.cpu = v.cores.empty() ? 0.0 : sum / (double)v.cores.size();
  if (!pool.empty() && now - zfs_last_ >= 1.0) {
    zfs_last_ = now;
    auto written = source_->zfs_written(pool);
    if (written && zfs_previous_ && now > zfs_previous_->first) {
      uint64_t was = zfs_previous_->second;
      v.zfs_write = (*written > was ? (double)(*written - was) : 0.0) / (now - zfs_previous_->first);
    } else if (current && current->zfs_write) v.zfs_write = current->zfs_write;
    zfs_previous_ = written ? std::optional<std::pair<double, uint64_t>>({now, *written}) : std::nullopt;
  } else if (current && current->zfs_write && !pool.empty()) v.zfs_write = current->zfs_write;
  auto push = [&](const std::string &name, double value) {
    auto &h = history[name];
    h.push_back(value);
    if (h.size() > history_) h.pop_front();
    peaks[name] = std::max(value, peaks[name] * 0.995);
  };
  push("disk_write", v.disk_write); push("disk_read", v.disk_read); push("iops", v.iops);
  push("net_rx", v.net_rx); push("net_tx", v.net_tx); push("cpu", v.cpu);
  if (v.zfs_write) push("zfs_write", *v.zfs_write);
  v.memory = raw.memory;
  v.disks = names;
  v.interface_name = busiest;
  v.interfaces = raw.net.size();
  current = v;
  samples++;
  return true;
}

std::string Activity::json() const {
  std::ostringstream o;
  o << "{\"available\":" << (available() ? "true" : "false") << ",\"current\":{";
  if (current) {
    auto &c = *current;
    o << "\"cores\":[";
    for (size_t i = 0; i < c.cores.size(); i++) o << (i ? "," : "") << num(c.cores[i]);
    o << "],\"cpu\":" << num(c.cpu) << ",\"disk_read\":" << num(c.disk_read) << ",\"disk_write\":" << num(c.disk_write)
      << ",\"disks\":[";
    for (size_t i = 0; i < c.disks.size(); i++) o << (i ? "," : "") << quote(c.disks[i]);
    o << "],\"interface\":" << quote(c.interface_name) << ",\"interfaces\":" << c.interfaces << ",\"iops\":" << num(c.iops)
      << ",\"memory\":{";
    if (c.memory.arc) o << "\"arc\":" << *c.memory.arc << ",";
    o << "\"total\":" << c.memory.total << ",\"used\":" << c.memory.used << "},\"net_rx\":" << num(c.net_rx)
      << ",\"net_tx\":" << num(c.net_tx);
    if (c.zfs_write) o << ",\"zfs_write\":" << num(*c.zfs_write);
  }
  o << "},\"error\":" << quote(error_) << ",\"history\":{";
  bool first = true;
  for (auto &kv : history) {
    o << (first ? "" : ",") << quote(kv.first) << ":[";
    first = false;
    for (size_t i = 0; i < kv.second.size(); i++) o << (i ? "," : "") << num(kv.second[i]);
    o << "]";
  }
  o << "},\"peaks\":{";
  first = true;
  for (auto &kv : peaks) { o << (first ? "" : ",") << quote(kv.first) << ":" << num(kv.second); first = false; }
  o << "},\"samples\":" << samples << "}";
  return o.str();
}

}  // namespace dainstall

namespace dainstall {
void attach_activity(Monitor &monitor, std::shared_ptr<Activity> activity) {
  monitor.on_poll = [activity](const std::string &disk, const std::string &pool) { activity->sample(disk, pool); };
  monitor.activity_json = [activity] { return activity->json(); };
}
}  // namespace dainstall
