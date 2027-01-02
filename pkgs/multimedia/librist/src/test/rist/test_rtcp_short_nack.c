/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * A compound RTCP packet whose last record is a NACK shorter than the
 * NACK header must be ignored by a listening receiver or sender. */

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

/* Receiver report (length 1), then a bare 4-byte NACK header. */
static const uint8_t rtcp[] = {
	0x80, 201, 0x00, 0x01, 0x11, 0x22, 0x33, 0x44,
	0x80, 205, 0x00, 0x00,
};

static int send_to(uint16_t port, const uint8_t *buf, size_t len)
{
	sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons(port);
	to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	int ret = (int)sendto(s, (const char *)buf, (int)len, 0, (struct sockaddr *)&to, sizeof(to));
	closesocket(s);
	return ret == (int)len ? 0 : -1;
}

static int run(bool sender, enum rist_profile profile, uint16_t port)
{
	struct rist_ctx *ctx = NULL;
	struct rist_peer_config *cfg = NULL;
	struct rist_peer *peer = NULL;
	char url[64];
	int ret = sender ? rist_sender_create(&ctx, profile, 0, NULL)
	                 : rist_receiver_create(&ctx, profile, NULL);
	if (ret != 0) {
		fprintf(stderr, "FAIL: create (sender=%d profile=%d)\n", sender, profile);
		return 1;
	}
	snprintf(url, sizeof(url), "rist://@127.0.0.1:%u", port);
	if (rist_parse_address2(url, &cfg) != 0 || rist_peer_create(ctx, &peer, cfg) != 0 ||
	    rist_start(ctx) != 0) {
		fprintf(stderr, "FAIL: setup of %s (sender=%d profile=%d)\n", url, sender, profile);
		rist_peer_config_free2(&cfg);
		rist_destroy(ctx);
		return 1;
	}
	rist_peer_config_free2(&cfg);
	msleep(300);

	if (profile == RIST_PROFILE_SIMPLE) {
		ret = send_to(port + 1, rtcp, sizeof(rtcp));
	} else {
		/* GRE, reduced-overhead protocol type, virtual source and destination ports. */
		uint8_t pkt[8 + sizeof(rtcp)] = { 0x00, 0x00, 0x88, 0xB6, 0x07, 0xB3, 0x07, 0xB0 };
		memcpy(&pkt[8], rtcp, sizeof(rtcp));
		ret = send_to(port, pkt, sizeof(pkt));
	}
	msleep(500);
	rist_destroy(ctx);
	if (ret != 0)
		fprintf(stderr, "FAIL: send (sender=%d profile=%d)\n", sender, profile);
	return ret ? 1 : 0;
}

int main(void)
{
#ifdef _WIN32
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return 1;
#endif
	int failures = 0;
	failures += run(false, RIST_PROFILE_SIMPLE, 6570);
	failures += run(false, RIST_PROFILE_MAIN, 6574);
	failures += run(true, RIST_PROFILE_MAIN, 6582);
	if (failures == 0)
		printf("OK\n");
	return failures ? 1 : 0;
}
