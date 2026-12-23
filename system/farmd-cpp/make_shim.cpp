// SPDX-License-Identifier: BSD-2-Clause
// make: the thin shim (docs/make-pkg-shims.md). One command line is one Bazel operation, run as a farmd job on this host: the shim
// blocks and streams the job's output; Ctrl-C cancels the job and waits for farmd; the detach key (Ctrl-] by default) leaves it
// running; `make attach [ID]` rejoins it. No Makefile is read, no variable is evaluated, `-f` and `-V` are refused; only DESTDIR and
// MAKEOBJDIRPREFIX are understood. The static target table below is the same one as overlay-1.7/usr/bin/make's.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "client.hpp"

using namespace farmd;

namespace {
bool exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }

std::string find_workspace(std::string dir) {
  while (!dir.empty()) {
    if (exists(dir + "/MODULE.bazel") || exists(dir + "/WORKSPACE") || exists(dir + "/WORKSPACE.bazel")) return dir;
    size_t s = dir.rfind('/');
    if (s == std::string::npos) return "";
    if (s == 0) return exists("/MODULE.bazel") ? "/" : "";
    dir = dir.substr(0, s);
  }
  return "";
}

// One step of a target: a job of a kind with arguments (a Bazel verb, a copy, a mkdir).
struct Step { std::string kind; std::vector<std::string> args; bool query_kernel = false; };

struct Options {
  std::string cwd, dest, prefix, jobs;
  bool keep = false, dry = false;
};

std::string cwd_now() { char b[4096]; return getcwd(b, sizeof b) ? b : "."; }
std::string join(const std::string& a, const std::string& b) { return (a.empty() || a == "/" ? "" : a) + "/" + b; }

// bazel verb + flags with a direct equivalent (-j, -k, MAKEOBJDIRPREFIX) + targets; the workspace argument is any directory inside it
Step bz(const Options& o, const std::string& verb, std::vector<std::string> rest) {
  Step s{"bazel", {o.cwd, verb}};
  if (verb == "build" || verb == "test") {
    if (!o.jobs.empty()) s.args.push_back("--jobs=" + o.jobs);
    if (o.keep) s.args.push_back("--keep_going");
    if (!o.prefix.empty()) s.args.push_back("--symlink_prefix=" + o.prefix + "/bazel-");
  }
  for (auto& r : rest) s.args.push_back(r);
  return s;
}

std::vector<Step> copy_tree(const Options& o, const std::string& src, const std::string& dst) {
  return {Step{"mkdir", {"-p", dst}}, Step{"cp", {"-R", src + "/.", dst + "/"}}};
}

// Returns false (with a message) for a target with no equivalent; *note is set for a target that does nothing.
bool plan(const std::string& t, const Options& o, std::vector<Step>* out, std::string* msg, int* rc) {
  std::string ws = find_workspace(o.cwd);
  std::string bindir = (o.prefix.empty() ? (ws.empty() ? o.cwd : ws) : o.prefix) + "/bazel-bin";
  std::string dest = o.dest.empty() ? "/" : o.dest;
  *rc = 2;
  if (t == "buildworld" || t == "world") { out->push_back(bz(o, "build", {"//:world"})); return true; }
  if (t == "installworld") { *out = copy_tree(o, bindir + "/world", dest); return true; }
  if (t == "buildkernel") { out->push_back(Step{"bazel", {o.cwd, "query", "//sys:kernel"}, true}); out->push_back(bz(o, "build", {"//sys:kernel"})); return true; }
  if (t == "installkernel") {
    out->push_back(Step{"bazel", {o.cwd, "query", "//sys:kernel"}, true});
    for (auto& s : copy_tree(o, bindir + "/sys/kernel", join(dest, "boot/kernel"))) out->push_back(s);
    return true;
  }
  if (t == "obj" || t == "depend" || t == "cleandepend") { *msg = t + ": nothing to do under Bazel"; *rc = 0; return true; }
  if (t == "clean") { out->push_back(bz(o, "clean", {})); return true; }
  if (t == "cleandir" || t == "distclean") { out->push_back(bz(o, "clean", {"--expunge"})); return true; }
  if (t == "all" || t.empty()) { out->push_back(bz(o, "build", {":all"})); return true; }
  if (t == "check" || t == "test") { out->push_back(bz(o, "test", {":all"})); return true; }
  if (t == "package") { out->push_back(bz(o, "build", {":pkg"})); return true; }
  if (t == "install") {
    std::string rel = ws.empty() ? "" : o.cwd.substr(std::min(o.cwd.size(), ws.size()));
    while (!rel.empty() && rel[0] == '/') rel.erase(0, 1);
    if (ws.empty() || rel.empty()) { *msg = "install: run it in a component or port directory"; *rc = 1; return false; }
    if (exists(ws + "/bazel/ports.list")) {
      out->push_back(bz(o, "build", {":pkg"}));
      for (auto& s : copy_tree(o, bindir + "/" + rel + "/pkg.root", dest)) out->push_back(s);
    } else {
      std::string flat = rel;
      for (auto& ch : flat) if (ch == '/') ch = '_';
      out->push_back(bz(o, "build", {"//nix:" + flat}));
      for (auto& s : copy_tree(o, bindir + "/nix/" + flat + "/files", dest)) out->push_back(s);
    }
    return true;
  }
  *msg = t + ": no Bazel equivalent (see docs/make-pkg-shims.md); try 'bazel query' or 'bazel build'";
  return false;
}

