// SPDX-License-Identifier: BSD-2-Clause
// The make shim: targets read statically from the Makefile, run as farmd jobs, streamed; Ctrl-C, detach and `make attach`.
#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstring>
#include <fstream>

#include "api.hpp"
#include "testutil.hpp"

using namespace tu;

namespace {
const char* kMake = "system/farmd-cpp/make";

struct Node {
  TmpDir td;
  UtilVar util;
  std::unique_ptr<Farm> farm;
  std::unique_ptr<Auth> auth;
  std::unique_ptr<HttpServer> srv;
  std::string url;
  Node() {
    // the shipped kinds (bazel, cp, mkdir with their real argument patterns); only the bazel program is replaced by a stand-in that
    // echoes its arguments, fails when they hold --expunge and waits to be cancelled when they hold --jobs=99
    Json o = Json::object(); o["node"] = "alpha"; o["max_running"] = 2; o["kinds_dir"] = "system/farmd-cpp/etc/kinds.d";
    o["kinds"] = Json::object();
    Config cfg = make_cfg(td.path + "/state", o);
    cfg.kinds["bazel"].argv = {"/bin/sh", "-c", "echo \"$@\"; case \"$*\" in *--expunge*) exit 1;; *--jobs=99*) sleep 60;; esac", "fake"};
    farm.reset(new Farm(cfg, util.fn()));
    auth.reset(new Auth("", ""));
    farm->set_auth_open(true);
    srv.reset(new HttpServer([this](const Request& rq) { return handle_request(*farm, *auth, rq); }));
    std::string err;
    if (!srv->listen_tcp("127.0.0.1:0", &err)) throw std::runtime_error(err);
    url = "http://127.0.0.1:" + std::to_string(srv->port());
    srv->start();
    farm->start_loop();
  }
  ~Node() { srv->stop(); farm->shutdown(); }
  std::string last_id() { Json l = farm->list(Client{}, "", "", 50); std::string b; for (const auto& t : l.get("tasks").arr()) if (t.get("id").str() > b) b = t.get("id").str(); return b; }
  size_t count() { return farm->list(Client{}, "", "", 50).get("tasks").arr().size(); }
};

int run(const std::string& cmd, std::string* out = nullptr) {
  FILE* p = popen((cmd + " 2>&1").c_str(), "r");
  std::string o;
  char buf[2048];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, p)) > 0) o.append(buf, n);
  int st = pclose(p);
  if (out) *out = o;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

// A farmctl child with stdout (and stderr) on a pipe; stdin on a pty when asked.
struct Child {
  pid_t pid = -1;
  int out = -1, master = -1;
  std::string seen;
  bool read_until(const std::string& needle, double secs = 15) {
    return wait_for([&] {
      char b[1024];
      ssize_t n;
      while ((n = read(out, b, sizeof b)) > 0) seen.append(b, static_cast<size_t>(n));
      return seen.find(needle) != std::string::npos;
    }, secs);
  }
  int finish() {
    int st = 0;
    waitpid(pid, &st, 0);
    char b[1024];
    ssize_t n;
    while ((n = read(out, b, sizeof b)) > 0) seen.append(b, static_cast<size_t>(n));
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
  }
};

Child spawn(const std::vector<std::string>& args, bool pty, const std::string& cwd, const std::string& endpoint) {
  Child c;
  int p[2];
  if (pipe(p) != 0) throw std::runtime_error("pipe");
  if (pty) {
    c.master = posix_openpt(O_RDWR | O_NOCTTY);
    grantpt(c.master); unlockpt(c.master);
  }
  std::string slave = pty ? ptsname(c.master) : "";
  std::string mk = std::string(getenv("PWD") ? getenv("PWD") : ".") + "/" + kMake;   // absolute: the child changes directory
  c.pid = fork();
  if (c.pid == 0) {
    setsid();
    setenv("FARMD_ENDPOINT", endpoint.c_str(), 1);
    if (chdir(cwd.c_str()) != 0) _exit(126);
    if (pty) {
      int s = open(slave.c_str(), O_RDWR);
      ioctl(s, TIOCSCTTY, 0);
      dup2(s, 0);
    }
    dup2(p[1], 1); dup2(p[1], 2);
    close(p[0]);
    std::vector<char*> av;
    av.push_back(const_cast<char*>(mk.c_str()));
    for (const auto& a : args) av.push_back(const_cast<char*>(a.c_str()));
    av.push_back(nullptr);
    execv(mk.c_str(), av.data());
    _exit(127);
  }
  close(p[1]);
  c.out = p[0];
  fcntl(c.out, F_SETFL, O_NONBLOCK);
  return c;
}

