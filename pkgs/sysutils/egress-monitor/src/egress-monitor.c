#include <err.h>
#include <errno.h>
#include <ifaddrs.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <net/if.h>
#include <net/if_var.h>
#include <netinet/in.h>
#include <netlink/netlink.h>
#include <netlink/netlink_route.h>
#include <netlink/netlink_snl.h>
#include <netlink/netlink_snl_route.h>
#include <netlink/netlink_snl_route_parsers.h>
#include <sys/capsicum.h>
#include <sys/event.h>
#include <sys/ioctl.h>
#include <sys/linker.h>
#include <sys/module.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/types.h>

#include "config.h"

typedef struct cap_result {
  int *sockets;
  struct snl_state command;
  struct snl_state event;
} cap_result_t;


static int fibs = 0;
static int protocol = 0;
static cap_result_t *cap;

static void
usage(FILE *output, const char *program) {
  fprintf(output, "Usage: %s [-p 4/6]\n", program);
}


static char *
version(void) {
  char *ver = malloc(16 * sizeof(char));
  snprintf(ver, 16, "%d.%d.%d", major, minor, patch);
  return ver;
}


static int
getfibs(void) {
  int value, rc;
  size_t valsize = sizeof(value);
  rc = sysctlbyname("net.fibs", &value, &valsize, NULL, 0);
  if (rc < 0) {
    return rc;
  }
  return value;
}


static char *
egress_name(int inet, int fib) {
  if (inet != 4 && inet != 6) {
    return NULL;
  }
  char *groupname = malloc(IFNAMSIZ * sizeof(char));
  if (protocol == 0) {
    if (fibs == 1) {
      snprintf(groupname, IFNAMSIZ, "v%d%s", inet, IFG_EGRESS);
    } else {
      snprintf(groupname, IFNAMSIZ, "v%dfib%d%s", inet, fib, IFG_EGRESS);
    }
  } else {
    if (fibs == 1) {
      snprintf(groupname, IFNAMSIZ, "%s", IFG_EGRESS);
    } else {
      snprintf(groupname, IFNAMSIZ, "fib%d%s", fib, IFG_EGRESS);
    }
  }
  return groupname;
}


static int
set_egress(const char *name, int inet, int fib) {
  int s = cap->sockets[fib];
  struct ifgroupreq ifgr;
  char *egress = egress_name(inet, fib);
  if (!egress) {
    return -1;
  }
  int namelen = strlen(name) + 1;
  int egresslen = strlen(egress) + 1;
  strlcpy(ifgr.ifgr_name, name, namelen);
  strlcpy(ifgr.ifgr_group, egress, egresslen);
  printf("set: %s %s\n", ifgr.ifgr_name, ifgr.ifgr_group);
  free(egress);
  if (ioctl(s, SIOCAIFGROUP, (caddr_t)&ifgr) == -1 && errno != EEXIST) {
    return -1;
  }
  return 0;
}


static int
unset_egress(const char *name, int inet, int fib) {
  int s = cap->sockets[fib];
  struct ifgroupreq ifgr;
  char *egress = egress_name(inet, fib);
  if (!egress) {
    return -1;
  }
  int namelen = strlen(name) + 1;
  int egresslen = strlen(egress) + 1;
  strlcpy(ifgr.ifgr_name, name, namelen);
  strlcpy(ifgr.ifgr_group, egress, egresslen);
  printf("unset: %s %s\n", ifgr.ifgr_name, ifgr.ifgr_group);
  free(egress);
  if (ioctl(s, SIOCDIFGROUP, (caddr_t)&ifgr) == -1 && errno != ENOENT) {
    return -1;
  }
  return 0;
}


static void
nl_init_socket(struct snl_state *ss) {
  if (snl_init(ss, NETLINK_ROUTE)) {
    return;
  }
  if (modfind("netlink") == -1 && errno == ENOENT) {
    if (kldload("netlink") == -1) {
      err(1, "netlink is not loaded and load attempt failed");
    }
    if (snl_init(ss, NETLINK_ROUTE)) {
      return;
    }
  }
  err(1, "unable to open netlink socket");
}


