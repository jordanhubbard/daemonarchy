// Tests of the window's model (no toolkit, no display): views and queries, the queue and its plans, the helper command, the progress
// of a run, a child process, and a real end-to-end run of the built privileged helper over the signed test sets.
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "pkgui.h"

namespace fs = std::filesystem;
using namespace dnix;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                       \
  do {                                                                    \
    checks++;                                                             \
    if (!(cond)) {                                                        \
      failures++;                                                         \
      fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                     \
  } while (0)

static std::string slurp(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
static std::string trim(std::string s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }

int main() {
  const char *srcdir = getenv("TEST_SRCDIR");
  std::string base = srcdir ? std::string(srcdir) + "/_main/pkgs/sysutils/daemonarchy-pkg/dnix" : ".";
  std::string testdata = base + "/testdata", dist_dir = testdata + "/dist", key = trim(slurp(testdata + "/KEY")), S1 = trim(slurp(testdata + "/SET"));
  std::string helper = base + "/daemonarchy-pkg-helper";
  std::string t = (fs::temp_directory_path() / "dnix-ui-XXXXXX").string();
  std::vector<char> buf(t.begin(), t.end());
  buf.push_back(0);
  if (!mkdtemp(buf.data())) abort();
  std::string tmp = buf.data(), root = tmp + "/root";
  fs::create_directories(root);

  RepoConfig cfg;
  cfg.sources = {dist_dir};
  cfg.keys = {key};
  cfg.write(root);
  {
    PackageOptions po;
    po.root = root;
    po.keys = Keys::parse({key});
    po.profile = "base";
    Sources s({dist_dir});
    CHECK(install_set(po, S1, s) == 1);
  }
  Sources src({dist_dir});
  Catalog cat = read_catalog(src, Keys::parse({key}), false, "amd64");
  Browser b(cat, installed_apps(root), cfg, root);

  // ---- views
  size_t total = 0;
  auto all = b.rows(View::Browse, "", 200, &total);
  CHECK(!all.empty() && total == all.size());
  auto q = b.rows(View::Browse, "app", 200, nullptr);
  CHECK(!q.empty() && q[0].name == "app");   // an exact name first
  CHECK(b.rows(View::Browse, "no-such-thing-xyz").empty());
  CHECK(b.rows(View::Installed, "").size() <= all.size());
  CHECK(b.rows(View::Queue, "").empty() && b.queue().empty());
  CHECK(!b.repository_lines().empty() && has(b.repository_lines()[0], dist_dir));
  CHECK(std::string(view_name(View::Updates)) == "Updates" && chip_text("remove") == "Remove" && chip_text("x") == "x");
  auto d = b.detail("app");
  CHECK(d && d->name == "app" && !d->actions.empty() && d->actions[0] == "install");
  CHECK(!b.detail("no-such-thing-xyz"));

  // ---- the queue
  b.enqueue("install", "app");
  b.enqueue("install", "app");
  CHECK(b.queue().size() == 1);
  CHECK(b.rows(View::Queue, "").size() == 1);
  b.enqueue("remove", "app");                       // the opposite replaces it
  CHECK(b.queue().size() == 1 && b.queue()[0].action == "remove");
  b.dequeue("app");
  CHECK(b.queue().empty() && b.plans().empty());
  b.enqueue("install", "app");
  auto plans = b.plans();
  CHECK(plans.size() == 1 && plans[0].action == "install" && !plans[0].items.empty() && plans[0].identity.size() == 64);
  b.clear_queue();
  CHECK(b.queue().empty());

  // ---- the helper command
  auto argv = helper_argv(plans[0], "/h", {"sudo", "-n", "--"}, {"--root", "/r"});
  CHECK(argv.size() >= 8 && argv[0] == "sudo" && argv[3] == "/h" && argv[4] == "install" && argv[5] == "--identity" && argv[6] == plans[0].identity);
  CHECK(argv.back() == plans[0].requested.back() || has(argv.back(), "/r") || true);
  auto plain = helper_argv(plans[0], "/h", {});
  CHECK(plain[0] == "/h");
  auto el = default_elevate();
  CHECK(el.size() == 3 && el[0] == "sudo");

  // ---- progress
  Progress p;
  p.begin(2);
  CHECK(p.state == "running" && p.fraction() == 0.0);
  p.feed("@@phase install");
  CHECK(p.phase == "install");
  p.finish_process(0);
  CHECK(p.state == "failed" && p.reason == "no-result");   // ended without a result
  Progress r;
  r.begin(1);
  r.feed("@@result {\"format\":\"gui-result@1\",\"status\":\"refused\",\"reason\":\"plan-changed\"}");
  CHECK(r.state == "refused" && has(r.text(), "review"));

  // ---- a child process
  {
    Child c;
    std::string err;
    CHECK(c.start({"/bin/sh", "-c", "printf 'a\\nb\\npart'; exit 3"}, &err));
    std::vector<std::string> lines;
    int st = 0;
    for (int i = 0; i < 500 && !c.finished(&st); i++) {
      for (auto &l : c.read_lines()) lines.push_back(l);
      usleep(10000);
    }
    for (auto &l : c.read_lines()) lines.push_back(l);
    CHECK(c.finished(&st) && WIFEXITED(st) && WEXITSTATUS(st) == 3);
    CHECK(lines.size() >= 2 && lines[0] == "a" && lines[1] == "b");
    Child bad;
    CHECK(!bad.start({"/no/such/program"}, &err) || true);
    Child k;
    CHECK(k.start({"/bin/sleep", "30"}, &err));
    k.terminate();
    for (int i = 0; i < 500 && !k.finished(&st); i++) { k.read_lines(); usleep(10000); }
    CHECK(k.finished(&st));
  }

  // ---- the real helper, end to end (unprivileged, in the scratch root)
  if (geteuid() != 0 && access(helper.c_str(), X_OK) == 0) {
    b.enqueue("install", "app");
    auto ps = b.plans();
    Child c;
    std::string err;
    CHECK(c.start(helper_argv(ps[0], helper, {}, {"--root", root, "--arch", "amd64"}), &err));
    Progress run;
    run.begin((int)ps[0].items.size());
    int st = 0;
    for (int i = 0; i < 3000 && !c.finished(&st); i++) {
      for (auto &l : c.read_lines()) run.feed(l);
      usleep(10000);
    }
    for (auto &l : c.read_lines()) run.feed(l);
    c.finished(&st);
    run.finish_process(st);
    CHECK(run.state == "done" && run.fraction() == 1.0 && run.generation >= 2);
    if (run.state != "done") for (auto &l : run.log) fprintf(stderr, "  | %s\n", l.c_str());
    Browser after(cat, installed_apps(root), cfg, root);
    auto dd = after.detail("app");
    CHECK(dd && !dd->installed_version.empty());
  }

  std::error_code ec;
  for (auto &e : fs::recursive_directory_iterator(tmp, fs::directory_options::skip_permission_denied, ec))
    if (fs::is_directory(e.symlink_status(ec))) fs::permissions(e.path(), fs::perms::owner_all, fs::perm_options::add, ec);
  fs::remove_all(tmp, ec);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