// A workspace (MODULE.bazel) with a component directory pkgs/gzip below it.
struct Tree {
  TmpDir td;
  std::string ws, pkg;
  Tree() {
    ws = td.path + "/ws"; pkg = ws + "/pkgs";
    mkdir(ws.c_str(), 0755); mkdir(pkg.c_str(), 0755); mkdir((pkg + "/gzip").c_str(), 0755);
    pkg += "/gzip";
    { std::ofstream(ws + "/MODULE.bazel") << "module(name = \"t\")\n"; }
  }
  std::string cmd(const Node& n, const std::string& args, const std::string& dir = "") const {
    return "cd " + (dir.empty() ? pkg : dir) + " && env FARMD_ENDPOINT=" + n.url + " " + std::string(std::getenv("PWD") ? std::getenv("PWD") : ".") + "/" + kMake + " " + args;
  }
};
}  // namespace

TEST(targets_map_to_one_bazel_job_each_streamed) {
  Node n;
  Tree t;
  std::string out;
  CHECK_EQ(run(t.cmd(n, ""), &out), 0);                                   // no target: all
  CHECK(out.find(t.pkg + " build :all") != std::string::npos);            // the directory first (the kind's workspace), then bazel's own arguments
  CHECK(out.find("succeeded") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "check"), &out), 0);
  CHECK(out.find(t.pkg + " test :all") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "package -j4 -k"), &out), 0);
  CHECK(out.find(t.pkg + " build --jobs=4 --keep_going :pkg") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "-j 8 MAKEOBJDIRPREFIX=/tmp/o all"), &out), 0);
  CHECK(out.find("build --jobs=8 --symlink_prefix=/tmp/o/bazel- :all") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "clean"), &out), 0);
  CHECK(out.find(t.pkg + " clean") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "obj depend"), &out), 0);
  CHECK(out.find("obj: nothing to do under Bazel") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "-C " + t.ws + " test"), &out), 0);               // -C
  CHECK(out.find(t.ws + " test :all") != std::string::npos);
  // several targets run in order
  CHECK_EQ(run(t.cmd(n, "all check"), &out), 0);
  CHECK(out.find("build :all") < out.find("test :all"));
  // each job is labelled so a later `make attach` can find it
  Json l = n.farm->list(Client{}, "", "origin:make", 100);
  CHECK(l.get("tasks").arr().size() >= 8);
}

TEST(a_failing_job_stops_the_run_with_make_s_exit_status_2) {
  Node n;
  Tree t;
  std::string out;
  CHECK_EQ(run(t.cmd(n, "cleandir check"), &out), 2);                     // the fake bazel fails on --expunge
  CHECK(out.find("failed") != std::string::npos);
  CHECK(out.find("test :all") == std::string::npos);                      // check never ran
  CHECK_EQ(n.count(), size_t(1));
}

