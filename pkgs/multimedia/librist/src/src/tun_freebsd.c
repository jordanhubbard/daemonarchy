/* librist. Copyright © 2026 SipRadius LLC. All right reserved.
 * Author: Brad Smith <brad@comstyle.com>
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#if defined(__FreeBSD__) || defined(__DragonFly__)

#include "librist/tun.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <net/if.h>
#include <net/route.h>
#include <net/if_tun.h>
#include <netinet/in.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>
#include <arpa/inet.h>

int rist_tun_open(const char *requested_name, char *actual_name, size_t name_len)
{
	char path[64];
	int on = 1;
	int fd;

	if (requested_name && requested_name[0])
		snprintf(path, sizeof(path), "/dev/%s", requested_name);
	else
		snprintf(path, sizeof(path), "/dev/tun");

	fd = open(path, O_RDWR);
	if (fd < 0) {
		perror("open tun");
		return -1;
	}

#ifdef TUNSTRANSIENT
	/* Destroy a cloned interface on close. */
	if (!(requested_name && requested_name[0])) {
		if (ioctl(fd, TUNSTRANSIENT, &on) < 0)
			perror("ioctl TUNSTRANSIENT");
	}
#endif

	/* Prefix packets with a 4-byte AF header so IPv6 can pass. */
	if (ioctl(fd, TUNSIFHEAD, &on) < 0) {
		perror("ioctl TUNSIFHEAD");
		close(fd);
		return -1;
	}

	if (actual_name && name_len > 0) {
		struct ifreq ifr;
		memset(&ifr, 0, sizeof(ifr));
		if (ioctl(fd, TUNGIFNAME, &ifr) < 0) {
			perror("ioctl TUNGIFNAME");
			close(fd);
			return -1;
		}
		strncpy(actual_name, ifr.ifr_name, name_len - 1);
		actual_name[name_len - 1] = '\0';
	}

	return fd;
}

void rist_tun_close(int fd)
{
	if (fd >= 0)
		close(fd);
}

int rist_tun_read(int fd, uint8_t *buf, size_t len)
{
	uint32_t af;
	struct iovec iov[2];
	ssize_t n;

	iov[0].iov_base = &af;
	iov[0].iov_len = sizeof(af);
	iov[1].iov_base = buf;
	iov[1].iov_len = len;

	n = readv(fd, iov, 2);
	if (n < (ssize_t)sizeof(af))
		return n < 0 ? -1 : 0;
	return (int)(n - sizeof(af));
}

int rist_tun_write(int fd, const uint8_t *buf, size_t len)
{
	uint32_t af;
	struct iovec iov[2];
	ssize_t n;

	if (len == 0)
		return -1;

	af = htonl((buf[0] >> 4) == 6 ? AF_INET6 : AF_INET);

	iov[0].iov_base = &af;
	iov[0].iov_len = sizeof(af);
	iov[1].iov_base = (void *)buf;
	iov[1].iov_len = len;

	n = writev(fd, iov, 2);
	if (n < (ssize_t)sizeof(af))
		return n < 0 ? -1 : 0;
	return (int)(n - sizeof(af));
}

static int tun_ioctl_socket(void)
{
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0)
		perror("socket AF_INET");
	return s;
}

/*
 * A point-to-point tun only gets a host route for its address, so
 * add the subnet route via the local address.
 */
static int tun_add_route4(struct in_addr addr, struct in_addr mask)
{
	struct {
		struct rt_msghdr	rtm;
		struct sockaddr_in	dst;
		struct sockaddr_in	gw;
		struct sockaddr_in	mask;
	} m;
	int s;

	if (mask.s_addr == htonl(0xffffffffu))
		return 0;	/* /32: the host route is all there is */

	s = socket(PF_ROUTE, SOCK_RAW, 0);
	if (s < 0) {
		perror("socket PF_ROUTE");
		return -1;
	}

	memset(&m, 0, sizeof(m));
	m.rtm.rtm_msglen = sizeof(m);
	m.rtm.rtm_version = RTM_VERSION;
	m.rtm.rtm_type = RTM_ADD;
	m.rtm.rtm_flags = RTF_UP | RTF_GATEWAY | RTF_STATIC;
	m.rtm.rtm_addrs = RTA_DST | RTA_GATEWAY | RTA_NETMASK;
	m.rtm.rtm_seq = 1;

	m.dst.sin_len = sizeof(m.dst);
	m.dst.sin_family = AF_INET;
	m.dst.sin_addr.s_addr = addr.s_addr & mask.s_addr;

	m.gw.sin_len = sizeof(m.gw);
	m.gw.sin_family = AF_INET;
	m.gw.sin_addr = addr;

	m.mask.sin_len = sizeof(m.mask);
	m.mask.sin_family = AF_INET;
	m.mask.sin_addr = mask;

	if (write(s, &m, sizeof(m)) < 0 && errno != EEXIST) {
		perror("route RTM_ADD");
		close(s);
		return -1;
	}

	close(s);
	return 0;
}

