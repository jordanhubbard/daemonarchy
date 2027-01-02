// SPDX-License-Identifier: BSD-2-Clause
#include "pi_report.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "gpu_report.hpp"

namespace gpureport {

const char* const PI_LOG_NAME = "GPULOG.TXT";
const char* const PI_V3D_BEGIN = "STEP v3d-registers: reading now; if the machine stops here, power it off and on";
const char* const PI_V3D_END = "STEP v3d-registers: read returned";

namespace {

std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

// The value of "key=value" among space-separated words, "" when absent.
std::string field(const std::string& text, const std::string& key) {
  std::istringstream in(text);
  std::string word;
  while (in >> word)
    if (word.compare(0, key.size() + 1, key + "=") == 0) return word.substr(key.size() + 1);
  return "";
}

std::string or_none(const std::string& s) { return s.empty() ? "none" : s; }

void log_matching(const PiHost& h, const std::string& text, const std::string& prefix) {
  static const char* const words[] = {"efifb", "v3d", "vc4", "drm", "linuxdrv", "vt_efifb", "v3dprobe"};
  std::istringstream in(text);
  std::string line;
  int shown = 0;
  while (std::getline(in, line) && shown < 60)
    for (const char* w : words)
      if (line.find(w) != std::string::npos) {
        h.log(prefix + line);
        ++shown;
        break;
      }
}

}  // namespace

bool is_pi5(const std::string& product) { return product.find("Raspberry Pi 5") != std::string::npos; }

bool v3d_read_stopped_before(const std::string& log) {
  size_t begin = log.rfind(PI_V3D_BEGIN);
  if (begin == std::string::npos) return false;
  size_t end = log.rfind(PI_V3D_END);
  return end == std::string::npos || end < begin;
}

bool v3d_clock_on(const std::string& firmware) { return field(firmware, "v3d_clock_state") == "1"; }

bool v3d_identified(const std::string& registers, unsigned* version) {
  std::string v = field(registers, "core_ident0");
  if (v.empty()) return false;
  unsigned long id = std::strtoul(v.c_str(), nullptr, 16);
  if ((id & 0xffffffUL) != 0x443356UL) return false;  // "V3D"
  if (version) *version = static_cast<unsigned>((id >> 24) & 0xff);
  return true;
}

void collect_pi(const PiHost& h, const std::string& earlier) {
  auto get = [&](const std::vector<std::string>& argv) { return trim(h.run(argv)); };
  std::string product = get({"kenv", "-q", "smbios.system.product"});
  h.log("=== daemonarchy-gpu-report, Raspberry Pi ===");
  h.log("time: " + get({"date", "-u"}));
  h.log("kernel: " + get({"uname", "-a"}));
  h.log("STEP board: " + or_none(product));
  h.log("STEP firmware mode: acpi.oem=" + or_none(get({"kenv", "-q", "acpi.oem"})) +
        " loader.fdt=" + or_none(get({"kenv", "-q", "fdtp"})));

  std::string modules = h.run({"kldstat"});
  h.log(std::string("STEP display: efifb_drm ") + (modules.find("efifb_drm") != std::string::npos ? "loaded" : "not loaded"));
  std::string nodes;
  for (const auto& n : h.list("/dev/dri")) nodes += "/dev/dri/" + n + " ";
  h.log("STEP dri nodes: " + or_none(trim(nodes)));

  std::string renderer = "not determined (no eglinfo on this system, or no EGL device)";
  std::string egl = h.run({"eglinfo", "-B"});
  if (!egl.empty()) {
    Report r = build_report({{"eglinfo-default", egl}});
    if (r.has_session) renderer = r.session.renderer + " [" + r.session.classification + "]";
  }
  h.log("STEP renderer: " + renderer);

  if (!is_pi5(product)) {
    h.log("STEP v3dprobe: skipped, this is not a Raspberry Pi 5");
  } else {
    h.run({"kldload", "-n", "v3dprobe"});
    bool loaded = h.run({"kldstat"}).find("v3dprobe") != std::string::npos;
    h.log(std::string("STEP v3dprobe module: ") + (loaded ? "loaded" : "did not load"));
    if (loaded) {
      h.log("STEP power manager: reading");
      h.log("STEP power manager: " + or_none(get({"sysctl", "-n", "hw.v3dprobe.pm"})));
      h.log("STEP firmware mailbox: asking for the V3D clock");
      std::string firmware = get({"sysctl", "-n", "hw.v3dprobe.firmware"});
      h.log("STEP firmware mailbox: " + (firmware.empty() ? std::string("no answer") : firmware));
      if (!v3d_clock_on(firmware)) {
        h.log("STEP v3d-registers: not read, the firmware does not report the V3D clock on (a read could hang the machine)");
      } else if (v3d_read_stopped_before(earlier)) {
        h.log("STEP v3d-registers: not read, an earlier run stopped the machine at this step");
      } else {
        h.log(PI_V3D_BEGIN);
        h.run({"sysctl", "hw.v3dprobe.read_v3d=1"});
        h.log(PI_V3D_END);
        std::string regs = get({"sysctl", "-n", "hw.v3dprobe.v3d"});
        h.log("STEP v3d-registers: " + or_none(regs));
        unsigned version = 0;
        if (v3d_identified(regs, &version))
          h.log("STEP result: V3D " + std::to_string(version) + " answers under this firmware. No driver is attached to it yet.");
        else
          h.log("STEP result: the V3D signature was not read.");
      }
    }
  }
  log_matching(h, h.run({"dmesg"}), "dmesg: ");
  h.log("STEP acceleration: none; the desktop renders on the CPU (Daemonarchy has no V3D driver yet)");
  h.log("=== end ===");
}

int run_pi() {
  const std::string dir = "/tmp/gpulog-esp";
  ::mkdir(dir.c_str(), 0700);
  run_command({"mount", "-t", "msdosfs", "-o", "sync,noatime", "/dev/gpt/ESP", dir});
  struct stat mounted {}, parent {};
  bool esp = ::stat(dir.c_str(), &mounted) == 0 && ::stat("/tmp", &parent) == 0 && mounted.st_dev != parent.st_dev;

  std::string earlier;
  std::vector<int> fds;
  std::vector<std::string> paths = {std::string("/var/log/daemonarchy-gpu.log")};
  if (esp) paths.push_back(dir + "/" + PI_LOG_NAME);
  for (const auto& p : paths) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    if (in) ss << in.rdbuf();
    earlier += ss.str();
    int fd = ::open(p.c_str(), O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (fd >= 0) fds.push_back(fd);
  }

  PiHost host;
  host.run = [](const std::vector<std::string>& argv) { return run_command(argv); };
  host.list = [](const std::string& path) {
    std::vector<std::string> out;
    if (DIR* d = ::opendir(path.c_str())) {
      while (dirent* e = ::readdir(d))
        if (e->d_name[0] != '.') out.push_back(e->d_name);
      ::closedir(d);
    }
    return out;
  };
  host.log = [&fds](const std::string& line) {
    std::string out = line + "\n";
    std::fputs(out.c_str(), stdout);
    std::fflush(stdout);
    for (int fd : fds)
      if (::write(fd, out.data(), out.size()) == static_cast<ssize_t>(out.size())) ::fsync(fd);
  };
  collect_pi(host, earlier);
  for (int fd : fds) ::close(fd);
  if (esp) {
    run_command({"umount", dir});
    std::printf("\nSaved: %s on the stick's EFI partition, and /var/log/daemonarchy-gpu.log\n", PI_LOG_NAME);
  } else {
    std::printf("\nSaved: /var/log/daemonarchy-gpu.log (the EFI partition /dev/gpt/ESP could not be mounted)\n");
  }
  return 2;
}

}  // namespace gpureport
