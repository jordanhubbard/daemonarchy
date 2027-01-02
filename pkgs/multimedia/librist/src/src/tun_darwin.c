/* librist. Copyright © 2026 SipRadius LLC. All right reserved.
 * Author: Sergio Ammirata, Ph.D. <sergio@ammirata.net>
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

/* utun sockets and <sys/kern_control.h> / <net/if_utun.h> only exist in the
 * macOS SDK. iOS / tvOS / watchOS / visionOS expose __APPLE__ but do not ship
 * those headers, so narrow the guard to plain macOS. */
#if defined(__APPLE__) && TARGET_OS_OSX

#include "librist/tun.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/kern_control.h>
#include <sys/sys_domain.h>
#include <net/if.h>
#include <net/if_utun.h>
#include <netinet/in.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>
#include <arpa/inet.h>
#include <net/route.h>
#include <net/if_dl.h>
#include <ifaddrs.h>

/*
 * macOS utun devices deliver/expect a 4-byte protocol header (AF family)
 * before each IP packet. We handle this transparently in rist_tun_read/rist_tun_write.
 */
#define UTUN_HEADER_SIZE 4
#define TUN_DARWIN_BUFSIZE (65536 + UTUN_HEADER_SIZE)

/* utun is point-to-point, so the kernel only installs a host route for the
 * address; the prefix needs its own net route bound to the interface. */
static int tun_route4(int cmd, const char *dev, struct in_addr addr, struct in_addr mask)
{
	struct {
		struct rt_msghdr hdr;
		struct sockaddr_in dst;
		struct sockaddr_dl gw;
		struct sockaddr_in mask;
	} msg;

	unsigned int ifindex = if_nametoindex(dev);
	if (ifindex == 0)
		return -1;

	memset(&msg, 0, sizeof(msg));
	msg.hdr.rtm_msglen = sizeof(msg);
	msg.hdr.rtm_version = RTM_VERSION;
	msg.hdr.rtm_type = (u_char)cmd;
	msg.hdr.rtm_flags = RTF_UP | RTF_STATIC;
	msg.hdr.rtm_addrs = RTA_DST | RTA_GATEWAY | RTA_NETMASK;
	msg.hdr.rtm_pid = getpid();
	msg.hdr.rtm_seq = 1;

	msg.dst.sin_len = sizeof(msg.dst);
	msg.dst.sin_family = AF_INET;
	msg.dst.sin_addr.s_addr = addr.s_addr & mask.s_addr;

	msg.gw.sdl_len = sizeof(msg.gw);
	msg.gw.sdl_family = AF_LINK;
	msg.gw.sdl_index = (u_short)ifindex;

	msg.mask.sin_len = sizeof(msg.mask);
	msg.mask.sin_family = AF_INET;
	msg.mask.sin_addr = mask;

	int s = socket(PF_ROUTE, SOCK_RAW, AF_INET);
	if (s < 0)
		return -1;
	int ret = write(s, &msg, sizeof(msg)) < 0 ? -1 : 0;
	int saved = errno;
	close(s);
	errno = saved;
	return ret;
}

/* RTM_DELETE matches on dst/mask alone, so another utun holding the same
 * prefix would lose its route; ask which interface owns it first. */
static int tun_route4_owned(const char *dev, struct in_addr addr, struct in_addr mask)
{
	struct {
		struct rt_msghdr hdr;
		struct sockaddr_in dst;
		struct sockaddr_in mask;
		char pad[512];
	} msg;

	unsigned int ifindex = if_nametoindex(dev);
	if (ifindex == 0)
		return 0;

	memset(&msg, 0, sizeof(msg));
	msg.hdr.rtm_msglen = sizeof(msg.hdr) + sizeof(msg.dst) + sizeof(msg.mask);
	msg.hdr.rtm_version = RTM_VERSION;
	msg.hdr.rtm_type = RTM_GET;
	msg.hdr.rtm_addrs = RTA_DST | RTA_NETMASK;
	msg.hdr.rtm_pid = getpid();
	msg.hdr.rtm_seq = 2;

	msg.dst.sin_len = sizeof(msg.dst);
	msg.dst.sin_family = AF_INET;
	msg.dst.sin_addr.s_addr = addr.s_addr & mask.s_addr;
	msg.mask.sin_len = sizeof(msg.mask);
	msg.mask.sin_family = AF_INET;
	msg.mask.sin_addr = mask;

	int s = socket(PF_ROUTE, SOCK_RAW, AF_INET);
	if (s < 0)
		return 0;
	int owned = 0;
	if (write(s, &msg, msg.hdr.rtm_msglen) >= 0) {
		for (int tries = 0; tries < 16; tries++) {
			ssize_t n = read(s, &msg, sizeof(msg));
			if (n < (ssize_t)sizeof(msg.hdr))
				break;
			if (msg.hdr.rtm_type == RTM_GET && msg.hdr.rtm_pid == getpid() && msg.hdr.rtm_seq == 2) {
				owned = msg.hdr.rtm_errno == 0 &&
					msg.dst.sin_addr.s_addr == (addr.s_addr & mask.s_addr) &&
					msg.hdr.rtm_index == ifindex;
				break;
			}
		}
	}
	close(s);
	return owned;
}