static int tun_set_ipv4(const char *dev, const char *ip, int prefix_len)
{
	int s = tun_ioctl_socket();
	if (s < 0)
		return -1;

	struct ifaliasreq ifra;
	memset(&ifra, 0, sizeof(ifra));
	strncpy(ifra.ifra_name, dev, IFNAMSIZ - 1);

	struct sockaddr_in *addr = (struct sockaddr_in *)&ifra.ifra_addr;
	addr->sin_len    = sizeof(*addr);
	addr->sin_family = AF_INET;
	if (inet_pton(AF_INET, ip, &addr->sin_addr) != 1) {
		fprintf(stderr, "Invalid IP address: %s\n", ip);
		close(s);
		return -1;
	}

	struct sockaddr_in *mask = (struct sockaddr_in *)&ifra.ifra_mask;
	mask->sin_len    = sizeof(*mask);
	mask->sin_family = AF_INET;
	mask->sin_addr.s_addr = prefix_len ?
		htonl(~((1U << (32 - prefix_len)) - 1)) : 0;

	struct sockaddr_in *dst = (struct sockaddr_in *)&ifra.ifra_broadaddr;
	dst->sin_len    = sizeof(*dst);
	dst->sin_family = AF_INET;
	dst->sin_addr   = addr->sin_addr;

	if (ioctl(s, SIOCAIFADDR, &ifra) < 0) {
		perror("ioctl SIOCAIFADDR");
		close(s);
		return -1;
	}

	close(s);
	return tun_add_route4(addr->sin_addr, mask->sin_addr);
}

static int tun_set_ipv6(const char *dev, const char *ip, int prefix_len)
{
	struct in6_aliasreq ifra;
	struct sockaddr_in6 *sin6;
	int s, i;

	s = socket(AF_INET6, SOCK_DGRAM, 0);
	if (s < 0) {
		perror("socket AF_INET6");
		return -1;
	}

	memset(&ifra, 0, sizeof(ifra));
	strncpy(ifra.ifra_name, dev, IFNAMSIZ - 1);

	sin6 = &ifra.ifra_addr;
	sin6->sin6_len = sizeof(*sin6);
	sin6->sin6_family = AF_INET6;
	if (inet_pton(AF_INET6, ip, &sin6->sin6_addr) != 1) {
		fprintf(stderr, "Invalid IPv6 address: %s\n", ip);
		close(s);
		return -1;
	}

	sin6 = &ifra.ifra_prefixmask;
	sin6->sin6_len = sizeof(*sin6);
	sin6->sin6_family = AF_INET6;
	for (i = 0; i < prefix_len / 8; i++)
		sin6->sin6_addr.s6_addr[i] = 0xff;
	if (prefix_len % 8)
		sin6->sin6_addr.s6_addr[i] =
		    (uint8_t)(0xff << (8 - prefix_len % 8));

	ifra.ifra_lifetime.ia6t_vltime = ND6_INFINITE_LIFETIME;
	ifra.ifra_lifetime.ia6t_pltime = ND6_INFINITE_LIFETIME;
	ifra.ifra_flags = IN6_IFF_NODAD;

	if (ioctl(s, SIOCAIFADDR_IN6, &ifra) < 0) {
		perror("ioctl SIOCAIFADDR_IN6");
		close(s);
		return -1;
	}

	close(s);
	return 0;
}

int rist_tun_set_ip(const char *dev, const char *ip, int prefix_len)
{
	struct in6_addr addr6;
	struct in_addr addr4;

	if (inet_pton(AF_INET6, ip, &addr6) == 1) {
		if (prefix_len < 0 || prefix_len > 128) {
			fprintf(stderr, "Invalid IPv6 prefix length: %d\n", prefix_len);
			return -1;
		}
		return tun_set_ipv6(dev, ip, prefix_len);
	}

	if (inet_pton(AF_INET, ip, &addr4) == 1) {
		if (prefix_len < 0 || prefix_len > 32) {
			fprintf(stderr, "Invalid IPv4 prefix length: %d\n", prefix_len);
			return -1;
		}
		return tun_set_ipv4(dev, ip, prefix_len);
	}

	fprintf(stderr, "Invalid IP address: %s\n", ip);
	return -1;
}

int rist_tun_set_mtu(const char *dev, int mtu)
{
	int s = tun_ioctl_socket();
	if (s < 0)
		return -1;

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
	int s = tun_ioctl_socket();
	if (s < 0)
		return -1;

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

#endif /* __FreeBSD__ || __DragonFly__ */
