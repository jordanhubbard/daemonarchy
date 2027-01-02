/* librist. Copyright © 2026 SipRadius LLC. All right reserved.
 * Author: Sergio Ammirata, Ph.D. <sergio@ammirata.net>
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Windows TUN implementation using WinTUN (wintun.dll, loaded at runtime
 * from the application directory). L3 only: there is no TAP.
 *
 * Callers expect an int fd they can read from, so each adapter gets a
 * reader thread that forwards WinTUN packets into a connected loopback UDP
 * socket pair (one datagram per IP packet); the read end is the fd.
 * Writes go straight to the WinTUN send ring.
 */

#ifdef _WIN32

#include "config.h"
#include "librist/tun.h"

#if HAVE_WINTUN

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <wintun.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TUN_WIN_MAX 16
#define TUN_WIN_RING_CAPACITY 0x400000
#define TUN_WIN_DEFAULT_NAME "librist"
/* Bounded so caller loops can re-check their shutdown flag. */
#define TUN_WIN_READ_TIMEOUT_US 100000

struct tun_win {
	int fd;
	SOCKET rd;
	SOCKET wr;
	WINTUN_ADAPTER_HANDLE adapter;
	WINTUN_SESSION_HANDLE session;
	HANDLE thread;
	HANDLE quit;
	NET_LUID luid;
	char name[MAX_ADAPTER_NAME];
};

static SRWLOCK tun_lock = SRWLOCK_INIT;
static struct tun_win *tuns[TUN_WIN_MAX];
static HMODULE wintun_dll;
static int wintun_refs;

static WINTUN_CREATE_ADAPTER_FUNC *WintunCreateAdapter;
static WINTUN_CLOSE_ADAPTER_FUNC *WintunCloseAdapter;
static WINTUN_GET_ADAPTER_LUID_FUNC *WintunGetAdapterLUID;
static WINTUN_START_SESSION_FUNC *WintunStartSession;
static WINTUN_END_SESSION_FUNC *WintunEndSession;
static WINTUN_GET_READ_WAIT_EVENT_FUNC *WintunGetReadWaitEvent;
static WINTUN_RECEIVE_PACKET_FUNC *WintunReceivePacket;
static WINTUN_RELEASE_RECEIVE_PACKET_FUNC *WintunReleaseReceivePacket;
static WINTUN_ALLOCATE_SEND_PACKET_FUNC *WintunAllocateSendPacket;
static WINTUN_SEND_PACKET_FUNC *WintunSendPacket;

static void tun_win_error(const char *what, unsigned long err)
{
	fprintf(stderr, "librist: %s failed (error %lu)\n", what, err);
}

