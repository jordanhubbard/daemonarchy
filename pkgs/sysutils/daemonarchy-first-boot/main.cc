// daemonarchy-first-boot start|stop|apply|clock start|clock save: run by the rc.d glue (etc/rc.d/daemonarchy_first_boot).
#include <cstdio>
#include <cstring>
#include <string>

#include "first_boot.h"

int main(int argc, char **argv) {
  std::string verb = argc > 1 ? argv[1] : "";
  dfb::Env env;
  if (const char *root = getenv("DAEMONARCHY_FIRST_BOOT_ROOT")) env.root = root;     // for tests and for a tree mounted elsewhere
  if (verb == "start") { dfb::clock_start(env); dfb::apply(env); return 0; }
  if (verb == "stop") return dfb::clock_save(env);
  if (verb == "apply") return dfb::apply(env) ? 1 : 0;
  if (verb == "clock" && argc > 2 && !strcmp(argv[2], "start")) return dfb::clock_start(env);
  if (verb == "clock" && argc > 2 && !strcmp(argv[2], "save")) return dfb::clock_save(env);
  fputs("usage: daemonarchy-first-boot start | stop | apply | clock start | clock save\n", stderr);
  return 64;
}
