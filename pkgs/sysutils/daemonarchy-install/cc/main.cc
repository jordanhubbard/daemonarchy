// daemonarchy-install: the installer engine (INSTALL-001). Verbs are added as the engine moves over from daemonarchy_install (Python).
#include <cstdio>
#include <string>
#include <vector>

#include "cli.h"
#include "job.h"
#include "migrate.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    fputs("usage: daemonarchy-install plan --config F --disks F --catalog F --set-info F --arch A --ram-mib N [--json]\n       daemonarchy-install install --config F [--dry-run] [--resume|--rollback] ...\n       daemonarchy-install compat-links [--root R] [--dry-run]\n       daemonarchy-install job VERB --job KEY [--endpoint URL] [--rollback] [-- ARGS...]   (run as a farmd job)\n       daemonarchy-install attach --job KEY [--endpoint URL]\n", stderr);
    return 64;
  }
  std::string verb = argv[1];
  std::vector<std::string> rest(argv + 2, argv + argc);
  if (verb == "plan") return dinst::plan_main(rest, stdout, stderr);
  if (verb == "install") return dinst::install_main(rest, stdout, stderr);
  if (verb == "interactive") return dinst::interactive_main(rest, stdout, stderr);
  if (verb == "migrate-source") return dinst::migrate_main(rest, stdout, stderr);
  if (verb == "job") return dinst::job_main(rest, stdout, stderr);
  if (verb == "attach") return dinst::attach_main(rest, stdout, stderr);
  if (verb == "compat-links") return dinst::compat_links_main(rest, stdout, stderr);
  fprintf(stderr, "daemonarchy-install: unknown verb %s\n", verb.c_str());
  return 64;
}
