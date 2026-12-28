#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include "netselect.h"

#ifdef __FreeBSD__
#include <net/route.h>
#endif

namespace dnet {

#ifdef __FreeBSD__
namespace {
volatile sig_atomic_t g_stop = 0;
void on_term(int) { g_stop = 1; }
}  // namespace
#endif

int netselect_watch(Host &h, const Paths &p, const Log &log, const NetSelectConfig &c, const std::string &pidfile) {
#ifdef __FreeBSD__
  int fd = socket(PF_ROUTE, SOCK_RAW, AF_UNSPEC);
  if (fd < 0) { log.line("watch: no routing socket"); return 1; }
  NetSelect ns(h, p, log, c);
  log.line("watch: following routing changes");
  ns.elect();
  struct sigaction sa = {};
  sa.sa_handler = on_term;   // no SA_RESTART: poll returns at once
  sigaction(SIGTERM, &sa, nullptr);
  sigaction(SIGINT, &sa, nullptr);
  char buf[2048];
  while (!g_stop) {
    pollfd pf = {fd, POLLIN, 0};
    if (poll(&pf, 1, -1) < 0) continue;   // EINTR: the loop condition looks at g_stop
    // Let a burst settle (a link flap makes several messages), then decide once. Our own route changes come back as messages; the second election
    // finds nothing to change, so the loop ends there. A read error (the socket overflowed) must not spin: pause, then decide once.
    bool failed = false;
    do { if (read(fd, buf, sizeof buf) < 0 && errno != EINTR) { failed = true; break; } } while (!g_stop && poll(&pf, 1, 1000) > 0);
    if (failed) sleep(1);
    if (!g_stop) ns.elect();
  }
  close(fd);
  if (!pidfile.empty()) unlink(pidfile.c_str());
  log.line("watch: stopped");
  return 0;
#else
  (void)h; (void)p; (void)log; (void)c; (void)pidfile;
  return 1;
#endif
}

}  // namespace dnet
