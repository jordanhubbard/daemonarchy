/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * A listener must not answer a source that has not completed the handshake
 * with more datagrams than that source sent. */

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
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#define msleep(ms) usleep((ms) * 1000)
#define closesocket close
typedef int sock_t;
#endif

#define LISTEN_SECONDS 4

/* Sends one keepalive and counts the datagrams that come back. */
static int probe(int sender, int port)
{
	struct rist_ctx *ctx = NULL;
	struct rist_peer_config *cfg = NULL;
	struct rist_peer *peer = NULL;
	char url[64];
	snprintf(url, sizeof(url), "rist://@127.0.0.1:%d", port);
	int rc = sender ? rist_sender_create(&ctx, RIST_PROFILE_MAIN, 0, NULL)
	                : rist_receiver_create(&ctx, RIST_PROFILE_MAIN, NULL);
	if (rc != 0 || rist_parse_address2(url, &cfg) != 0 ||
	    rist_peer_create(ctx, &peer, cfg) != 0 || rist_start(ctx) != 0) {
		fprintf(stderr, "FAIL: setup (sender=%d)\n", sender);
		return -1;
	}
	rist_peer_config_free2(&cfg);
	msleep(300);

	static const uint8_t keepalive[] = { 0x00, 0x00, 0x88, 0xB5, 2, 0, 0, 0, 0, 1, 0, 0 };
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons((uint16_t)port);
	to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
	sendto(s, (const char *)keepalive, sizeof(keepalive), 0, (struct sockaddr *)&to, sizeof(to));

	int replies = 0;
	for (int i = 0; i < LISTEN_SECONDS * 10; i++) {
		fd_set fds;
		struct timeval tv = { 0, 100000 };
		FD_ZERO(&fds);
		FD_SET(s, &fds);
		while (select((int)s + 1, &fds, NULL, NULL, &tv) > 0) {
			char buf[2048];
			if (recv(s, buf, sizeof(buf), 0) > 0)
				replies++;
			tv.tv_sec = 0;
			tv.tv_usec = 0;
			FD_ZERO(&fds);
			FD_SET(s, &fds);
		}
	}
	closesocket(s);
	rist_destroy(ctx);
	return replies;
}

int main(void)
{
#ifdef _WIN32
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return 1;
#endif
	int failed = 0;
	for (int sender = 0; sender <= 1; sender++) {
		int replies = probe(sender, 6594 + 4 * sender);
		printf("%s: %d datagrams back for 1 sent\n", sender ? "sender" : "receiver", replies);
		if (replies < 0 || replies > 1)
			failed = 1;
	}
	if (failed) {
		fprintf(stderr, "FAIL\n");
		return 1;
	}
	printf("OK\n");
	return 0;
}
