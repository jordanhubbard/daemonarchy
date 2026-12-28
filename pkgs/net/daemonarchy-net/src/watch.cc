#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "netselect.h"

#ifdef __FreeBSD__
#include <net/route.h>
#endif

namespace dnet {

int netselect_watch(Host &h, const Paths &p, const Log &log, const NetSelectConfig &c) {
#ifdef __FreeBSD__
  int fd = socket(PF_ROUTE, SOCK_RAW, AF_UNSPEC);
  if (fd < 0) { log.line("watch: no routing socket"); return 1; }
  NetSelect ns(h, p, log, c);
  log.line("watch: following routing changes");
  ns.elect();
  char buf[2048];
  for (;;) {
    pollfd pf = {fd, POLLIN, 0};
    if (poll(&pf, 1, -1) < 0) continue;
    // Let a burst settle (a link flap makes several messages), then decide once. Our own route and address changes come back as messages; the second
    // election finds nothing to change, so the loop ends there.
    do { if (read(fd, buf, sizeof buf) < 0) break; } while (poll(&pf, 1, 1000) > 0);
    ns.elect();
  }
#else
  (void)h; (void)p; (void)log; (void)c;
  return 1;
#endif
}

}  // namespace dnet