/* Caller holds tun_lock exclusively. */
static int wintun_load(void)
{
	if (wintun_dll) {
		wintun_refs++;
		return 0;
	}
	HMODULE dll = LoadLibraryExW(L"wintun.dll", NULL,
	                             LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (!dll) {
		tun_win_error("LoadLibraryEx wintun.dll", GetLastError());
		return -1;
	}
#define X(name) ((*(FARPROC *)&name = GetProcAddress(dll, #name)) == NULL)
	if (X(WintunCreateAdapter) || X(WintunCloseAdapter) || X(WintunGetAdapterLUID) ||
	    X(WintunStartSession) || X(WintunEndSession) || X(WintunGetReadWaitEvent) ||
	    X(WintunReceivePacket) || X(WintunReleaseReceivePacket) ||
	    X(WintunAllocateSendPacket) || X(WintunSendPacket)) {
#undef X
		tun_win_error("GetProcAddress wintun.dll", GetLastError());
		FreeLibrary(dll);
		return -1;
	}
	wintun_dll = dll;
	wintun_refs = 1;
	return 0;
}

static void wintun_unload(void)
{
	if (wintun_dll && --wintun_refs == 0) {
		FreeLibrary(wintun_dll);
		wintun_dll = NULL;
	}
}

static struct tun_win *tun_win_by_fd(int fd)
{
	for (int i = 0; i < TUN_WIN_MAX; i++)
		if (tuns[i] && tuns[i]->fd == fd)
			return tuns[i];
	return NULL;
}

static struct tun_win *tun_win_by_name(const char *dev)
{
	for (int i = 0; i < TUN_WIN_MAX; i++)
		if (tuns[i] && dev && strcmp(tuns[i]->name, dev) == 0)
			return tuns[i];
	return NULL;
}

/* Datagrams keep packet boundaries; connecting both ends makes rd accept
 * only what our own wr sends, so other local processes cannot inject. */
static int tun_win_socketpair(SOCKET *rd, SOCKET *wr)
{
	struct sockaddr_in ra, wa;
	int alen = sizeof(ra);
	u_long nonblock = 1;
	int rcvbuf = 4 * 1024 * 1024;

	*rd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	*wr = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (*rd == INVALID_SOCKET || *wr == INVALID_SOCKET)
		return -1;

	memset(&ra, 0, sizeof(ra));
	ra.sin_family = AF_INET;
	ra.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	wa = ra;
	if (bind(*rd, (struct sockaddr *)&ra, sizeof(ra)) != 0 ||
	    getsockname(*rd, (struct sockaddr *)&ra, &alen) != 0)
		return -1;
	alen = sizeof(wa);
	if (bind(*wr, (struct sockaddr *)&wa, sizeof(wa)) != 0 ||
	    getsockname(*wr, (struct sockaddr *)&wa, &alen) != 0)
		return -1;
	if (connect(*wr, (struct sockaddr *)&ra, sizeof(ra)) != 0 ||
	    connect(*rd, (struct sockaddr *)&wa, sizeof(wa)) != 0)
		return -1;

	setsockopt(*rd, SOL_SOCKET, SO_RCVBUF, (const char *)&rcvbuf, sizeof(rcvbuf));
	/* A full receive buffer drops the packet rather than stalling the ring. */
	if (ioctlsocket(*wr, FIONBIO, &nonblock) != 0)
		return -1;
	return 0;
}

static DWORD WINAPI tun_win_reader(LPVOID arg)
{
	struct tun_win *t = (struct tun_win *)arg;
	HANDLE events[2] = { t->quit, WintunGetReadWaitEvent(t->session) };

	while (WaitForSingleObject(t->quit, 0) != WAIT_OBJECT_0) {
		DWORD size;
		BYTE *pkt = WintunReceivePacket(t->session, &size);
		if (pkt) {
			send(t->wr, (const char *)pkt, (int)size, 0);
			WintunReleaseReceivePacket(t->session, pkt);
			continue;
		}
		DWORD err = GetLastError();
		if (err != ERROR_NO_MORE_ITEMS) {
			if (err != ERROR_HANDLE_EOF)
				tun_win_error("WintunReceivePacket", err);
			break;
		}
		if (WaitForMultipleObjects(2, events, FALSE, INFINITE) != WAIT_OBJECT_0 + 1)
			break;
	}
	return 0;
}

/* Caller holds tun_lock exclusively; t is already out of tuns[]. */
static void tun_win_free(struct tun_win *t)
{
	if (t->thread) {
		SetEvent(t->quit);
		WaitForSingleObject(t->thread, INFINITE);
		CloseHandle(t->thread);
	}
	if (t->quit)
		CloseHandle(t->quit);
	if (t->session)
		WintunEndSession(t->session);
	if (t->adapter)
		WintunCloseAdapter(t->adapter);
	if (t->rd != INVALID_SOCKET)
		closesocket(t->rd);
	if (t->wr != INVALID_SOCKET)
		closesocket(t->wr);
	if (t->adapter || t->session)
		wintun_unload();
	free(t);
	WSACleanup();
}

int rist_tun_open(const char *requested_name, char *actual_name, size_t name_len)
{
	const char *name = (requested_name && requested_name[0]) ? requested_name : TUN_WIN_DEFAULT_NAME;
	WCHAR wname[MAX_ADAPTER_NAME];
	WSADATA wsa;

	if (strlen(name) >= MAX_ADAPTER_NAME ||
	    MultiByteToWideChar(CP_UTF8, 0, name, -1, wname, MAX_ADAPTER_NAME) == 0) {
		fprintf(stderr, "librist: invalid TUN name: %s\n", name);
		return -1;
	}
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		fprintf(stderr, "librist: WSAStartup failed\n");
		return -1;
	}

	struct tun_win *t = calloc(1, sizeof(*t));
	if (!t) {
		WSACleanup();
		return -1;
	}
	t->rd = t->wr = INVALID_SOCKET;
	strncpy(t->name, name, sizeof(t->name) - 1);

	AcquireSRWLockExclusive(&tun_lock);
	int slot = -1;
	for (int i = 0; i < TUN_WIN_MAX && slot < 0; i++)
		if (!tuns[i])
			slot = i;
	if (slot < 0) {
		fprintf(stderr, "librist: too many TUN devices open\n");
		goto fail;
	}
	if (tun_win_by_name(name)) {
		fprintf(stderr, "librist: TUN %s is already open\n", name);
		goto fail;
	}
	if (wintun_load() != 0)
		goto fail;

	/* WintunCloseAdapter removes an adapter it created; a NULL GUID lets
	 * the system pick one. */
	t->adapter = WintunCreateAdapter(wname, L"librist", NULL);
	if (!t->adapter) {
		tun_win_error("WintunCreateAdapter", GetLastError());
		wintun_unload();
		goto fail;
	}
	WintunGetAdapterLUID(t->adapter, &t->luid);

	t->session = WintunStartSession(t->adapter, TUN_WIN_RING_CAPACITY);
	if (!t->session) {
		tun_win_error("WintunStartSession", GetLastError());
		goto fail;
	}
	if (tun_win_socketpair(&t->rd, &t->wr) != 0) {
		tun_win_error("loopback socket pair", (unsigned long)WSAGetLastError());
		goto fail;
	}
	/* Winsock handles fit in 32 bits, as the rest of librist assumes. */
	t->fd = (int)t->rd;

	t->quit = CreateEventW(NULL, TRUE, FALSE, NULL);
	if (!t->quit) {
		tun_win_error("CreateEvent", GetLastError());
		goto fail;
	}
	t->thread = CreateThread(NULL, 0, tun_win_reader, t, 0, NULL);
	if (!t->thread) {
		tun_win_error("CreateThread", GetLastError());
		goto fail;
	}

	tuns[slot] = t;
	ReleaseSRWLockExclusive(&tun_lock);

	if (actual_name && name_len > 0) {
		strncpy(actual_name, t->name, name_len - 1);
		actual_name[name_len - 1] = '\0';
	}
	return t->fd;

fail:
	tun_win_free(t);
	ReleaseSRWLockExclusive(&tun_lock);
	return -1;
}

