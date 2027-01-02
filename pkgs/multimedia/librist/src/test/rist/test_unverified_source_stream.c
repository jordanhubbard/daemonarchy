/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * A listening sender with no key and no SRP sends its stream only to a
 * source that returned a value the sender sent to it.
 *
 * Modes: silent (never answers), wrong (answers with altered values),
 *        echo (answers echo requests), report (answers sender reports). */

#include "librist/librist.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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

#define PAYLOAD 1316
#define SECONDS 3

enum mode { SILENT, WRONG, ECHO, REPORT };

/* GRE (reduced header, RTCP), virtual ports 1971 -> 1968, then RR + SDES. */
static const uint8_t hello[] = {
	0x00, 0x00, 0x88, 0xB6, 0x07, 0xB3, 0x07, 0xB0,
	0x80, 201, 0x00, 0x01, 0x11, 0x22, 0x33, 0x44,
	0x81, 202, 0x00, 0x03, 0x11, 0x22, 0x33, 0x44,
	0x01, 0x04, 't', 'e', 's', 't', 0x00, 0x00,
};

/* Offset of the RTP or RTCP packet behind the GRE and reduced headers. */
static int inner_offset(const uint8_t *buf)
{
	int off = 4;
	if (buf[0] & 0x80) off += 4;
	if (buf[0] & 0x20) off += 4;
	if (buf[0] & 0x10) off += 4;
	return off + 4;
}

/* Answers the echo request or sender report in one datagram from the sender. */
static void answer(sock_t s, const struct sockaddr_in *to, enum mode mode, const uint8_t *buf, int n)
{
	if (n < 8)
		return;
	int off = inner_offset(buf);
	while (off + 4 <= n) {
		const uint8_t *r = buf + off;
		int len = 4 * (((r[2] << 8) | r[3]) + 1);
		if (off + len > n)
			return;
		uint8_t out[sizeof(hello) + 32];
		size_t out_len = 0;
		memcpy(out, hello, sizeof(hello));
		uint8_t *rec = out + sizeof(hello);
		if ((mode == ECHO || mode == WRONG) && r[1] == 204 && (r[0] & 0x1f) == 2 && len >= 24) {
			memcpy(rec, r, 24);
			rec[0] = 0x83;
			if (mode == WRONG)
				rec[19] ^= 0x01;
			out_len = sizeof(hello) + 24;
		} else if ((mode == REPORT || mode == WRONG) && r[1] == 200 && len >= 28) {
			memset(rec, 0, 32);
			rec[0] = 0x81;
			rec[1] = 201;
			rec[3] = 7;
			memcpy(rec + 4, hello + 12, 4);
			memcpy(rec + 8, r + 4, 4);
			/* lsr: middle 32 bits of the report's NTP timestamp */
			memcpy(rec + 24, r + 10, 4);
			if (mode == WRONG)
				rec[27] ^= 0x01;
			out_len = sizeof(hello) + 32;
		}
		if (out_len)
			sendto(s, (const char *)out, (int)out_len, 0, (const struct sockaddr *)to, sizeof(*to));
		off += len;
	}
}

static int drain(sock_t s, const struct sockaddr_in *to, enum mode mode, int *others, int *large)
{
	int data = 0;
	for (;;) {
		fd_set fds;
		struct timeval tv = { 0, 0 };
		uint8_t buf[2048];
		FD_ZERO(&fds);
		FD_SET(s, &fds);
		if (select((int)s + 1, &fds, NULL, NULL, &tv) <= 0)
			break;
		int n = (int)recv(s, (char *)buf, sizeof(buf), 0);
		if (n <= 0)
			break;
		/* RTP payload type 33 (MPEG-TS) is the stream; RTCP types are 200 and up */
		if (n >= 16 && inner_offset(buf) + 2 <= n && (buf[inner_offset(buf) + 1] & 0x7f) == 33) {
			data++;
		} else {
			(*others)++;
			if (n >= PAYLOAD)
				(*large)++;
			if (mode != SILENT)
				answer(s, to, mode, buf, n);
		}
	}
	return data;
}

int main(int argc, char *argv[])
{
	if (argc != 4) {
		fprintf(stderr, "usage: %s silent|wrong|echo|report port profile\n", argv[0]);
		return 99;
	}
	enum mode mode = !strcmp(argv[1], "silent") ? SILENT : !strcmp(argv[1], "wrong") ? WRONG :
		!strcmp(argv[1], "echo") ? ECHO : REPORT;
	int port = atoi(argv[2]);
	enum rist_profile profile = atoi(argv[3]) == 2 ? RIST_PROFILE_ADVANCED : RIST_PROFILE_MAIN;
#ifdef _WIN32
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return 1;
#endif
	struct rist_ctx *ctx = NULL;
	struct rist_logging_settings *log = NULL;
	struct rist_peer_config *cfg = NULL;
	struct rist_peer *peer = NULL;
	char url[64];
	snprintf(url, sizeof(url), "rist://@127.0.0.1:%d", port);
	if (rist_logging_set(&log, RIST_LOG_INFO, NULL, NULL, NULL, stderr) != 0 ||
	    rist_sender_create(&ctx, profile, 0, log) != 0 ||
	    rist_parse_address2(url, &cfg) != 0 || rist_peer_create(ctx, &peer, cfg) != 0 ||
	    rist_start(ctx) != 0) {
		fprintf(stderr, "FAIL: sender setup\n");
		return 1;
	}
	rist_peer_config_free2(&cfg);
	msleep(300);

	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons((uint16_t)port);
	to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sock_t s = socket(AF_INET, SOCK_DGRAM, 0);

	static uint8_t payload[PAYLOAD];
	payload[0] = 0x47;
	int data = 0, others = 0, large = 0;
	for (int i = 0; i < SECONDS * 100; i++) {
		if (i % 50 == 0)
			sendto(s, (const char *)hello, sizeof(hello), 0, (struct sockaddr *)&to, sizeof(to));
		struct rist_data_block block;
		memset(&block, 0, sizeof(block));
		block.payload = payload;
		block.payload_len = sizeof(payload);
		rist_sender_data_write(ctx, &block);
		msleep(10);
		data += drain(s, &to, mode, &others, &large);
	}
	closesocket(s);
	rist_destroy(ctx);
	rist_logging_settings_free2(&log);

	printf("mode %s: stream datagrams received: %d, other datagrams: %d (%d of stream size)\n",
	       argv[1], data, others, large);
	if (others == 0) {
		fprintf(stderr, "FAIL: the sender never replied, so the test proved nothing\n");
		return 1;
	}
	bool expect_stream = (mode == ECHO || mode == REPORT);
	if (expect_stream && data == 0) {
		fprintf(stderr, "FAIL: no stream for a source that returned what it was sent\n");
		return 1;
	}
	if (!expect_stream && data > 0) {
		fprintf(stderr, "FAIL: the stream was sent to a source that returned nothing it was sent\n");
		return 1;
	}
	printf("OK\n");
	return 0;
}
