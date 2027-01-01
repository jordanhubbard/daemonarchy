#include "host.h"

#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <thread>

#include "system/common/posix.hpp"
#include "util.h"

namespace dnet {

RunResult RealHost::run(const std::vector<std::string> &argv, int timeout_s) {
  RunResult r;
  if (argv.empty()) return r;
  dposix::ProcessOptions opt;
  opt.stdout_mode = dposix::StreamMode::Capture;
  opt.stderr_mode = dposix::StreamMode::Discard;
  opt.merge_stderr = true;
  opt.timeout_ms = timeout_s > 0 ? timeout_s * 1000 : 0;
  opt.new_pgroup = true;
  dposix::ProcessResult pr = dposix::run_process(argv, opt);
  if (pr.spawn_failed) return r;
  r.out = std::move(pr.out);
  r.timed_out = pr.timed_out;
  r.status = pr.exited ? pr.exit_code : -1;
  return r;
}

bool RealHost::have(const std::string &program) {
  if (program.find('/') != std::string::npos) return access(program.c_str(), X_OK) == 0;
  const char *path = getenv("PATH");
  std::string p = path ? path : "/sbin:/bin:/usr/sbin:/usr/bin:/usr/local/sbin:/usr/local/bin";
  for (auto &d : split(p, ':')) if (!d.empty() && access((d + "/" + program).c_str(), X_OK) == 0) return true;
  return false;
}
void RealHost::sleep_s(double s) { std::this_thread::sleep_for(std::chrono::milliseconds((long)(s * 1000))); }
long RealHost::now() { return (long)time(nullptr); }

Paths Paths::from_env() {
  Paths p;
  const char *root = getenv("DAEMONARCHY_NET_ROOT");
  if (root && *root) {
    std::string r = root;
    for (std::string *s : {&p.state, &p.log, &p.run, &p.resolv, &p.boot_leases, &p.dhclient_piddir, &p.wpa_conf, &p.wpa_ctrl, &p.debug_state, &p.firmware_dirs,
                           &p.extra_firmware_dirs, &p.share})
      *s = r + *s;
  }
  auto over = [](const char *name, std::string *s) { const char *e = getenv(name); if (e && *e) *s = e; };
  over("DAEMONARCHY_NET_STATE", &p.state);
  over("DAEMONARCHY_NET_LOG", &p.log);
  over("DAEMONARCHY_NET_RUN", &p.run);
  over("DAEMONARCHY_NET_RESOLV", &p.resolv);
  over("DAEMONARCHY_NET_SELF", &p.self);
  return p;
}

}  // namespace dnet