TEST(install_copies_the_built_tree_with_the_cp_and_mkdir_kinds) {
  Node n;
  Tree t;
  std::string out, dest = t.td.path + "/dest";
  // a src component: bazel build //nix:pkgs_gzip, then cp -R bazel-bin/nix/pkgs_gzip/files/. DESTDIR/
  std::string files = t.ws + "/bazel-bin/nix/pkgs_gzip/files";
  CHECK_EQ(run("mkdir -p " + files + "/usr/bin && echo hi > " + files + "/usr/bin/gzip", &out), 0);
  CHECK_EQ(run(t.cmd(n, "install DESTDIR=" + dest), &out), 0);
  CHECK(out.find("build //nix:pkgs_gzip") != std::string::npos);
  CHECK_EQ(run("cat " + dest + "/usr/bin/gzip", &out), 0);
  CHECK_EQ(out, std::string("hi\n"));
  // installworld copies bazel-bin/world
  CHECK_EQ(run("mkdir -p " + t.ws + "/bazel-bin/world/usr && echo w > " + t.ws + "/bazel-bin/world/usr/w", &out), 0);
  CHECK_EQ(run(t.cmd(n, "installworld DESTDIR=" + t.td.path + "/wd", t.ws), &out), 0);
  CHECK_EQ(run("cat " + t.td.path + "/wd/usr/w", &out), 0);
  CHECK_EQ(out, std::string("w\n"));
  // a port directory (the workspace has bazel/ports.list) builds :pkg and copies pkg.root
  CHECK_EQ(run("mkdir -p " + t.ws + "/bazel && touch " + t.ws + "/bazel/ports.list && mkdir -p " + t.ws + "/bazel-bin/pkgs/gzip/pkg.root/p && echo q > " + t.ws + "/bazel-bin/pkgs/gzip/pkg.root/p/q", &out), 0);
  CHECK_EQ(run(t.cmd(n, "install DESTDIR=" + t.td.path + "/pd"), &out), 0);
  CHECK(out.find("build :pkg") != std::string::npos);
  CHECK_EQ(run("cat " + t.td.path + "/pd/p/q", &out), 0);
  // install outside a component, and an option-looking DESTDIR cannot slip an option into cp
  CHECK_EQ(run(t.cmd(n, "install", t.ws), &out), 1);
  CHECK(out.find("run it in a component or port directory") != std::string::npos);
  CHECK(run(t.cmd(n, "install DESTDIR=-r"), &out) != 0);
}

TEST(dry_run_prints_the_commands_and_unknown_things_are_make_errors) {
  Node n;
  Tree t;
  std::string out;
  CHECK_EQ(run(t.cmd(n, "-n check buildworld installworld DESTDIR=/d"), &out), 0);
  CHECK_EQ(out, std::string("bazel test :all\nfarmctl build world\nmkdir -p /d\ncp -R " + t.ws + "/bazel-bin/world/. /d/\n"));
  CHECK_EQ(n.count(), size_t(0));                                         // nothing submitted
  CHECK_EQ(run(t.cmd(n, "-n buildkernel"), &out), 0);
  CHECK_EQ(out, std::string("bazel query //sys:kernel\nbazel build //sys:kernel\n"));
  CHECK_EQ(run(t.cmd(n, "buildenv"), &out), 2);
  CHECK(out.find("buildenv: no Bazel equivalent") != std::string::npos);
  for (const char* bad : {"-V FOO", "-f Makefile", "--frobnicate"}) CHECK_EQ(run(t.cmd(n, bad), &out), 2);
  CHECK_EQ(run(t.cmd(n, "FOO=1 -n all"), &out), 0);
  CHECK(out.find("FOO: variable ignored") != std::string::npos);
  CHECK_EQ(n.count(), size_t(0));
}

