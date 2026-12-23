// SPDX-License-Identifier: BSD-2-Clause
// make: the thin shim. `make [target...]` runs the Bazel command that the Makefile names for each target as a farmd job on this
// host, blocks and streams its output; Ctrl-C cancels the job and waits for farmd; the detach key (Ctrl-] by default) leaves it
// running; `make attach [ID]` rejoins it. No other logic: the Makefile is read statically, never executed or expanded.
//
// A Makefile names its targets in comment lines (any number, in any order):
//     # bazel: TARGET VERB LABEL...        e.g.   # bazel: all build //pkgs/archivers/gzip:gzip
// VERB is build, test, run or query; a target with several lines runs them in order; `make` alone means target "all".
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "client.hpp"

using namespace farmd;

namespace {
struct Step { std::string verb; std::vector<std::string> labels; };
using Targets = std::map<std::string, std::vector<Step>>;

bool file_exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); }

std::string absolute(const std::string& d) {
  char buf[4096];
  if (d.empty() || d == ".") return getcwd(buf, sizeof buf) ? buf : ".";
  if (d[0] == '/') return d;
  return std::string(getcwd(buf, sizeof buf) ? buf : ".") + "/" + d;
}

std::string find_workspace(std::string dir) {
  while (!dir.empty()) {
    if (file_exists(dir + "/MODULE.bazel") || file_exists(dir + "/WORKSPACE") || file_exists(dir + "/WORKSPACE.bazel")) return dir;
    size_t s = dir.rfind('/');
    if (s == std::string::npos || s == 0) return file_exists("/MODULE.bazel") ? "/" : "";
    dir = dir.substr(0, s);
  }
  return "";
}

bool read_targets(const std::string& makefile, Targets* out, std::vector<std::string>* order) {
  std::ifstream f(makefile);
  if (!f) return false;
  static const std::regex re("^#[ \t]*bazel:[ \t]+([A-Za-z0-9_.-]+)[ \t]+(build|test|run|query)[ \t]+(.+?)[ \t]*$");
  std::string line;
  while (std::getline(f, line)) {
    std::smatch m;
    if (!std::regex_search(line, m, re)) continue;
    Step s;
    s.verb = m[2];
    std::istringstream is(m[3].str());
    for (std::string w; is >> w;) s.labels.push_back(w);
    if (!out->count(m[1])) order->push_back(m[1]);
    (*out)[m[1]].push_back(s);
  }
  return true;
}

int make_exit(int job) { return job == kJobFailed ? 2 : job; }   // make exits 2 when a recipe fails
}  // namespace

int main(int argc, char** argv) {
  std::string dir = ".", detach = "", attach_id;
  bool dry = false, attach = false;
  std::vector<std::string> goals;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "-C" && i + 1 < argc) dir = argv[++i];
    else if (a.rfind("-C", 0) == 0 && a.size() > 2) dir = a.substr(2);
    else if (a == "-n" || a == "--dry-run") dry = true;
    else if (a == "--detach-key" && i + 1 < argc) detach = argv[++i];
    else if (a == "-j" && i + 1 < argc && isdigit(static_cast<unsigned char>(argv[i + 1][0]))) ++i;   // accepted and ignored: farmd schedules
    else if (a.rfind("-j", 0) == 0 || a == "-k" || a == "-s" || a == "-w") continue;
    else if (a == "--") { for (++i; i < argc; i++) goals.push_back(argv[i]); }
    else if (!a.empty() && a[0] == '-') { fprintf(stderr, "make: unknown option %s\n", a.c_str()); return 2; }
    else if (goals.empty() && a == "attach") attach = true;
    else if (attach && attach_id.empty()) attach_id = a;
    else goals.push_back(a);
  }
  AttachOptions ao;
  if (!detach.empty() && !parse_detach_key(detach, &ao.detach_key)) { fprintf(stderr, "make: --detach-key wants ^X, ctrl-X, one character or none\n"); return 2; }
  FarmClient client(default_local_endpoint(), "", 30);

  if (attach) {
    if (attach_id.empty()) attach_id = last_job_id(client, "origin=make");
    if (attach_id.empty()) { fprintf(stderr, "make: no make job to attach to\n"); return 2; }
    return make_exit(attach_job(client, attach_id, ao, "make"));
  }

  std::string cwd = absolute(dir), makefile;
  for (const char* n : {"/GNUmakefile", "/makefile", "/Makefile"}) if (file_exists(cwd + n)) { makefile = cwd + n; break; }
  if (makefile.empty()) { fprintf(stderr, "make: *** No targets specified and no makefile found.  Stop.\n"); return 2; }
  Targets targets;
  std::vector<std::string> order;
  read_targets(makefile, &targets, &order);
  if (goals.empty()) goals.push_back("all");
  for (const auto& g : goals)
    if (!targets.count(g)) { fprintf(stderr, "make: *** No rule to make target '%s'.  Stop.\n", g.c_str()); return 2; }
  std::string ws = find_workspace(cwd);
  if (ws.empty()) { fprintf(stderr, "make: *** no Bazel workspace (MODULE.bazel) at or above %s.  Stop.\n", cwd.c_str()); return 2; }

  for (const auto& g : goals) {
    for (const auto& step : targets[g]) {
      Json args = Json::array();
      args.push(ws); args.push(step.verb);
      for (const auto& l : step.labels) args.push(l);
      if (dry) {
        printf("bazel %s", step.verb.c_str());
        for (const auto& l : step.labels) printf(" %s", l.c_str());
        printf("\n");
        continue;
      }
      Json spec = Json::object();
      spec["kind"] = "bazel"; spec["args"] = args;
      Json labels = Json::object();
      labels["origin"] = "make"; labels["make"] = g; labels["cwd"] = cwd.substr(0, 250);
      spec["labels"] = labels;
      int rc = run_job(client, spec, "", ao, "make");
      if (rc != kJobOk) return make_exit(rc);
    }
  }
  return 0;
}