/* v6 twins of the two above: the kernel installs no prefix route for a
 * point-to-point utun in either family. */
static int tun_route6(int cmd, const char *dev, struct in6_addr addr, struct in6_addr mask)
{
	struct {
		struct rt_msghdr hdr;
		struct sockaddr_in6 dst;
		struct sockaddr_dl gw;
		struct sockaddr_in6 mask;
	} msg;

	unsigned int ifindex = if_nametoindex(dev);
	if (ifindex == 0)
		return -1;

	memset(&msg, 0, sizeof(msg));
	msg.hdr.rtm_msglen = sizeof(msg);
	msg.hdr.rtm_version = RTM_VERSION;
	msg.hdr.rtm_type = (u_char)cmd;
	msg.hdr.rtm_flags = RTF_UP | RTF_STATIC;
	msg.hdr.rtm_addrs = RTA_DST | RTA_GATEWAY | RTA_NETMASK;
	msg.hdr.rtm_pid = getpid();
	msg.hdr.rtm_seq = 1;

	msg.dst.sin6_len = sizeof(msg.dst);
	msg.dst.sin6_family = AF_INET6;
	for (int i = 0; i < 16; i++)
		msg.dst.sin6_addr.s6_addr[i] = addr.s6_addr[i] & mask.s6_addr[i];

	msg.gw.sdl_len = sizeof(msg.gw);
	msg.gw.sdl_family = AF_LINK;
	msg.gw.sdl_index = (u_short)ifindex;

	msg.mask.sin6_len = sizeof(msg.mask);
	msg.mask.sin6_family = AF_INET6;
	msg.mask.sin6_addr = mask;

	int s = socket(PF_ROUTE, SOCK_RAW, AF_INET6);
	if (s < 0)
		return -1;
	int ret = write(s, &msg, sizeof(msg)) < 0 ? -1 : 0;
	int saved = errno;
	close(s);
	errno = saved;
	return ret;
}

static int tun_route6_owned(const char *dev, struct in6_addr addr, struct in6_addr mask)
{
	struct {
		struct rt_msghdr hdr;
		struct sockaddr_in6 dst;
		struct sockaddr_in6 mask;
		char pad[512];
	} msg;

	unsigned int ifindex = if_nametoindex(dev);
	if (ifindex == 0)
		return 0;

	memset(&msg, 0, sizeof(msg));
	msg.hdr.rtm_msglen = sizeof(msg.hdr) + sizeof(msg.dst) + sizeof(msg.mask);
	msg.hdr.rtm_version = RTM_VERSION;
	msg.hdr.rtm_type = RTM_GET;
	msg.hdr.rtm_addrs = RTA_DST | RTA_NETMASK;
	msg.hdr.rtm_pid = getpid();
	msg.hdr.rtm_seq = 2;

	msg.dst.sin6_len = sizeof(msg.dst);
	msg.dst.sin6_family = AF_INET6;
	for (int i = 0; i < 16; i++)
		msg.dst.sin6_addr.s6_addr[i] = addr.s6_addr[i] & mask.s6_addr[i];
	msg.mask.sin6_len = sizeof(msg.mask);
	msg.mask.sin6_family = AF_INET6;
	msg.mask.sin6_addr = mask;

	int s = socket(PF_ROUTE, SOCK_RAW, AF_INET6);
	if (s < 0)
		return 0;
	int owned = 0;
	if (write(s, &msg, msg.hdr.rtm_msglen) >= 0) {
		for (int tries = 0; tries < 16; tries++) {
			ssize_t n = read(s, &msg, sizeof(msg));
			if (n < (ssize_t)sizeof(msg.hdr))
				break;
			if (msg.hdr.rtm_type == RTM_GET && msg.hdr.rtm_pid == getpid() && msg.hdr.rtm_seq == 2) {
				struct in6_addr want;
				for (int i = 0; i < 16; i++)
					want.s6_addr[i] = addr.s6_addr[i] & mask.s6_addr[i];
				owned = msg.hdr.rtm_errno == 0 &&
					IN6_ARE_ADDR_EQUAL(&msg.dst.sin6_addr, &want) &&
					msg.hdr.rtm_index == ifindex;
				break;
			}
		}
	}
	close(s);
	return owned;
}