// The table of docs/make-pkg-shims.md, ported from tests/make-pkg-shims.sh: each command line is exactly one Bazel (or copy) operation.
TEST(the_documented_table_maps_each_command_to_exactly_one_operation) {
  Node n;
  TmpDir td;
  std::string src = td.path + "/src", ports = td.path + "/ports", out;
  CHECK_EQ(run("mkdir -p " + src + "/bin/ls " + ports + "/bazel " + ports + "/devel/libffi && touch " + src + "/MODULE.bazel " + ports + "/MODULE.bazel " + ports + "/bazel/ports.list", &out), 0);
  auto in = [&](const std::string& dir, const std::string& args) { Tree t0; return "cd " + dir + " && env FARMD_ENDPOINT=" + n.url + " " + std::string(std::getenv("PWD")) + "/" + kMake + " " + args; };
  auto dry = [&](const std::string& dir, const std::string& args) { std::string o; int rc = run(in(dir, "-n " + args), &o); return std::make_pair(rc, o); };
  auto is = [&](const std::string& dir, const std::string& args, const std::string& want) { auto r = dry(dir, args); CHECK_EQ(r.first, 0); if (r.second != want) fprintf(stderr, "make %s\n got:  %s want: %s", args.c_str(), r.second.c_str(), want.c_str()); CHECK_EQ(r.second, want); };
  is(src, "buildworld", "farmctl build world\n");
  is(src, "world", "farmctl build world\n");
  is(src, "-j8 buildworld", "farmctl build world\n");                        // the farm sizes its own jobs
  is(src, "-j 4 -k buildworld", "farmctl build world\n");                    // keep-going is always on
  is(src, "buildworld MAKEOBJDIRPREFIX=/obj", "farmctl build world\n");
  is(ports, "build-all", "farmctl build ports\n");                          // the poudriere-style build of every port
  is(ports, "-C devel/libffi all", "bazel build :all\n");                  // below the top, all is the one port
  CHECK_EQ(dry(src + "/bin/ls", "build-all").first, 2);                    // not a place to build every port
  is(src, "installworld DESTDIR=/root", "mkdir -p /root\ncp -R " + src + "/bazel-bin/world/. /root/\n");
  is(src, "installworld DESTDIR=/root MAKEOBJDIRPREFIX=/obj", "mkdir -p /root\ncp -R /obj/bazel-bin/world/. /root/\n");
  is(src, "installkernel DESTDIR=/k", "bazel query //sys:kernel\nmkdir -p /k/boot/kernel\ncp -R " + src + "/bazel-bin/sys/kernel/. /k/boot/kernel/\n");
  is(src, "clean", "bazel clean\n");
  is(src, "cleandir", "bazel clean --expunge\n");
  is(src, "distclean", "bazel clean --expunge\n");
  is(src, "obj depend cleandepend", "make: obj: nothing to do under Bazel\nmake: depend: nothing to do under Bazel\nmake: cleandepend: nothing to do under Bazel\n");   // said on stderr
  is(src + "/bin/ls", "", "bazel build :all\n");
  is(src + "/bin/ls", "all", "bazel build :all\n");
  is(src + "/bin/ls", "all clean", "bazel build :all\nbazel clean\n");
  is(src + "/bin/ls", "check", "bazel test :all\n");
  is(src + "/bin/ls", "test", "bazel test :all\n");
  is(src + "/bin/ls", "install DESTDIR=/lsroot", "bazel build //nix:bin_ls\nmkdir -p /lsroot\ncp -R " + src + "/bazel-bin/nix/bin_ls/files/. /lsroot/\n");
  is(src, "-C bin/ls all", "bazel build :all\n");                          // -C, relative
  is(src, "-C " + src + "/bin/ls", "bazel build :all\n");                 // -C, absolute
  is(ports + "/devel/libffi", "package", "bazel build :pkg\n");
  is(ports + "/devel/libffi", "install DESTDIR=/proot", "bazel build :pkg\nmkdir -p /proot\ncp -R " + ports + "/bazel-bin/devel/libffi/pkg.root/. /proot/\n");
  // refused: install outside a component, unknown targets and options, -V and -f; an unmapped variable is said and ignored
  CHECK_EQ(dry(src, "install").first, 1);
  for (const char* bad : {"frobnicate", "-V CFLAGS", "-f Makefile.other all", "--bogus"}) CHECK_EQ(dry(src, bad).first, 2);
  auto v = dry(src, "buildworld CC=cc");
  CHECK_EQ(v.first, 0);
  CHECK(v.second.find("CC: variable ignored") != std::string::npos);
  CHECK_EQ(n.count(), size_t(0));                                           // a dry run submits nothing
}

