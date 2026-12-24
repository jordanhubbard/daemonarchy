// The commands of daemonarchy-pkg over the dnix library: what the command line, the pkg(8) shim, the privileged helper and the
// window all call. Each returns the process exit status and writes to the given streams.
//
// Output of the helper is the installer's own event vocabulary: `@@phase install`, `@@plan {...}` (daemonarchy/install-plan@1), the
// log lines of the operation, and always one last `@@result {...}` (daemonarchy/gui-result@1) with the status and why.
// Exit status of a run: 0 done, 1 failed, 3 refused (the plan changed, or nothing to do), 4 refused because a signature is missing,
// 5 the sources could not be read. For 3, 4 and 5 nothing has changed on the system.
#pragma once
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "plan.h"
#include "repo.h"

namespace dnix {

constexpr int kOk = 0, kFailed = 1, kUsage = 2, kRefusedPlan = 3, kRefusedUnsigned = 4, kSourcesFailed = 5;
constexpr const char *kResultSchema = "daemonarchy/gui-result@1";

struct PkgOptions {
  std::string root;                       // "" is the running system
  std::string config;                     // a repos.json other than <root>/etc/daemonarchy/repos.json
  std::vector<std::string> sources, keys; // added to the configured ones
  std::string arch, cafile;
  bool dev = false, json = false, events = false, strict_config = false, yes = false, dry_run = false, installed_only = false;
  FILE *out = nullptr, *err = nullptr;    // default stdout, stderr
};

// The configuration with the options' additions applied.
RepoConfig effective_config(const PkgOptions &o);

int pkg_search(const PkgOptions &o, const std::vector<std::string> &words);
int pkg_list(const PkgOptions &o);
int pkg_info(const PkgOptions &o, const std::string &name);
int pkg_files(const PkgOptions &o, const std::string &name, bool quiet = false);
int pkg_which(const PkgOptions &o, const std::string &path, bool quiet = false);
int pkg_stats(const PkgOptions &o);
int pkg_repos(const PkgOptions &o);
int pkg_generations(const PkgOptions &o);
int pkg_plan(const PkgOptions &o, const std::string &action, const std::vector<std::string> &names);
// action: install, remove or upgrade. identity: "" runs whatever the plan is now (command line); a value runs only that plan (helper).
int pkg_run(const PkgOptions &o, const std::string &action, const std::vector<std::string> &names, const std::string &identity);
// The unprivileged front of an install on the host: read the catalog, print the plan, ask (unless -y), and return -1 with the plan's
// identity in *identity when a job should run it; any other value is the exit status (nothing to do, refused, declined, failed).
int pkg_approve(const PkgOptions &o, const std::string &action, const std::vector<std::string> &names, std::string *identity);
int pkg_rollback(const PkgOptions &o, int to);
int pkg_verify(const PkgOptions &o);
int pkg_gc(const PkgOptions &o, int keep);

// Changing the running system is a farmd job, never a local execution (docs/roadmap/local-jobs-through-farmd.md). A binary that can
// reach farmd installs these; with none (the helper, the tests) and for --root OTHER the verbs run in-process as before.
struct JobHooks {
  std::function<int(const std::vector<std::string> &args)> submit;   // args: the dinst-pkg verb and its arguments; blocks and streams
  std::function<int(const std::string &id)> attach;                  // "" is the newest pkg job
  bool any_root = false;                                             // tests: submit for --root R too (a real binary never sets it)
};
void set_job_hooks(JobHooks h);

// The command line of `daemonarchy-pkg` and, with argv[0] "pkg", the pkg(8) compatible subset.
int pkg_main(int argc, char **argv);
// The command line of `daemonarchy-pkg-helper ACTION --identity ID NAME...` and `daemonarchy-pkg-helper refresh`.
int helper_main(int argc, char **argv);

}  // namespace dnix