/* The kernel manages link-local and host routes itself; rist_tun_close only
 * deletes the prefix route rist_tun_set_ip added. */
static int tun_mask6_is_host(const struct in6_addr *mask)
{
	for (int i = 0; i < 16; i++)
		if (mask->s6_addr[i] != 0xff)
			return 0;
	return 1;
}

int rist_tun_open(const char *requested_name, char *actual_name, size_t name_len)
{
	int fd = socket(PF_SYSTEM, SOCK_DGRAM, SYSPROTO_CONTROL);
	if (fd < 0) {
		perror("socket PF_SYSTEM");
		return -1;
	}

	struct ctl_info ci;
	memset(&ci, 0, sizeof(ci));
	strncpy(ci.ctl_name, UTUN_CONTROL_NAME, sizeof(ci.ctl_name) - 1);

	if (ioctl(fd, CTLIOCGINFO, &ci) < 0) {
		perror("ioctl CTLIOCGINFO");
		close(fd);
		return -1;
	}

	struct sockaddr_ctl sc;
	memset(&sc, 0, sizeof(sc));
	sc.sc_len = sizeof(sc);
	sc.sc_family = AF_SYSTEM;
	sc.ss_sysaddr = AF_SYS_CONTROL;
	sc.sc_id = ci.ctl_id;

	/*
	 * sc_unit maps to utunN where N = sc_unit - 1.
	 * Unit 0 = let the kernel pick.
	 */
	unsigned int unit = 0;
	if (requested_name && requested_name[0]) {
		if (strncmp(requested_name, "utun", 4) == 0) {
			const char *suffix = requested_name + 4;
			char *endptr = NULL;
			errno = 0;
			unsigned long parsed = strtoul(suffix, &endptr, 10);
			if (suffix[0] != '\0' && errno == 0 &&
			    endptr != suffix && *endptr == '\0' &&
			    parsed < (UINT_MAX - 1)) {
				unit = (unsigned int)parsed + 1;
			}
		}
	}
	sc.sc_unit = unit;

	if (connect(fd, (struct sockaddr *)&sc, sizeof(sc)) < 0) {
		perror("connect utun");
		close(fd);
		return -1;
	}

	if (actual_name && name_len > 0) {
		socklen_t optlen = (socklen_t)name_len;
		if (getsockopt(fd, SYSPROTO_CONTROL, UTUN_OPT_IFNAME, actual_name, &optlen) < 0) {
			perror("getsockopt UTUN_OPT_IFNAME");
			close(fd);
			return -1;
		}
	}

	return fd;
}

void rist_tun_close(int fd)
{
	if (fd < 0)
		return;

	char dev[IFNAMSIZ];
	socklen_t optlen = sizeof(dev);
	struct ifaddrs *ifas = NULL;
	if (getsockopt(fd, SYSPROTO_CONTROL, UTUN_OPT_IFNAME, dev, &optlen) == 0 &&
	    getifaddrs(&ifas) == 0) {
		for (struct ifaddrs *i = ifas; i; i = i->ifa_next) {
			if (!i->ifa_addr || !i->ifa_netmask || strcmp(i->ifa_name, dev) != 0)
				continue;
			if (i->ifa_addr->sa_family == AF_INET) {
				struct in_addr a = ((struct sockaddr_in *)i->ifa_addr)->sin_addr;
				struct in_addr m = ((struct sockaddr_in *)i->ifa_netmask)->sin_addr;
				if (m.s_addr != 0 && m.s_addr != htonl(0xFFFFFFFFu) && tun_route4_owned(dev, a, m))
					tun_route4(RTM_DELETE, dev, a, m);
			} else if (i->ifa_addr->sa_family == AF_INET6) {
				struct in6_addr a = ((struct sockaddr_in6 *)i->ifa_addr)->sin6_addr;
				struct in6_addr m = ((struct sockaddr_in6 *)i->ifa_netmask)->sin6_addr;
				if (!IN6_IS_ADDR_LINKLOCAL(&a) && !tun_mask6_is_host(&m) &&
				    tun_route6_owned(dev, a, m))
					tun_route6(RTM_DELETE, dev, a, m);
			}
		}
		freeifaddrs(ifas);
	}
	close(fd);
}