int make_exit(int job) { return job == kJobFailed ? 2 : job; }   // make exits 2 when a recipe fails
}  // namespace

int main(int argc, char** argv) {
  Options o;
  o.cwd = cwd_now();
  std::string detach, attach_id;
  bool attach = false;
  std::vector<std::string> targets;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto say = [&](const std::string& m) { fprintf(stderr, "make: %s\n", m.c_str()); };
    if (a == "-C" || (a.rfind("-C", 0) == 0 && a.size() > 2)) {
      std::string d = a == "-C" ? (i + 1 < argc ? argv[++i] : "") : a.substr(2);
      if (d.empty() || chdir(d.c_str()) != 0) { say("cannot change to " + d); return 2; }
      o.cwd = cwd_now();
    } else if (a == "-j") { if (i + 1 >= argc) { say("-j needs a number"); return 2; } o.jobs = argv[++i]; }
    else if (a.rfind("-j", 0) == 0) o.jobs = a.substr(2);
    else if (a == "-k") o.keep = true;
    else if (a == "-n") o.dry = true;
    else if (a == "-s" || a == "-B" || a == "-i") continue;
    else if (a == "-V" || a == "-v" || a == "-f" || a.rfind("-V", 0) == 0 || a.rfind("-f", 0) == 0) { say(a + ": Makefiles are not read and make variables are not evaluated; use bazel directly"); return 2; }
    else if (a == "--detach-key" && i + 1 < argc) detach = argv[++i];
    else if (!a.empty() && a[0] == '-') { say(a + ": option not supported"); return 2; }
    else if (a.rfind("DESTDIR=", 0) == 0) { o.dest = a.substr(8); while (o.dest.size() > 1 && o.dest.back() == '/') o.dest.pop_back(); }
    else if (a.rfind("MAKEOBJDIRPREFIX=", 0) == 0) o.prefix = a.substr(17);
    else if (a.find('=') != std::string::npos) say(a.substr(0, a.find('=')) + ": variable ignored (only DESTDIR and MAKEOBJDIRPREFIX are mapped)");
    else if (targets.empty() && a == "attach") attach = true;
    else if (attach && attach_id.empty()) attach_id = a;
    else targets.push_back(a);
  }
  AttachOptions ao;
  if (!detach.empty() && !parse_detach_key(detach, &ao.detach_key)) { fprintf(stderr, "make: --detach-key wants ^X, ctrl-X, one character or none\n"); return 2; }
  FarmClient client(default_local_endpoint(), "", 30);

  if (attach) {
    if (attach_id.empty()) attach_id = last_job_id(client, "origin=make");
    if (attach_id.empty()) { fprintf(stderr, "make: no make job to attach to\n"); return 2; }
    return make_exit(attach_job(client, attach_id, ao, "make"));
  }

  if (targets.empty()) targets.push_back("all");   // no target is "all"; a target stops the run when it fails
  for (const auto& t : targets) {
    std::vector<Step> steps;
    std::string msg;
    int rc = 2;
    if (!plan(t, o, &steps, &msg, &rc)) { fprintf(stderr, "make: %s\n", msg.c_str()); return rc; }
    if (!msg.empty()) fprintf(stderr, "make: %s\n", msg.c_str());
    for (const auto& s : steps) {
      if (o.dry) {
        printf("%s", s.kind.c_str());
        // the dry-run line is the command: for bazel, drop the workspace argument
        for (size_t k = s.kind == "bazel" ? 1 : 0; k < s.args.size(); k++) printf(" %s", s.args[k].c_str());
        printf("\n");
        continue;
      }
      Json args = Json::array();
      for (const auto& a : s.args) args.push(a);
      Json spec = Json::object();
      spec["kind"] = s.kind; spec["args"] = args;
      Json labels = Json::object();
      labels["origin"] = "make"; labels["make"] = t; labels["cwd"] = o.cwd.substr(0, 250);
      spec["labels"] = labels;
      int jr = run_job(client, spec, "", ao, "make");
      if (jr != kJobOk) {
        if (s.query_kernel && jr == kJobFailed) { fprintf(stderr, "make: no kernel target (//sys:kernel) in this tree yet\n"); return 1; }
        return make_exit(jr);
      }
    }
  }
  return 0;
}
