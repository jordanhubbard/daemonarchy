// SPDX-License-Identifier: BSD-2-Clause
#include "fleet_fetch.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "release_build.hpp"

namespace farmd::fetch {

bool label_ok(const std::string& l) {
  return l.size() > 3 && l.size() < 400 && l.rfind("//", 0) == 0 && l.find("..") == std::string::npos &&
         l.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./+:@=,~-") == std::string::npos;
}

std::string fetch_script(const drv::FarmConfig& c, const drv::Profile& p, const drv::Worker& w, const std::string& c12, const std::string& abi, const std::vector<std::string>& labels) {
  const std::string cache = !w.cache_url.empty() ? w.cache_url : c.cache_url;
  const auto d = drv::dirs(c, w, c12);
  std::string flags = "--config=" + p.config + "-" + abi + " --curses=no --color=no";
  if (!cache.empty()) flags += " --remote_cache=" + cache + " --remote_upload_local_results";
  for (const auto& f : w.bazel_flags) if (!f.empty()) flags += " " + f;
  const std::string bazel = "bazel --host_jvm_args=-Dfile.encoding=UTF-8 --host_jvm_args=-Dsun.jnu.encoding=UTF-8 --output_user_root=" + d.second + "/fetch-" + abi;
  std::string q, set;   // label_ok: no quote can be in one
  for (const auto& l : labels) { q += (q.empty() ? "'" : " '") + l + "'"; set += (set.empty() ? "" : " ") + l; }
  set = labels.size() == 1 ? q : "'set(" + set + ")'";
  return "exec 3>&1 1>&2; export PATH=$HOME/bz/bin:$PATH LANG=C.UTF-8 LC_ALL=C.UTF-8; cd " + d.first + " || exit 66; " +
         bazel + " build " + flags + " --remote_download_toplevel " + q + " && "
         "er=$(" + bazel + " info " + flags + " execution_root) && "
         "files=$(" + bazel + " cquery " + flags + " --output=files " + set + ") && [ -n \"$files\" ] && "
         "printf '%s\\n' \"$files\" | tar -czf - -C \"$er\" -T - >&3; rc=$?; " + bazel + " shutdown >/dev/null 2>&1; exit $rc";
}

namespace {

// argv with its standard output in `path`: the exit status.
int run_to_file(const std::vector<std::string>& argv, const std::string& path) {
  const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (fd < 0) { perror("farmctl: fetch: cannot write the archive"); return 1; }
  std::vector<char*> a;
  for (const auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
  a.push_back(nullptr);
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(fd, 1);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(fd);
  int st = 0;
  if (pid < 0 || waitpid(pid, &st, 0) != pid) return 1;
  return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

}  // namespace

int command(const std::vector<std::string>& args) {
  std::string config, ref = "HEAD", abi = "amd64", worker, out, repo = ".";
  std::vector<std::string> labels;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string& a = args[i];
    auto val = [&](std::string* v) { if (i + 1 >= args.size()) return false; *v = args[++i]; return true; };
    bool ok = true;
    if (a == "--config") ok = val(&config);
    else if (a == "--commit") ok = val(&ref);
    else if (a == "--abi") ok = val(&abi);
    else if (a == "--worker") ok = val(&worker);
    else if (a == "--repo") ok = val(&repo);
    else if (a == "-o") ok = val(&out);
    else if (a.rfind("//", 0) == 0) labels.push_back(a);
    else ok = false;
    if (!ok) { fprintf(stderr, "farmctl: fetch: bad argument %s\n", a.c_str()); return 2; }
  }
  if (labels.empty() || out.empty() || (abi != "amd64" && abi != "aarch64")) {
    fprintf(stderr, "usage: farmctl fetch [--config FARM.json] [--commit REF] [--abi amd64|aarch64] [--worker NAME] [--repo DIR] -o FILE.tar.gz //label...\n"
                    "  the built files of the components, from a worker that has the commit's tree (farmctl build --farm //label sends it)\n");
    return 2;
  }
  for (const auto& l : labels) if (!label_ok(l)) { fprintf(stderr, "farmctl: fetch: not a label: %s\n", l.c_str()); return 2; }
  const std::string what = labels[0] + (labels.size() > 1 ? " +" + std::to_string(labels.size() - 1) : "");
  auto env = drv::make_real_env(repo);
  std::string err, source, commit;
  drv::Profile prof;
  drv::FarmConfig cfg;
  if (!drv::load_profile(env->repo, &prof, &err)) { fprintf(stderr, "farmctl: fetch: %s\n", err.c_str()); return 1; }
  const std::string path = drv::release::find_farm_config(config, env->repo, &source);
  if (path.empty() || !drv::load_config(path, &cfg, &err)) { fprintf(stderr, "farmctl: fetch: no farm config%s%s\n", err.empty() ? "" : ": ", err.c_str()); return 1; }
  try { commit = drv::resolve_commit(*env, ref); } catch (const std::exception& e) { fprintf(stderr, "farmctl: fetch: %s\n", e.what()); return 1; }
  const std::string c12 = commit.substr(0, 12);
  for (const auto& w : cfg.workers) {
    if (w.abi != abi || (!worker.empty() && w.name != worker)) continue;
    const std::string tree = drv::dirs(cfg, w, c12).first;
    if (env->rsh(w, "test -f " + tree + "/.synced", nullptr, 45).rc != 0) continue;
    const std::string script = fetch_script(cfg, prof, w, c12, abi, labels);
    std::vector<std::string> argv = w.ssh;
    if (argv.empty()) argv = {"sh", "-c"};
    argv.push_back(script);
    fprintf(stderr, "farmctl: fetch: %s (%s) from %s\n", what.c_str(), abi.c_str(), w.name.c_str());
    const std::string part = out + ".part";
    const int rc = run_to_file(argv, part);
    struct stat st;
    if (rc != 0 || stat(part.c_str(), &st) != 0 || st.st_size == 0) {
      unlink(part.c_str());
      fprintf(stderr, "farmctl: fetch: failed on %s (exit %d)\n", w.name.c_str(), rc);
      return rc ? rc : 1;
    }
    if (rename(part.c_str(), out.c_str()) != 0) { perror("farmctl: fetch: rename"); return 1; }
    fprintf(stderr, "farmctl: fetch: %lld bytes in %s\n", static_cast<long long>(st.st_size), out.c_str());
    return 0;
  }
  fprintf(stderr, "farmctl: fetch: no %s worker%s%s has the tree of %s; build it first: farmctl build --farm %s\n", abi.c_str(), worker.empty() ? "" : " named ", worker.c_str(), c12.c_str(),
          what.c_str());
  return 5;
}

}  // namespace farmd::fetch
