// daemonarchy-pkg, and pkg (a link to it). Changing the running system is a farmd job on this host: the shim submits a dinst-pkg job
// (root, fixed helper, constrained arguments) and blocks to stream it; Ctrl-C cancels the job and waits; the detach key (Ctrl-] by
// default, --detach-key ^X) leaves it running and `pkg attach [ID]` rejoins it. There is no local fallback.
#include <string>
#include <vector>

#include "system/farmd-cpp/client.hpp"
#include "pkgcmd.h"

namespace {
farmd::AttachOptions attach_options(std::string *detach) {
  farmd::AttachOptions ao;
  if (!detach->empty() && !farmd::parse_detach_key(*detach, &ao.detach_key)) {
    fputs("pkg: --detach-key wants ^X, ctrl-X, one character or none\n", stderr);
    ao.detach_key = -2;   // refused below
  }
  return ao;
}

// A job's outcome as pkg's exit status: 0 done, 1 failed, 4 farmd not reachable, 7 detached, 130 interrupted; the rest as farmd's.
int pkg_exit(int job) { return job == farmd::kJobFailed ? dnix::kFailed : job; }

int unreachable_hint(int rc) {
  if (rc == farmd::kJobUnreachable)
    fputs("pkg: farmd is not running on this host (it runs every install; start it: service farmd start)\n", stderr);
  return rc;
}
}  // namespace

int main(int argc, char **argv) {
  // --detach-key KEY may stand anywhere; take it out before the command line is read
  std::string detach;
  std::vector<char *> rest;
  for (int i = 0; i < argc; i++) {
    if (std::string(argv[i]) == "--detach-key" && i + 1 < argc) detach = argv[++i];
    else rest.push_back(argv[i]);
  }
  farmd::AttachOptions ao = attach_options(&detach);
  if (ao.detach_key == -2) return dnix::kUsage;
  farmd::FarmClient client(farmd::default_local_endpoint(), "", 30);
  dnix::JobHooks hooks;
  hooks.submit = [&](const std::vector<std::string> &args) {
    farmd::Json a = farmd::Json::array();
    for (const auto &s : args) a.push(s);
    farmd::Json spec = farmd::Json::object(), labels = farmd::Json::object();
    spec["kind"] = "dinst-pkg";
    spec["args"] = a;
    labels["origin"] = "pkg";
    labels["verb"] = args.empty() ? "" : args[0];
    spec["labels"] = labels;
    return unreachable_hint(pkg_exit(farmd::run_job(client, spec, "", ao, "pkg")));
  };
  hooks.attach = [&](const std::string &id) {
    std::string use = id.empty() ? farmd::last_job_id(client, "origin=pkg") : id;
    if (use.empty()) { fputs("pkg: no pkg job to attach to\n", stderr); return dnix::kFailed; }
    return unreachable_hint(pkg_exit(farmd::attach_job(client, use, ao, "pkg")));
  };
  dnix::set_job_hooks(hooks);
  return dnix::pkg_main((int)rest.size(), rest.data());
}