static char *
ifname(int index) {
  struct snl_writer nw;
  struct snl_state *ss = &cap->command;
  struct snl_parsed_link_simple link = {};
  struct nlmsghdr *hdr;
  char *name = NULL;

  snl_clear_lb(ss);
  snl_init_writer(ss, &nw);
  hdr = snl_create_msg_request(&nw, RTM_GETLINK);
  struct ifinfomsg *ifmsg = snl_reserve_msg_object(&nw, struct ifinfomsg);
  if (ifmsg == NULL) {
    return NULL;
  }
  ifmsg->ifi_index = index;
  hdr = snl_finalize_msg(&nw);
  if (hdr == NULL || !snl_send_message(ss, hdr)) {
    return NULL;
  }

  hdr = snl_read_reply(ss, hdr->nlmsg_seq);
  if (hdr != NULL && hdr->nlmsg_type == RTM_NEWLINK &&
      snl_parse_nlmsg(ss, hdr, &snl_rtm_link_parser_simple, &link) &&
      link.ifla_ifname != NULL) {
    name = strdup(link.ifla_ifname);
  }
  snl_clear_lb(ss);
  return name;
}


static bool
selected_default(struct snl_parsed_route *route) {
  if (route->rtm_dst_len != 0) {
    return false;
  }
  if (protocol != 0 && route->rtm_family != protocol) {
    return false;
  }
  return route->rtm_family == AF_INET || route->rtm_family == AF_INET6;
}


static void
update_egress(int index, int inet, int fib, bool add) {
  char *name = ifname(index);
  int rc;

  if (name == NULL) {
    return;
  }
  if (add) {
    rc = set_egress(name, inet, fib);
    if (rc < 0) {
      perror("set_egress");
    }
  } else {
    rc = unset_egress(name, inet, fib);
    if (rc < 0) {
      perror("unset_egress");
    }
  }
  free(name);
}


static void
handle_route(struct nlmsghdr *hdr, struct snl_parsed_route *route) {
  bool add = hdr->nlmsg_type == RTM_NEWROUTE;
  int inet = route->rtm_family == AF_INET ? 4 : 6;
  int fib = route->rta_table;
#if __FreeBSD_version >= 1600000
  uint32_t num_nhops = route->rta_multipath.count;
  struct rta_mpath_nh **nhops =
      (struct rta_mpath_nh **)route->rta_multipath.items;
#else
  uint32_t num_nhops = route->rta_multipath.num_nhops;
  struct rta_mpath_nh **nhops = route->rta_multipath.nhops;
#endif

  if (!selected_default(route) || fib < 0 || fib >= fibs) {
    return;
  }
  if (num_nhops != 0) {
    for (uint32_t i = 0; i < num_nhops; i++) {
      update_egress(nhops[i]->ifindex, inet, fib, add);
    }
  } else if (route->rta_oif != 0) {
    update_egress(route->rta_oif, inet, fib, add);
  }
}


static void
setup(int fib) {
  struct snl_state ss = {};
  struct snl_writer nw;
  struct snl_errmsg_data error = {};
  struct nlmsghdr *hdr;
  uint32_t seq;

  nl_init_socket(&ss);
  snl_init_writer(&ss, &nw);
  hdr = snl_create_msg_request(&nw, RTM_GETROUTE);
  hdr->nlmsg_flags |= NLM_F_DUMP;
  struct rtmsg *rtm = snl_reserve_msg_object(&nw, struct rtmsg);
  rtm->rtm_family = protocol;
  snl_add_msg_attr_u32(&nw, RTA_TABLE, fib);
  hdr = snl_finalize_msg(&nw);
  if (hdr == NULL || !snl_send_message(&ss, hdr)) {
    err(1, "requesting routing table on %d", fib);
  }
  seq = hdr->nlmsg_seq;

  while ((hdr = snl_read_reply_multi(&ss, seq, &error)) != NULL) {
    struct snl_parsed_route route = {};
    if (hdr->nlmsg_type == RTM_NEWROUTE &&
        snl_parse_nlmsg(&ss, hdr, &snl_rtm_route_parser, &route)) {
      handle_route(hdr, &route);
    }
    snl_clear_lb(&ss);
  }
  if (error.error != 0) {
    errc(1, error.error, "getting routing table on %d", fib);
  }
  snl_free(&ss);
}


static void
subscribe(void) {
  int groups[2];
  int ngroups = 0;

  if (protocol == 0 || protocol == AF_INET) {
    groups[ngroups++] = RTNLGRP_IPV4_ROUTE;
  }
  if (protocol == 0 || protocol == AF_INET6) {
    groups[ngroups++] = RTNLGRP_IPV6_ROUTE;
  }
  for (int i = 0; i < ngroups; i++) {
    if (setsockopt(cap->event.fd, SOL_NETLINK, NETLINK_ADD_MEMBERSHIP,
        &groups[i], sizeof(groups[i])) == -1) {
      err(1, "subscribing to route notifications");
    }
  }
}


