/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * A listener must not create a peer for every source address that sends
 * it a keepalive: peers that never complete the handshake are capped. */

#include "librist/librist.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#define msleep(ms) Sleep(ms)
typedef SOCKET sock_t;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#define msleep(ms) usleep((ms) * 1000)
#define closesocket close
typedef int sock_t;
#endif

#define PORT 6590
#define SOURCES 600
#define MAX_EXPECTED 256

/* Written by the protocol thread only, read after the flood has settled. */
static volatile int connects;

static int on_connect(void *arg, const char *ip, uint16_t port, const char *local_ip,
                      uint16_t local_port, struct rist_peer *peer)
{
	(void)arg; (void)ip; (void)port; (void)local_ip; (void)local_port; (void)peer;
	connects++;
	return 0;
}

static int on_disconnect(void *arg, struct rist_peer *peer)
{
	(void)arg; (void)peer;
	return 0;
}

int main(void)
{
#ifdef _WIN32
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return 1;
#endif
	struct rist_ctx *ctx = NULL;
	struct rist_peer_config *cfg = NULL;
	struct rist_peer *peer = NULL;
	char url[64];
	snprintf(url, sizeof(url), "rist://@127.0.0.1:%d", PORT);
	if (rist_receiver_create(&ctx, RIST_PROFILE_MAIN, NULL) != 0 ||
	    rist_auth_handler_set(ctx, on_connect, on_disconnect, NULL) != 0 ||
	    rist_parse_address2(url, &cfg) != 0 || rist_peer_create(ctx, &peer, cfg) != 0 ||
	    rist_start(ctx) != 0) {
		fprintf(stderr, "FAIL: receiver setup\n");
		return 1;
	}
	rist_peer_config_free2(&cfg);
	msleep(300);

	/* GRE keepalive, each from its own source port. */
	static const uint8_t keepalive[] = { 0x00, 0x00, 0x88, 0xB5, 2, 0, 0, 0, 0, 1, 0, 0 };
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons(PORT);
	to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	for (int i = 0; i < SOURCES; i++) {
		sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
		sendto(s, (const char *)keepalive, sizeof(keepalive), 0, (struct sockaddr *)&to, sizeof(to));
		closesocket(s);
		if (i % 20 == 19)
			msleep(10);
	}
	msleep(1000);
	int seen = connects;
	rist_destroy(ctx);

	if (seen == 0 || seen > MAX_EXPECTED) {
		fprintf(stderr, "FAIL: %d peers created from %d sources (expected 1..%d)\n",
		        seen, SOURCES, MAX_EXPECTED);
		return 1;
	}
	printf("OK (%d peers created from %d sources)\n", seen, SOURCES);
	return 0;
}