int rist_tun_read(int fd, uint8_t *buf, size_t len)
{
	uint8_t tmp[TUN_DARWIN_BUFSIZE];
	size_t readlen = len + UTUN_HEADER_SIZE;
	if (readlen > sizeof(tmp))
		readlen = sizeof(tmp);

	int nread = (int)read(fd, tmp, readlen);
	if (nread <= UTUN_HEADER_SIZE)
		return nread < 0 ? -1 : 0;

	int payload_len = nread - UTUN_HEADER_SIZE;
	if ((size_t)payload_len > len)
		payload_len = (int)len;

	memcpy(buf, tmp + UTUN_HEADER_SIZE, payload_len);
	return payload_len;
}

int rist_tun_write(int fd, const uint8_t *buf, size_t len)
{
	uint8_t tmp[TUN_DARWIN_BUFSIZE];
	if (len > sizeof(tmp) - UTUN_HEADER_SIZE)
		return -1;

	uint32_t af;
	if (len > 0 && (buf[0] >> 4) == 6)
		af = htonl(AF_INET6);
	else
		af = htonl(AF_INET);

	memcpy(tmp, &af, UTUN_HEADER_SIZE);
	memcpy(tmp + UTUN_HEADER_SIZE, buf, len);

	int written = (int)write(fd, tmp, len + UTUN_HEADER_SIZE);
	if (written <= UTUN_HEADER_SIZE)
		return written < 0 ? -1 : 0;

	return written - UTUN_HEADER_SIZE;
}

int rist_tun_set_ip(const char *dev, const char *ip, int prefix_len)
{
	struct in6_addr addr6;
	struct in_addr addr4;

	if (inet_pton(AF_INET6, ip, &addr6) == 1) {
		struct in6_aliasreq ifra6;

		if (prefix_len < 0 || prefix_len > 128) {
			fprintf(stderr, "Invalid IPv6 prefix length: %d\n", prefix_len);
			return -1;
		}

		memset(&ifra6, 0, sizeof(ifra6));
		strncpy(ifra6.ifra_name, dev, IFNAMSIZ - 1);

		ifra6.ifra_addr.sin6_len = sizeof(ifra6.ifra_addr);
		ifra6.ifra_addr.sin6_family = AF_INET6;
		ifra6.ifra_addr.sin6_addr = addr6;

		ifra6.ifra_prefixmask.sin6_len = sizeof(ifra6.ifra_prefixmask);
		ifra6.ifra_prefixmask.sin6_family = AF_INET6;
		for (int i = 0; i < prefix_len / 8; i++)
			ifra6.ifra_prefixmask.sin6_addr.s6_addr[i] = 0xff;
		if (prefix_len % 8)
			ifra6.ifra_prefixmask.sin6_addr.s6_addr[prefix_len / 8] =
				(uint8_t)(0xff << (8 - (prefix_len % 8)));

		/* No dstaddr: p2p interfaces reject it with EINVAL unless plen is 128. */
		ifra6.ifra_lifetime.ia6t_vltime = ND6_INFINITE_LIFETIME;
		ifra6.ifra_lifetime.ia6t_pltime = ND6_INFINITE_LIFETIME;

		int s = socket(AF_INET6, SOCK_DGRAM, 0);
		if (s < 0) {
			perror("socket AF_INET6");
			return -1;
		}

		if (ioctl(s, SIOCAIFADDR_IN6, &ifra6) < 0) {
			perror("ioctl SIOCAIFADDR_IN6");
			close(s);
			return -1;
		}

		close(s);

		if (prefix_len > 0 && prefix_len < 128 &&
		    tun_route6(RTM_ADD, dev, addr6, ifra6.ifra_prefixmask.sin6_addr) < 0 && errno != EEXIST) {
			perror("route6 add (PF_ROUTE)");
			return -1;
		}
		return 0;
	}

	if (inet_pton(AF_INET, ip, &addr4) != 1) {
		fprintf(stderr, "Invalid IP address: %s\n", ip);
		return -1;
	}

	if (prefix_len < 0 || prefix_len > 32) {
		fprintf(stderr, "Invalid IPv4 prefix length: %d\n", prefix_len);
		return -1;
	}

	struct ifaliasreq ifra;
	memset(&ifra, 0, sizeof(ifra));
	strncpy(ifra.ifra_name, dev, IFNAMSIZ - 1);

	struct sockaddr_in *addr = (struct sockaddr_in *)&ifra.ifra_addr;
	addr->sin_len = sizeof(*addr);
	addr->sin_family = AF_INET;
	addr->sin_addr = addr4;

	struct sockaddr_in *mask = (struct sockaddr_in *)&ifra.ifra_mask;
	mask->sin_len = sizeof(*mask);
	mask->sin_family = AF_INET;
	if (prefix_len == 0)
		mask->sin_addr.s_addr = 0;
	else if (prefix_len == 32)
		mask->sin_addr.s_addr = htonl(0xFFFFFFFFu);
	else
		mask->sin_addr.s_addr = htonl(~((1U << (32 - prefix_len)) - 1));

	struct sockaddr_in *dst = (struct sockaddr_in *)&ifra.ifra_broadaddr;
	dst->sin_len = sizeof(*dst);
	dst->sin_family = AF_INET;
	dst->sin_addr = addr->sin_addr;

	int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0) {
		perror("socket AF_INET");
		return -1;
	}

	if (ioctl(s, SIOCAIFADDR, &ifra) < 0) {
		perror("ioctl SIOCAIFADDR");
		close(s);
		return -1;
	}

	close(s);

	if (prefix_len > 0 && prefix_len < 32 &&
	    tun_route4(RTM_ADD, dev, addr4, mask->sin_addr) < 0 && errno != EEXIST) {
		perror("route add (PF_ROUTE)");
		return -1;
	}
	return 0;
}