static void
sock_init(struct kevent *event) {
  cap_rights_t rights;
  unsigned long commands[] = { SIOCAIFGROUP, SIOCDIFGROUP };

  cap_rights_init(&rights, CAP_READ, CAP_WRITE, CAP_EVENT, CAP_SOCK_CLIENT,
      CAP_IOCTL);
  for (int i = 0; i < fibs; ++i) {
    if (cap_rights_limit(cap->sockets[i], &rights) < 0) {
      err(1, "cap_rights_limit");
    }
  }
  if (cap_rights_limit(cap->command.fd, &rights) < 0 ||
      cap_rights_limit(cap->event.fd, &rights) < 0) {
    err(1, "cap_rights_limit netlink");
  }

  if (chroot("/var/empty") < 0) {
    err(1, "chroot");
  }
  if (cap_enter() < 0) {
    err(1, "cap_enter");
  }
  for (int i = 0; i < fibs; ++i) {
    if (cap_ioctls_limit(cap->sockets[i], commands, 2) < 0) {
      err(1, "cap_ioctl_limit");
    }
  }
  EV_SET(event, cap->event.fd, EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, NULL);
}


int
main(int argc, char **argv) {
  char *ver;
  int fib;
  int kq;
  int o;
  int rc;
  struct kevent event;
  struct kevent tevent;
  struct ifaddrs *ifa;
  struct ifaddrs *ifap;

  while ((o = getopt(argc, argv, "p:")) != -1) {
    switch (o) {
    case 'p':
      if (optarg[0] == '4') {
        protocol = AF_INET;
      } else if (optarg[0] == '6') {
        protocol = AF_INET6;
      } else {
        fprintf(stderr, "No such protocol\n");
        exit(1);
      }
      break;
    default:
      usage(stdout, argv[0]);
      exit(1);
    }
  }

  ver = version();
  printf("egress-monitor(%s): starting\n", ver);

  fibs = getfibs();
  if (fibs < 0) {
    perror("get fibs");
    exit(1);
  }

  cap = calloc(1, sizeof(cap_result_t));
  cap->sockets = malloc(sizeof(int) * fibs);
  for (fib = 0; fib < fibs; ++fib) {
    setfib(fib);
    cap->sockets[fib] = socket(PF_ROUTE, SOCK_RAW, 0);
  }
  nl_init_socket(&cap->command);
  nl_init_socket(&cap->event);
  subscribe();

  if (getifaddrs(&ifap) != 0) {
    err(1, "getifaddrs");
  }
  for (fib = 0; fib < fibs; ++fib) {
    for (ifa = ifap; ifa; ifa = ifa->ifa_next) {
      struct ifaddrs *previous;
      for (previous = ifap; previous != ifa; previous = previous->ifa_next) {
        if (strcmp(previous->ifa_name, ifa->ifa_name) == 0) {
          break;
        }
      }
      if (previous != ifa) {
        continue;
      }
      if (protocol == 0 || protocol == AF_INET) {
        unset_egress(ifa->ifa_name, 4, fib);
      }
      if (protocol == 0 || protocol == AF_INET6) {
        unset_egress(ifa->ifa_name, 6, fib);
      }
    }
    setup(fib);
  }
  freeifaddrs(ifap);

  kq = kqueue();
  if (kq == -1) {
    err(1, "kqueue");
  }
  sock_init(&event);
  if (kevent(kq, &event, 1, NULL, 0, NULL) < 0) {
    err(1, "kevent");
  }

  printf("egress-monitor(%s): started\n", ver);
  for (;;) {
    if (cap->event.off == cap->event.datalen) {
      rc = kevent(kq, NULL, 0, &tevent, 1, NULL);
      if (rc == -1) {
        if (errno == EINTR) {
          continue;
        }
        perror("kevent");
        break;
      }
    }
    struct nlmsghdr *hdr = snl_read_message(&cap->event);
    if (hdr == NULL) {
      perror("snl_read_message");
      break;
    }
    if (hdr->nlmsg_type == RTM_NEWROUTE || hdr->nlmsg_type == RTM_DELROUTE) {
      struct snl_parsed_route route = {};
      if (snl_parse_nlmsg(&cap->event, hdr, &snl_rtm_route_parser, &route)) {
        handle_route(hdr, &route);
      }
    }
    snl_clear_lb(&cap->event);
  }
  snl_free(&cap->event);
  snl_free(&cap->command);
  free(cap->sockets);
  free(cap);
  printf("egress-monitor(%s): stopped\n", ver);
  free(ver);

  return 0;
}