TEST(a_missing_kernel_target_is_reported_and_exits_1) {
  Node n;
  Tree t;
  std::string out;
  // the stand-in bazel exits 1 for --expunge only, so make the query fail by pointing the kind at false
  n.farm.reset();
  n.farm.reset(new Farm([&] { Json o = Json::object(); o["node"] = "alpha"; o["kinds_dir"] = "system/farmd-cpp/etc/kinds.d"; o["kinds"] = Json::object();
                              Config c = make_cfg(n.td.path + "/state2", o); c.kinds["bazel"].argv = {"/bin/sh", "-c", "exit 1", "fake"}; return c; }(), n.util.fn()));
  n.srv->stop();
  n.srv.reset(new HttpServer([&](const Request& rq) { return handle_request(*n.farm, *n.auth, rq); }));
  std::string err;
  CHECK(n.srv->listen_tcp("127.0.0.1:0", &err));
  n.url = "http://127.0.0.1:" + std::to_string(n.srv->port());
  n.srv->start();
  n.farm->set_auth_open(true);
  n.farm->start_loop();
  CHECK_EQ(run(t.cmd(n, "buildkernel"), &out), 1);
  CHECK(out.find("no kernel target (//sys:kernel) in this tree yet") != std::string::npos);
}

TEST(interrupt_cancels_the_job_waits_for_farmd_and_exits_130) {
  Node n;
  Tree t;
  Child c = spawn({"-j99", "all"}, false, t.pkg, n.url);
  CHECK(c.read_until("--jobs=99"));
  kill(c.pid, SIGINT);
  CHECK_EQ(c.finish(), 130);
  CHECK_EQ(n.farm->get(Client{}, n.last_id()).get("state").str(), std::string("cancelled"));
  CHECK(c.seen.find("cancelling") != std::string::npos);
}

TEST(detach_key_leaves_the_job_and_make_attach_rejoins_it_with_or_without_an_id) {
  Node n;
  Tree t;
  Child c = spawn({"-j99", "all"}, true, t.pkg, n.url);
  CHECK(c.read_until("--jobs=99"));
  CHECK_EQ(write(c.master, "\x1d", 1), 1);
  CHECK_EQ(c.finish(), 7);
  std::string id = n.last_id();
  CHECK_EQ(n.farm->get(Client{}, id).get("state").str(), std::string("running"));
  CHECK(c.seen.find("make attach " + id) != std::string::npos);
  close(c.master); close(c.out);
  Child d = spawn({"attach"}, false, t.pkg, n.url);                       // no id: the newest make job
  CHECK(d.read_until("--jobs=99"));                                        // the log is replayed from the start
  kill(d.pid, SIGINT);
  CHECK_EQ(d.finish(), 130);
  CHECK_EQ(n.farm->get(Client{}, id).get("state").str(), std::string("cancelled"));
  std::string out;
  CHECK_EQ(run(t.cmd(n, "attach " + id), &out), 2);                       // a finished job replays its log; a cancelled one is a failure to make
  CHECK(out.find("--jobs=99") != std::string::npos && out.find("cancelled") != std::string::npos);
  CHECK_EQ(run(t.cmd(n, "attach nosuchid"), &out), 5);
}

