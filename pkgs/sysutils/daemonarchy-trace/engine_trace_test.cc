// engine_trace_test: the engine's trace hook. A small plan of exec steps run through Runner writes the phase and step events, the diagnostics
// files once the target has its file systems, and the right exit status on success, failure and cancellation. The steps' commands are stubs.
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "apply.h"

namespace fs = std::filesystem;
using namespace dinst;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)
static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream b; b << f.rdbuf(); return b.str(); }
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }

static Step step(const std::string &id, const std::string &phase, const std::string &target = "") {
  Step s;
  s.id = id; s.title = "title of " + id + " with /secret/path"; s.phase = phase; s.stage = phase; s.argv = {"stub", id};
  if (!target.empty()) s.params.set("target", jstr(target));
  return s;
}

int main() {
  unsetenv("DAEMONARCHY_TRACE_FILE");
  char tmpl[] = "/tmp/engine_trace_test.XXXXXX";
  std::string dir = mkdtemp(tmpl), target = dir + "/target";
  fs::create_directories(target + "/var");
  Plan plan;
  plan.disk = "nda0";
  plan.summary.set("pool", jstr("zroot"));
  plan.steps = {step("preflight", "start"), step("pool", "disk"), step("unpack-set", "install", target), step("boot-entry", "loader", target), step("verify", "finish", target)};

  auto run = [&](const std::string &fail_id, bool resume) {
    Context c;
    c.dev_root = dir + "/dev";          // not /dev: the sampler is not started
    c.state_path = dir + "/state.json";
    c.exec = [&](const std::vector<std::string> &argv, const std::string *) { if (argv.size() > 1 && argv[1] == fail_id) throw StepError("stub failed"); };
    c.log = [](const std::string &) {};
    try { Runner(c).run(plan, resume); return 0; } catch (const InstallFailed &) { return 1; }
  };
  std::string trace = dir + "/state.json.trace.jsonl", diag = target + "/var/db/daemonarchy/install";

  CHECK(run("", false) == 0);
  std::string t = slurp(trace);
  CHECK(has(t, "\"event\":\"trace_start\"") && has(t, "\"event\":\"phase_begin\",\"phase\":\"install\",\"name\":\"install\""));
  CHECK(has(t, "\"op\":\"unpack-set\"") && has(t, "\"event\":\"op_end\"") && has(t, "\"event\":\"exit\",\"phase\":\"none\",\"status\":0"));
  CHECK(!has(t, "secret") && !has(t, "stub"));                    // titles and commands never enter the trace
  CHECK(slurp(diag + "/status") == "complete\n" && slurp(diag + "/exit-code") == "0\n" && slurp(diag + "/phase") == "finish\n");

  fs::remove_all(target + "/var/db");
  CHECK(run("boot-entry", false) == 1);
  t = slurp(trace);
  CHECK(has(t, "\"event\":\"exit\",\"phase\":\"none\",\"status\":1") && has(t, "\"op\":\"boot-entry\",\"status\":1"));
  CHECK(slurp(diag + "/status") == "failed\n" && slurp(diag + "/exit-code") == "1\n");
  CHECK(!has(t, "\"op\":\"verify\""));

  // a trace file named by the environment wins; nothing is traced without a journal or a variable
  std::string named = dir + "/named.jsonl";
  setenv("DAEMONARCHY_TRACE_FILE", named.c_str(), 1);
  CHECK(run("", false) == 0 && has(slurp(named), "\"event\":\"exit\""));
  unsetenv("DAEMONARCHY_TRACE_FILE");
  {
    Context c;
    c.dev_root = dir + "/dev";
    c.exec = [](const std::vector<std::string> &, const std::string *) {};
    c.log = [](const std::string &) {};
    Runner(c).run(plan, false);
    CHECK(!fs::exists("state.json.trace.jsonl"));
  }

  fs::remove_all(dir);
  if (failures) { fprintf(stderr, "%d checks failed\n", failures); return 1; }
  puts("engine_trace_test: ok");
  return 0;
}
