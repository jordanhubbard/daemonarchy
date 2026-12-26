// SPDX-License-Identifier: BSD-2-Clause
// `farmctl fleet runner`: the lifecycle of the farm's runners as data. A declarative inventory (JSON, mode 0600, default
// ~/.config/farmd-fleet/runners.json) records every runner the operator declared (static hosts with their ssh access) and every
// runner this inventory created (on-demand VMs and jails on a named host, cloud VMs through a provider spec). A provider spec is
// DATA: argument-vector templates with placeholders for create, install, ssh-info, list and delete; no vendor is named in code.
//
//   farmctl fleet runner plan --abi A [--workload W] [--cpus N]        propose sizes from farm history and measured limits
//   farmctl fleet runner add|update|remove|list|show|verify|repair ...  static runners (and records of created ones)
//   farmctl fleet runner create --provider SPEC --abi A ...            create -> install -> ssh -> bootstrap -> register -> verify
//   farmctl fleet runner delete NAME                                    drain -> unregister -> provider delete -> storage reclaimed
//   farmctl fleet runner drain|undrain|register|unregister|bootstrap NAME
//   farmctl fleet runner provider list|check SPEC
//
// Every command is an argument vector run by fork/exec (never a shell string built here; on-demand hosts get one quoted remote
// command, as ssh takes it). `--dry-run` prints what would run and changes nothing. Nothing that carries a credential is stored:
// a key is a path, a provider's own CLI holds its own login.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "fleet_ops.hpp"
#include "json.hpp"

namespace farmd {

// What the commands run through: the real process runner, or a fake in the tests.
struct RunnerEnv {
  std::string inventory, farm_config, registry, providers_dir, history_dir, bindir, etc_dir;
  bool dry_run = false, json = false;
  std::function<Proc(const std::vector<std::string>&, const std::string&, int)> run;   // default: run_argv
  std::function<long long()> now;                                                       // epoch seconds; default: time(2)
  std::string out, err;                                                                 // what the command printed
};

// The command line after "fleet runner" (options anywhere). Prints to stdout/stderr; returns the farmctl exit code.
int runner_main(const std::vector<std::string>& args);
// The same on an explicit environment (tests); defaults are filled from HOME for the empty fields.
int runner_run(RunnerEnv& env, const std::vector<std::string>& args);

// ---- the pieces, exposed for the tests ----
struct Sizing {
  long long cpus = 0, mem_gib = 0, disk_gb = 0, jobs = 0;
  std::vector<std::string> notes;
};
// Proposed size for ABI and WORKLOAD (world, chromium, ports, test, general). CPUS_HINT 0: the workload's default. HISTORY_DIR: the farm
// o13y directory (run/metrics/NAME.prom files); "" or missing: the measured baseline only.
Sizing plan_sizing(const std::string& abi, const std::string& workload, long long cpus_hint, const std::string& history_dir);

// Substitutes {name} placeholders in every token; {{ and }} are literal braces. False (with *err) on an unknown placeholder.
bool render_tokens(const std::vector<std::string>& tpl, const std::map<std::string, std::string>& vars, std::vector<std::string>* out, std::string* err);

// A runner's ssh invocation up to, excluding, the remote command.
std::vector<std::string> runner_ssh_argv(const Json& runner);

}  // namespace farmd