TEST(monorepo_views_kernel_target_upstream_build_and_bazelrc_staging_all_resolve_through_one_shim) {
  Node n;
  TmpDir td;
  std::string mono = td.path + "/mono", src = td.path + "/usr_src", ports = td.path + "/usr_ports", out;
  CHECK_EQ(run("mkdir -p " + mono + "/pkgs/core/ls " + mono + "/pkgs/ftp/curl " + mono + "/pkgs/kernel/core " +
               mono + "/build/nix/world " + src + "/bin/ls " + ports + "/ftp/curl", &out), 0);
  { std::ofstream(mono + "/MODULE.bazel") << "module(name = \"daemonarchy\")\n"; }
  { std::ofstream(mono + "/.bazelrc") << "common --symlink_prefix=/\n"; }
  { std::ofstream(mono + "/pkgs/kernel/core/BUILD.bazel") << "# kernel\n"; }
  { std::ofstream(mono + "/build/nix/world/BUILD.bazel") << "# world nix\n"; }
  { std::ofstream(mono + "/build/nix/world/comp_bin.bzl") << "COMPONENTS = [{\"dir\": \"bin/ls\", \"files\": {\"//pkgs/core/ls:ls\": \"bin:555\"}}]\n"; }
  { std::ofstream(mono + "/pkgs/core/ls/BUILD.bazel") << "freebsd_prog(name = \"ls\")\n"; }
  { std::ofstream(mono + "/pkgs/ftp/curl/BUILD.bazel") << "upstream_build(\n    name = \"curl\",\n)\n"; }
  { std::ofstream(src + "/.daemonarchy-view") << "format=daemonarchy-view/1\nkind=src\nmonorepo=" << mono << "\nbin/ls\tpkgs/core/ls\n"; }
  { std::ofstream(ports + "/.daemonarchy-view") << "format=daemonarchy-view/1\nkind=ports\nmonorepo=" << mono << "\nftp/curl\tpkgs/ftp/curl\n"; }

  auto dry = [&](const std::string& dir, const std::string& args) {
    std::string o;
    std::string c = "cd " + dir + " && env DAEMONARCHY_BAZEL_CONFIG='' FARMD_ENDPOINT=" + n.url + " " +
                    std::string(std::getenv("PWD") ? std::getenv("PWD") : ".") + "/" + kMake + " -n " + args;
    int rc = run(c, &o);
    return std::make_pair(rc, o);
  };

  // 1. /usr/src root -> //:world and real monorepo kernel //pkgs/kernel/core:kernel with _build/bazel- staging
  auto w = dry(src, "buildworld");
  CHECK_EQ(w.first, 0);
  CHECK_EQ(w.second, "farmctl build world\n");

  auto k = dry(src, "buildkernel");
  CHECK_EQ(k.first, 0);
  CHECK_EQ(k.second, "bazel query //pkgs/kernel/core:kernel\nbazel build --symlink_prefix=" + mono + "/_build/bazel- //pkgs/kernel/core:kernel\n");

  auto ik = dry(src, "installkernel DESTDIR=/mnt");
  CHECK_EQ(ik.first, 0);
  CHECK_EQ(ik.second, "bazel query //pkgs/kernel/core:kernel\nmkdir -p /mnt/boot/kernel\ncp -R " + mono + "/_build/bazel-bin/pkgs/kernel/core/kernel/. /mnt/boot/kernel/\n");

  // 1b. the top of /usr/ports builds every port on the farm: build-all, or all
  CHECK_EQ(dry(ports, "build-all").second, "farmctl build ports\n");
  CHECK_EQ(dry(ports, "all").second, "farmctl build ports\n");

  // 2. /usr/src/bin/ls -> //build/nix/world:bin_ls
  auto ls_inst = dry(src + "/bin/ls", "install DESTDIR=/mnt");
  CHECK_EQ(ls_inst.first, 0);
  CHECK_EQ(ls_inst.second, "bazel build --symlink_prefix=" + mono + "/_build/bazel- //build/nix/world:bin_ls\nmkdir -p /mnt\ncp -R " +
                           mono + "/_build/bazel-bin/build/nix/world/bin_ls/files/. /mnt/\n");

  // 3. /usr/src/bin intermediate category directory -> builds all mapped child packages
  CHECK_EQ(run("mkdir -p " + src + "/bin", &out), 0);
  auto cat_build = dry(src + "/bin", "build");
  CHECK_EQ(cat_build.first, 0);
  CHECK_EQ(cat_build.second, "bazel build --symlink_prefix=" + mono + "/_build/bazel- //pkgs/core/ls:all\n");

  // 4. /usr/ports/ftp/curl upstream_build -> :curl and curl.stage
  auto curl_inst = dry(ports + "/ftp/curl", "reinstall DESTDIR=/mnt");
  CHECK_EQ(curl_inst.first, 0);
  CHECK_EQ(curl_inst.second, "bazel build --symlink_prefix=" + mono + "/_build/bazel- :curl\nmkdir -p /mnt\ncp -R " +
                             mono + "/_build/bazel-bin/pkgs/ftp/curl/curl.stage/. /mnt/\n");

  // 5. make -C /usr/ports search key=curl
  auto srch = dry(ports, "search key=curl");
  CHECK_EQ(srch.first, 0);
  CHECK(srch.second.find("ftp/curl") != std::string::npos && srch.second.find("//pkgs/ftp/curl") != std::string::npos);
}

TEST_MAIN()
