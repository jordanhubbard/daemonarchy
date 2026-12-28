// The failed-install bundle: what a person or an agent needs to understand a failed installation, collected in one directory the debug
// connection can fetch (`ssh ... daemonarchy-debug bundle --stdout > bundle.tar`, or sftp). It holds the install log and its stage events, the
// installation trace, the engine's journal (plan digest and step ids), the kernel log, a snapshot and the hardware inventory. It never holds the
// answers file: that carries credentials.
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "dbg.h"

namespace ddbg {

namespace {
const size_t KEEP = 8 * 1024 * 1024;   // the tail of a large log; the beginning is in the trace

bool copy_tail(const std::string &from, const std::string &to, std::ostringstream &manifest, const std::string &name) {
  if (!exists(from)) return false;
  std::string t = slurp(from);
  if (t.size() > KEEP) t = "[truncated: the last 8 MiB follow]\n" + t.substr(t.size() - KEEP);
  if (!spit(to, t)) return false;
  manifest << name << "\t" << t.size() << "\n";
  return true;
}

std::string latest_bundle(const std::string &st) {
  auto l = list_dir(st + "/bundles");
  return l.empty() ? "" : st + "/bundles/" + l.back();
}
}  // namespace

int cmd_bundle(const std::string &st, const BundleArgs &a) {
  std::string dir;
  if (a.to_stdout) dir = latest_bundle(st);
  if (dir.empty()) {
    const char *tr = getenv("DAEMONARCHY_TRACE_FILE");
    std::string log = a.log.empty() ? "/var/log/daemonarchy-install.log" : a.log;
    std::string trace = !a.trace.empty() ? a.trace : tr && *tr ? tr : "/tmp/daemonarchy-install-state.json.trace.jsonl";
    std::string journal = a.journal.empty() ? "/tmp/daemonarchy-install-state.json" : a.journal;
    std::string stamp = utc_now();
    for (auto &c : stamp) if (c == ':' || c == '-') c = '_';
    dir = !a.out.empty() ? a.out : st + "/bundles/failed-install-" + stamp;
    mkdirs(dir, 0700);
    std::ostringstream m;
    m << "daemonarchy failed-install bundle, " << utc_now() << "\n";
    copy_tail(log, dir + "/install.log", m, "install.log");
    copy_tail(log + ".events", dir + "/install.events", m, "install.events");
    copy_tail(trace, dir + "/install-trace.jsonl", m, "install-trace.jsonl");
    copy_tail(journal, dir + "/install-journal.json", m, "install-journal.json");
    std::string out;
    run({"dmesg", "-a"}, &out, 5);
    if (spit(dir + "/kernel.log", out)) m << "kernel.log\t" << out.size() << "\n";
    // the inventory: slice E's daemonarchy-hwprobe prints JSON; without it the bundle carries the commands a person would have run
    if (run({"daemonarchy-hwprobe"}, &out, 30) == 0 && !out.empty() && spit(dir + "/inventory.json", out)) m << "inventory.json\t" << out.size() << "\n";
    else {
      std::string inv;
      for (auto &c : std::vector<std::vector<std::string>>{{"uname", "-a"}, {"sysctl", "hw.model", "hw.physmem", "hw.ncpu"}, {"pciconf", "-lv"}, {"geom", "disk", "list"},
                                                           {"camcontrol", "devlist"}, {"gpart", "show", "-p"}, {"ifconfig", "-a"}, {"kldstat"}, {"efivar", "-l"}}) {
        run(c, &out, 10);
        inv += "--- " + c[0] + " ---\n" + out + "\n";
      }
      if (spit(dir + "/inventory.txt", inv)) m << "inventory.txt\t" << inv.size() << "\n";
    }
    std::string snap = snapshot_text();
    if (spit(dir + "/snapshot.txt", snap)) m << "snapshot.txt\t" << snap.size() << "\n";
    spit(dir + "/manifest.txt", m.str());
    mkdirs(st, 0700);
    spit(st + "/bundle", dir + "\n");
  }
  if (a.to_stdout) {
    fflush(stdout);
    pid_t p = fork();
    if (p == 0) { execlp("tar", "tar", "-cf", "-", "-C", dir.c_str(), ".", (char *)nullptr); _exit(127); }
    int status = 0;
    waitpid(p, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
  }
  printf("The failed-install bundle is in %s\n", dir.c_str());
  if (has_grant(st)) {
    write_progress(st, "Activity: failed-install bundle ready; fetch it with: daemonarchy-debug bundle --stdout > bundle.tar");
    publish_status(st);
    printf("An agent paired with this machine can fetch it: daemonarchy-debug bundle --stdout > bundle.tar\n");
  } else if (a.send) {
    printf("No agent is paired. Run `daemonarchy-debug listen`, approve the agent's key, and it can fetch the bundle over that connection.\n");
  }
  return 0;
}

}  // namespace ddbg
