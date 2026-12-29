// daemonarchy-net: the machine as the program sees it. Every command it runs (ifconfig, route, dhclient, wpa_supplicant, ...) goes through a
// Host so the logic can be tested with a scripted one; files are real files under Paths, which tests point at a temporary directory.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace dnet {

struct RunResult {
  int status = -1;       // exit status; 127 when the program is not found; -1 when killed by a signal
  bool timed_out = false;
  std::string out;       // standard output and standard error together
  bool ok() const { return status == 0 && !timed_out; }
};

class Host {
 public:
  virtual ~Host() = default;
  // Run argv (no shell), wait at most timeout_s seconds (0 = no limit), then kill its process group.
  virtual RunResult run(const std::vector<std::string> &argv, int timeout_s = 0) = 0;
  virtual bool have(const std::string &program) = 0;  // is the program on PATH
  virtual void sleep_s(double seconds) = 0;
  virtual long now() = 0;                             // seconds since the epoch
};

class RealHost : public Host {
 public:
  RunResult run(const std::vector<std::string> &argv, int timeout_s = 0) override;
  bool have(const std::string &program) override;
  void sleep_s(double seconds) override;
  long now() override;
};

// Where things live. Defaults are the installed system's; DAEMONARCHY_NET_ROOT puts every path under another root (tests, the installer's chroot).
struct Paths {
  std::string state = "/tmp/daemonarchy-network";          // bring-up scratch: reports, results, leases of the probe
  std::string log = "/var/log/daemonarchy-net.log";
  std::string run = "/var/run/daemonarchy-net";            // netselect candidates, owner and the pin
  std::string resolv = "/etc/resolv.conf";
  std::string boot_leases = "/var/db";                     // dhclient.leases.IF
  std::string dhclient_piddir = "/var/run/dhclient";
  std::string wpa_conf = "/tmp/wpa_supplicant.conf";
  std::string wpa_ctrl = "/var/run/wpa_supplicant";
  std::string debug_state = "/var/db/daemonarchy/remote-debug";  // the debug grant, where the saved Wi-Fi profile is kept
  std::string firmware_dirs = "/boot/firmware";            // where the kernel looks for firmware blobs (firmware(9))
  std::string extra_firmware_dirs = "/usr/local/share/daemonarchy-installer/firmware";  // media copies, reported when the real place lacks the blob
  std::string share = "/usr/local/share/daemonarchy-installer";  // build-epoch, certificates
  std::string self = "/usr/sbin/daemonarchy-net";
  static Paths from_env();
};

}  // namespace dnet