void rist_tun_close(int fd)
{
	AcquireSRWLockExclusive(&tun_lock);
	struct tun_win *t = tun_win_by_fd(fd);
	if (t) {
		for (int i = 0; i < TUN_WIN_MAX; i++)
			if (tuns[i] == t)
				tuns[i] = NULL;
		tun_win_free(t);
	}
	ReleaseSRWLockExclusive(&tun_lock);
}

int rist_tun_read(int fd, uint8_t *buf, size_t len)
{
	static int over_mtu_warned = 0;
	SOCKET s = (SOCKET)fd;
	fd_set rset;
	struct timeval tv = { 0, TUN_WIN_READ_TIMEOUT_US };

	FD_ZERO(&rset);
	FD_SET(s, &rset);
	int ready = select(0, &rset, NULL, NULL, &tv);
	if (ready <= 0)
		return ready == 0 ? 0 : -1;

	int n = recv(s, (char *)buf, len > INT_MAX ? INT_MAX : (int)len, 0);
	if (n == SOCKET_ERROR) {
		/* Oversized datagrams are discarded whole, never truncated. */
		if (WSAGetLastError() == WSAEMSGSIZE) {
			if (!over_mtu_warned) {
				fprintf(stderr,
					"rist_tun_read: dropping IP packet larger than the %zu-byte "
					"caller buffer. Raise the application packet size or lower "
					"the TUN MTU to match. Further occurrences will be "
					"silenced.\n", len);
				over_mtu_warned = 1;
			}
			errno = EMSGSIZE;
		}
		return -1;
	}
	return n;
}

int rist_tun_write(int fd, const uint8_t *buf, size_t len)
{
	int ret = -1;

	if (len == 0 || len > WINTUN_MAX_IP_PACKET_SIZE)
		return -1;

	/* Shared lock keeps close from ending the session mid-write. */
	AcquireSRWLockShared(&tun_lock);
	struct tun_win *t = tun_win_by_fd(fd);
	if (t) {
		BYTE *pkt = WintunAllocateSendPacket(t->session, (DWORD)len);
		if (pkt) {
			memcpy(pkt, buf, len);
			WintunSendPacket(t->session, pkt);
			ret = (int)len;
		}
	}
	ReleaseSRWLockShared(&tun_lock);
	return ret;
}

static int tun_win_luid(const char *dev, NET_LUID *luid)
{
	AcquireSRWLockShared(&tun_lock);
	struct tun_win *t = tun_win_by_name(dev);
	if (t)
		*luid = t->luid;
	ReleaseSRWLockShared(&tun_lock);
	if (t)
		return 0;

	WCHAR wdev[MAX_ADAPTER_NAME];
	if (!dev || MultiByteToWideChar(CP_UTF8, 0, dev, -1, wdev, MAX_ADAPTER_NAME) == 0 ||
	    ConvertInterfaceAliasToLuid(wdev, luid) != NO_ERROR) {
		fprintf(stderr, "librist: TUN interface %s not found\n", dev ? dev : "(null)");
		return -1;
	}
	return 0;
}

/* Explicit on-link prefix route; an equal route the stack already added
 * with the address is reported as ERROR_OBJECT_ALREADY_EXISTS. */