int rist_tun_set_mtu(const char *dev, int mtu)
{
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0) {
		perror("socket AF_INET");
		return -1;
	}

	struct ifreq ifr;
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, dev, IFNAMSIZ - 1);
	ifr.ifr_mtu = mtu;

	if (ioctl(s, SIOCSIFMTU, &ifr) < 0) {
		perror("ioctl SIOCSIFMTU");
		close(s);
		return -1;
	}

	close(s);
	return 0;
}

int rist_tun_bring_up(const char *dev)
{
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0) {
		perror("socket AF_INET");
		return -1;
	}

	struct ifreq ifr;
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, dev, IFNAMSIZ - 1);

	if (ioctl(s, SIOCGIFFLAGS, &ifr) < 0) {
		perror("ioctl SIOCGIFFLAGS");
		close(s);
		return -1;
	}

	ifr.ifr_flags |= IFF_UP | IFF_RUNNING;

	if (ioctl(s, SIOCSIFFLAGS, &ifr) < 0) {
		perror("ioctl SIOCSIFFLAGS");
		close(s);
		return -1;
	}

	close(s);
	return 0;
}

#elif defined(__APPLE__)

/* Embedded Apple platforms (iOS, tvOS, watchOS, visionOS) do not ship
 * <sys/kern_control.h> / <net/if_utun.h> and therefore cannot provide a
 * real utun implementation. Provide stub entry points with the same
 * signatures so that rist.c / rist-common.c still link cleanly. All
 * calls fail with -1, matching tun_win.c's behaviour on platforms
 * without native TUN support. */

#include "librist/tun.h"
#include <stdio.h>

int rist_tun_open(const char *requested_name, char *actual_name, size_t name_len)
{
	(void)requested_name;
	(void)actual_name;
	(void)name_len;
	fprintf(stderr, "librist: TUN is not supported on this Apple platform\n");
	return -1;
}

void rist_tun_close(int fd)
{
	(void)fd;
}

int rist_tun_read(int fd, uint8_t *buf, size_t len)
{
	(void)fd;
	(void)buf;
	(void)len;
	return -1;
}

int rist_tun_write(int fd, const uint8_t *buf, size_t len)
{
	(void)fd;
	(void)buf;
	(void)len;
	return -1;
}

int rist_tun_set_ip(const char *dev, const char *ip, int prefix_len)
{
	(void)dev;
	(void)ip;
	(void)prefix_len;
	return -1;
}

int rist_tun_set_mtu(const char *dev, int mtu)
{
	(void)dev;
	(void)mtu;
	return -1;
}

int rist_tun_bring_up(const char *dev)
{
	(void)dev;
	return -1;
}

#endif /* defined(__APPLE__) && TARGET_OS_OSX / embedded Apple */
