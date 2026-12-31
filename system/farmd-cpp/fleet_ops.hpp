// SPDX-License-Identifier: BSD-2-Clause
// Operating the farm from an operator host: install, tune and restart farmd on a worker over ssh, install the boot
// service, install the fleet page as a systemd user service. Every ssh invocation is an argument vector run by
// fork/exec (never a shell string built here); the remote command is the one last argument, as ssh takes it.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "json.hpp"

namespace farmd {

struct Proc {
  int code = -1;               // exit status; 128+signal when killed; 127 when it could not be started
  std::string out, err;
  bool started = false;
};

// Runs ARGV (execvp, no shell), writes INPUT to its standard input, collects standard output and error. timeout_s 0: none.
Proc run_argv(const std::vector<std::string>& argv, const std::string& input = "", int timeout_s = 0);

// Runs one remote command through the ssh invocation PREFIX (everything up to, excluding, the remote command).
Proc ssh_run(const std::vector<std::string>& prefix, const std::string& script, const std::string& input = "", int timeout_s = 0);

// A ustar archive of (name, content) members, every one mode 0755 (the worker chmods them anyway).
std::string make_tar(const std::vector<std::pair<std::string, std::string>>& members);

// Where the farmd etc files (farmd.worker.json, farmd-run, rc.d/farmd) are: EXPLICIT, $FARMD_ETC, system/farmd-cpp/etc
// found from the current directory or the executable upward, then the installed share directory. "" when none.
std::string find_etc_dir(const std::string& explicit_dir);

// The remote commands (shell text run by the worker's sh). Exposed so tests can assert on them.
extern const char* const kInstallFiles;
extern const char* const kInstallConfig;
extern const char* const kRcActive;
extern const char* const kRcRestart;
extern const char* const kStopOld;
extern const char* const kDaemonStart;

struct DeployOptions {
  std::string node, bindir, etc_dir, version_file;
  long long maxrun = 0;
  bool install_only = false;
};
// farmctl fleet deploy: lay down farmd, farmctl, VERSION (if present), farmd-run and the rendered config on the worker as the
// ssh user, then refresh it through the rc.d service when installed, else daemon(8). Returns an exit code; messages on out/err.
int fleet_deploy(const DeployOptions& o, const std::vector<std::string>& ssh, std::string* out, std::string* err);

struct TuneOptions {
  std::string node, metrics, mesh_src_dir;
  long long max_running = 0, max_mem_mib = 0;   // max_mem_mib: the node's ceiling for one task's memory (limits.mem_bytes)
  double per_cpu = 0, start_settle = 0, backlog_ratio = 0;
  bool have_start_settle = false, have_backlog_ratio = false, no_restart = false;
};
// The keys a TuneOptions changes ("mesh.src_dir" is nested), given the worker's CPU count when --per-cpu is used.
Json tune_patch(const TuneOptions& o, long long ncpu);
// Sets every key of PATCH in CONFIG; a dotted key creates the nested objects.
void apply_patch(Json* config, const Json& patch);
int fleet_tune(const TuneOptions& o, const std::vector<std::string>& ssh, std::string* out, std::string* err);

// farmctl fleet rc-install: install the rc.d script and enable the service with sudo -n.
int fleet_rc_install(const std::string& etc_dir, const std::vector<std::string>& ssh, std::string* out, std::string* err);

// ---- the fleet page as a systemd user service ----
std::string unit_quote(const std::string& s);
std::string unit_exec_line(const std::string& farmctl_path, const std::string& registry, const std::string& config, const std::string& listen,
                           const std::string& base, const std::string& name, const std::vector<std::string>& extra);
std::string unit_render(const std::string& exec_line, const std::string& directory);
// The ExecStart of the farmd-fleet event service (`farmctl fleet service install-events`): follows the registry file, announces itself over mDNS.
std::string unit_exec_line_events(const std::string& binary, const std::string& registry, const std::string& listen, const std::string& name, const std::vector<std::string>& extra);
struct ServiceOptions {
  std::string command;                 // install, install-events, uninstall or status
  std::string farmctl, config, registry;   // install: the farmctl to run (copied under ~/.local/farmd-fleet/bin), the optional farm config, and the registry (default ~/.config/farmctl/fleet.json); install-events: farmctl is the farmd-fleet binary
  std::string listen = "0.0.0.0:8099", port_base = "28391";
  std::vector<std::string> extra;      // handed to `farmctl fleet monitor` as they are
  std::string home, xdg_config_home;   // default: $HOME and $XDG_CONFIG_HOME
};
int fleet_service(const ServiceOptions& o, std::string* out, std::string* err);

}  // namespace farmd
