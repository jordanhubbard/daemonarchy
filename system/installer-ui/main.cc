// progress-model: print installer progress snapshots as JSON lines, as progress-model.py did.
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>

#include "progress_model.h"
#include "activity.h"

int main(int argc, char **argv) {
  bool once = false;
  double interval = 1.0;
  std::vector<std::string> pos;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--once")) once = true;
    else if (!strcmp(argv[i], "--interval") && i + 1 < argc) interval = atof(argv[++i]);
    else pos.push_back(argv[i]);
  }
  if (pos.size() != 2) { fprintf(stderr, "usage: progress-model LOG STATUS [--interval S] [--once]\n"); return 2; }
  dainstall::Monitor monitor(pos[0], pos[1]);
  if (!getenv("DAEMONARCHY_ACTIVITY") || strcmp(getenv("DAEMONARCHY_ACTIVITY"), "off"))
    dainstall::attach_activity(monitor, std::make_shared<dainstall::Activity>(std::shared_ptr<dainstall::CounterSource>(dainstall::counters())));
  for (;;) {
    try { monitor.poll(); } catch (const std::exception &e) { fprintf(stderr, "progress-model: %s\n", e.what()); return 1; }
    std::cout << monitor.snapshot_json() << std::endl;
    if (once || monitor.result) return 0;
    usleep((useconds_t)(std::max(0.1, interval) * 1e6));
  }
}