static int tun_win_route(const NET_LUID *luid, const SOCKADDR_INET *addr, int prefix_len)
{
	MIB_IPFORWARD_ROW2 row;
	uint8_t *net;
	int bytes;

	InitializeIpForwardEntry(&row);
	row.InterfaceLuid = *luid;
	row.DestinationPrefix.Prefix = *addr;
	row.DestinationPrefix.PrefixLength = (UINT8)prefix_len;
	row.NextHop.si_family = addr->si_family;
	row.Metric = 0;

	if (addr->si_family == AF_INET6) {
		net = row.DestinationPrefix.Prefix.Ipv6.sin6_addr.s6_addr;
		bytes = 16;
	} else {
		net = (uint8_t *)&row.DestinationPrefix.Prefix.Ipv4.sin_addr;
		bytes = 4;
	}
	for (int i = 0; i < bytes; i++) {
		int bits = prefix_len - i * 8;
		net[i] &= bits >= 8 ? 0xff : bits <= 0 ? 0 : (uint8_t)(0xff << (8 - bits));
	}

	DWORD err = CreateIpForwardEntry2(&row);
	if (err != NO_ERROR && err != ERROR_OBJECT_ALREADY_EXISTS) {
		tun_win_error("CreateIpForwardEntry2", err);
		return -1;
	}
	return 0;
}

int rist_tun_set_ip(const char *dev, const char *ip, int prefix_len)
{
	MIB_UNICASTIPADDRESS_ROW row;
	struct in6_addr addr6;
	struct in_addr addr4;
	int max_prefix;

	InitializeUnicastIpAddressEntry(&row);
	if (inet_pton(AF_INET6, ip, &addr6) == 1) {
		row.Address.Ipv6.sin6_family = AF_INET6;
		row.Address.Ipv6.sin6_addr = addr6;
		max_prefix = 128;
	} else if (inet_pton(AF_INET, ip, &addr4) == 1) {
		row.Address.Ipv4.sin_family = AF_INET;
		row.Address.Ipv4.sin_addr = addr4;
		max_prefix = 32;
	} else {
		fprintf(stderr, "Invalid IP address: %s\n", ip);
		return -1;
	}
	if (prefix_len < 0 || prefix_len > max_prefix) {
		fprintf(stderr, "Invalid %s prefix length: %d\n",
			max_prefix == 128 ? "IPv6" : "IPv4", prefix_len);
		return -1;
	}
	if (tun_win_luid(dev, &row.InterfaceLuid) != 0)
		return -1;

	row.OnLinkPrefixLength = (UINT8)prefix_len;
	row.DadState = IpDadStatePreferred;
	DWORD err = CreateUnicastIpAddressEntry(&row);
	if (err != NO_ERROR && err != ERROR_OBJECT_ALREADY_EXISTS) {
		tun_win_error("CreateUnicastIpAddressEntry", err);
		return -1;
	}

	if (prefix_len > 0 && prefix_len < max_prefix)
		return tun_win_route(&row.InterfaceLuid, &row.Address, prefix_len);
	return 0;
}

static DWORD tun_win_set_mtu_family(const NET_LUID *luid, ADDRESS_FAMILY family, int mtu)
{
	MIB_IPINTERFACE_ROW row;

	InitializeIpInterfaceEntry(&row);
	row.Family = family;
	row.InterfaceLuid = *luid;
	DWORD err = GetIpInterfaceEntry(&row);
	if (err != NO_ERROR)
		return err;
	row.NlMtu = (ULONG)mtu;
	/* SetIpInterfaceEntry rejects IPv4 rows with a nonzero SitePrefixLength. */
	if (family == AF_INET)
		row.SitePrefixLength = 0;
	return SetIpInterfaceEntry(&row);
}

int rist_tun_set_mtu(const char *dev, int mtu)
{
	NET_LUID luid;

	if (mtu <= 0 || tun_win_luid(dev, &luid) != 0)
		return -1;

	DWORD err = tun_win_set_mtu_family(&luid, AF_INET, mtu);
	if (err != NO_ERROR) {
		tun_win_error("SetIpInterfaceEntry (IPv4 MTU)", err);
		return -1;
	}
	/* IPv6 may be unbound from the adapter, and needs at least 1280. */
	if (mtu >= 1280) {
		err = tun_win_set_mtu_family(&luid, AF_INET6, mtu);
		if (err != NO_ERROR && err != ERROR_NOT_FOUND)
			tun_win_error("SetIpInterfaceEntry (IPv6 MTU)", err);
	}
	return 0;
}

/* WinTUN reports media connected once the session starts in open. */
int rist_tun_bring_up(const char *dev)
{
	NET_LUID luid;
	return tun_win_luid(dev, &luid);
}

#else /* !HAVE_WINTUN */

#include <stdio.h>

int rist_tun_open(const char *requested_name, char *actual_name, size_t name_len)
{
	(void)requested_name;
	(void)actual_name;
	(void)name_len;
	fprintf(stderr, "librist: built without wintun.h, Windows TUN is unavailable\n");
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

#endif /* HAVE_WINTUN */

#endif /* _WIN32 */
