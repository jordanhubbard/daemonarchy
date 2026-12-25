// SPDX-License-Identifier: BSD-2-Clause
// Reboot a coordinator host without killing the work it is driving (`farmctl safe-reboot`).
//
// The bare /sbin/reboot in cron killed a coding session and the agents it was running at 03:00 on 2026-12-23: three agents were each
// watching a remote farmd job, and two of those jobs finished (and failed) with nobody left to read them. This guard replaces it.
//
//   farmctl safe-reboot --check      print why the host is busy; exit 0 when free, 1 when busy. No side effects.
//   farmctl safe-reboot --dry-run    run the whole decision, say what it would do, do not reboot
//   farmctl safe-reboot              reboot when free; otherwise defer (exit 75) until MAX_DEFER_MINUTES, then reboot anyway
//
// Busy means any of: an agent transcript under a user's ~/.claude/projects written in the last ACTIVE_MINUTES (a live session or
// subagent), or a running or queued job on a worker of the fleet registry (or on the local farmd). Run it from cron every 15 minutes
// inside the maintenance window (scripts/fleet/etc/fleet-safe-reboot.cron). Before a reboot it drains the local farmd and writes
// STATE_DIR/last-reboot.json naming what was interrupted, so the next session can resume it.
//
// Configuration: /etc/fleet-safe-reboot.conf (KEY=value lines) or the environment; the file wins, as it did when a shell sourced it.
// FARMD_PROBE_CMD (a command run by sh) prints one "NAME RUNNING QUEUED" line per farmd to inspect; the default reads the registry
// and the local socket.
#pragma once
#include <functional>
#include <map>
#include <ostream>
#include <string>
#include <vector>

namespace farmd {

using RebootConfig = std::map<std::string, std::string>;

// Defaults, then the environment (ENV), then the file named by ENV["SAFE_REBOOT_CONF"] (default /etc/fleet-safe-reboot.conf).
RebootConfig load_reboot_config(const std::map<std::string, std::string>& env);
// POSIX-shell-like word splitting (whitespace, single and double quotes, backslash).
std::vector<std::string> shell_split(const std::string& s);

struct Farmd { std::string name; long running = 0, queued = 0; };
std::vector<Farmd> farmd_counts(const RebootConfig& cfg, std::ostream& log);
std::vector<std::string> active_transcripts(const RebootConfig& cfg, long now);
std::vector<std::string> busy_reasons(const RebootConfig& cfg, long now, std::ostream& log);

enum class RebootMode { Run, Check, DryRun };
struct RebootHooks {
  std::function<void(const std::vector<std::string>&)> reboot;   // default: execvp (does not return on success)
  std::function<void(const std::string&)> syslog;                // default: logger -t fleet-safe-reboot
};
// Returns the exit code: 0 free or done, 1 busy (--check), 75 deferred. UPTIME_S is how long the host has been up.
int safe_reboot(const RebootConfig& cfg, RebootMode mode, long now, long uptime_s, std::ostream& out, const RebootHooks& hooks);
// farmctl entry: ARGS after "safe-reboot".
int safe_reboot_main(const std::vector<std::string>& args);

}  // namespace farmd
