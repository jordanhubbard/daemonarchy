/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * Drives two EAP-SRP contexts against each other in memory. eap.c is
 * compiled into this file so its state is reachable; the transport, clock
 * and key slots are stubbed. */

#include "config.h"
#include "src/proto/eap.c"

#include <stdarg.h>
#include <stdio.h>

#define QLEN 8
#define STEP_MS 300

struct pkt {
	uint8_t buf[1600];
	size_t len;
};

struct side {
	struct rist_peer peer;
	struct pkt out[QLEN];
	int count;
	int rx_installs;
	int session_key_installs;
};

static struct side client, server;
static struct rist_common_ctx *cctx;
static uint64_t now_ntp;
static int failures;

/* Return false to drop the packet in transit. */
static bool (*hook)(bool from_client, uint8_t *buf, size_t *len);
static struct pkt saved[4];
static int saved_count;
static int naks_from_server;
static int challenges_from_server;

#define CHECK(cond) do { \
	if (!(cond)) { \
		fprintf(stderr, "FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
		failures++; \
	} \
} while (0)

static struct side *side_of(struct rist_peer *p)
{
	return p == &client.peer ? &client : &server;
}

/* Stubs for what eap.c needs from the rest of the library. */
void rist_log_priv2(struct rist_logging_settings *s, enum rist_log_level level, const char *format, ...)
{
	(void)s; (void)level; (void)format;
}

void rist_log_priv3(enum rist_log_level level, const char *format, ...)
{
	(void)level; (void)format;
}

void rist_log(struct rist_logging_settings *s, enum rist_log_level level, const char *format, ...)
{
	(void)s; (void)level; (void)format;
}

uint64_t timestampNTP_u64(void)
{
	return now_ntp;
}

struct rist_common_ctx *get_cctx(struct rist_peer *peer)
{
	(void)peer;
	return cctx;
}

int _librist_crypto_random_u32(uint32_t *out)
{
	*out = 0x10000000;
	return 0;
}

void _librist_crypto_aes_ctr(const uint8_t key[], int key_size, uint8_t iv[], const uint8_t inbuf[], uint8_t outbuf[], size_t payload_len)
{
	(void)key; (void)key_size; (void)iv;
	memmove(outbuf, inbuf, payload_len);
}

ssize_t _librist_proto_gre_send_data(struct rist_peer *p, uint8_t payload_type, uint16_t proto, uint8_t *payload, size_t payload_len, uint16_t src_port, uint16_t dst_port, uint8_t gre_version)
{
	(void)payload_type; (void)proto; (void)src_port; (void)dst_port; (void)gre_version;
	struct side *s = side_of(p);
	if (s->count == QLEN || payload_len > sizeof(s->out[0].buf))
		return -1;
	memcpy(s->out[s->count].buf, payload, payload_len);
	s->out[s->count].len = payload_len;
	s->count++;
	return (ssize_t)payload_len;
}

ssize_t rist_transport_sendto(struct rist_peer *peer, const void *buf, size_t len, int flags)
{
	(void)peer; (void)buf; (void)flags;
	return (ssize_t)len;
}

int librist_peer_update_rx_passphrase(struct rist_peer *peer, const uint8_t *passphrase, size_t passphrase_len, bool immediate)
{
	(void)passphrase; (void)immediate;
	side_of(peer)->rx_installs++;
	if (passphrase_len == 32)
		side_of(peer)->session_key_installs++;
	return 0;
}

void librist_peer_update_tx_passphrase(struct rist_peer *peer, const uint8_t *passphrase, size_t passphrase_len, bool immediate)
{
	(void)peer; (void)passphrase; (void)passphrase_len; (void)immediate;
}

void librist_peer_get_current_tx_passphrase(struct rist_peer *peer, const uint8_t **passphrase, size_t *passphrase_len)
{
	(void)peer;
	*passphrase = (const uint8_t *)"stream-passphrase";
	*passphrase_len = 17;
}

static bool is_srp(const uint8_t *buf, size_t len, uint8_t code, uint8_t subtype)
{
	return len >= 10 && buf[1] == EAPOL_TYPE_EAP && buf[4] == code &&
		buf[8] == EAP_TYPE_SRP_SHA1 && buf[9] == subtype;
}

static bool is_nak(const uint8_t *buf, size_t len)
{
	return len >= 10 && buf[1] == EAPOL_TYPE_EAP && buf[4] == EAP_CODE_RESPONSE &&
		buf[8] == EAP_TYPE_NAK && buf[9] == EAP_TYPE_SRP_SHA1;
}

static bool pop(struct side *s, struct pkt *p)
{
	if (s->count == 0)
		return false;
	*p = s->out[0];
	memmove(&s->out[0], &s->out[1], sizeof(s->out[0]) * (QLEN - 1));
	s->count--;
	return true;
}

static void deliver(struct side *to, const struct pkt *p)
{
	struct pkt copy = *p;
	now_ntp += (uint64_t)STEP_MS * RIST_CLOCK;
	eap_process_eapol(to->peer.eap_ctx, copy.buf, copy.len);
}

static void pump(void)
{
	struct pkt p;
	for (int i = 0; i < 200 && (client.count || server.count); i++) {
		if (pop(&client, &p)) {
			if (!hook || hook(true, p.buf, &p.len))
				deliver(&server, &p);
		}
		if (pop(&server, &p)) {
			if (is_nak(p.buf, p.len))
				naks_from_server++;
			if (is_srp(p.buf, p.len, EAP_CODE_REQUEST, EAP_SRP_SUBTYPE_CHALLENGE))
				challenges_from_server++;
			if (!hook || hook(false, p.buf, &p.len))
				deliver(&client, &p);
		}
	}
}

static void teardown(void)
{
	eap_delete_ctx(&client.peer.eap_ctx);
	eap_delete_ctx(&server.peer.eap_ctx);
}

static int client_allow_v3;

static void setup(bool passphrase, int server_allow_v3, const char *client_user)
{
	memset(&client, 0, sizeof(client));
	memset(&server, 0, sizeof(server));
	hook = NULL;
	saved_count = 0;
	naks_from_server = 0;
	challenges_from_server = 0;
	now_ntp = (uint64_t)1000000 * RIST_CLOCK;
	cctx->profile = RIST_PROFILE_MAIN;
	server.peer.listening = true;
	server.peer.config.eap_allow_v3 = server_allow_v3;
	client.peer.config.eap_allow_v3 = client_allow_v3;
	client.peer.key_tx.password_len = server.peer.key_tx.password_len = passphrase ? 17 : 0;
	CHECK(rist_enable_eap_srp_2(&server.peer, "user", "secretpw", NULL, NULL) == 0);
	CHECK(rist_enable_eap_srp_2(&client.peer, client_user, "secretpw", NULL, NULL) == 0);
}

static bool authenticated(struct side *s)
{
	return s->peer.eap_ctx->authentication_state == EAP_AUTH_STATE_SUCCESS;
}

static bool save_passphrase_response(bool from_client, uint8_t *buf, size_t *len)
{
	if (from_client && saved_count < 4 &&
	    is_srp(buf, *len, EAP_CODE_RESPONSE, EAP_SRP_SUBTYPE_PASSWORD_REQUEST_RESPONSE)) {
		memcpy(saved[saved_count].buf, buf, *len);
		saved[saved_count].len = *len;
		saved_count++;
	}
	return true;
}

static void test_v4_handshake_and_replay(void)
{
	setup(true, 0, "user");
	hook = save_passphrase_response;
	pump();
	CHECK(authenticated(&client) && authenticated(&server));
	CHECK(naks_from_server == 0);

	rist_eap_send_passphrase(client.peer.eap_ctx, "first-passphrase");
	pump();
	CHECK(server.rx_installs == 1);
	rist_eap_send_passphrase(client.peer.eap_ctx, "second-passphrase");
	pump();
	CHECK(server.rx_installs == 2);
	CHECK(saved_count == 2);
	if (saved_count == 2) {
		CHECK(saved[0].buf[0] == 4);
		/* An older nonce is refused without an answer. */
		deliver(&server, &saved[0]);
		CHECK(server.rx_installs == 2);
		CHECK(server.count == 0);
		/* The current one is the retransmit: acknowledged, not reinstalled. */
		deliver(&server, &saved[1]);
		CHECK(server.rx_installs == 2);
		CHECK(server.count == 1 && server.out[0].buf[4] == EAP_CODE_SUCCESS);
	}
	teardown();
}

static bool corrupt_passphrase_response(bool from_client, uint8_t *buf, size_t *len)
{
	if (from_client && is_srp(buf, *len, EAP_CODE_RESPONSE, EAP_SRP_SUBTYPE_PASSWORD_REQUEST_RESPONSE))
		buf[*len - 1] ^= 0x01;
	return save_passphrase_response(from_client, buf, len);
}

static void test_tag_failures_are_bounded(void)
{
	setup(true, 0, "user");
	pump();
	CHECK(authenticated(&client) && authenticated(&server));

	hook = corrupt_passphrase_response;
	CHECK(eap_request_passphrase(server.peer.eap_ctx, true) == 0);
	pump();
	CHECK(saved_count == 1);
	CHECK(server.rx_installs == 0);
	CHECK(server.peer.eap_ctx->passphrase_request_timer != 0);
	for (int i = 0; saved_count == 1 && i < EAP_AUTH_TIMEOUT_RETRY_MAX; i++)
		deliver(&server, &saved[0]);
	CHECK(server.peer.eap_ctx->passphrase_request_timer == 0);
	CHECK(server.rx_installs == 0);
	CHECK(server.count == 0);
	teardown();
}

static void test_nak_for_unsupported_method(void)
{
	setup(true, 0, "user");
	client.count = 0;
	struct pkt p = { .len = 10, .buf = { 4, EAPOL_TYPE_EAP, 0, 6,
		EAP_CODE_REQUEST, 9, 0, 6, EAP_TYPE_MD5_CHALLENGE, 0 } };
	deliver(&client, &p);
	CHECK(client.count == 1);
	CHECK(is_nak(client.out[0].buf, client.out[0].len));
	CHECK(client.out[0].buf[5] == 9);
	teardown();
}

static bool set_session_key_flag(bool from_client, uint8_t *buf, size_t *len)
{
	if (from_client && *len >= 14 &&
	    is_srp(buf, *len, EAP_CODE_RESPONSE, EAP_SRP_SYPTYPE_CLIENT_VALIDATOR))
		buf[13] |= 0x01;
	return true;
}

static void test_nak_for_session_key_flag(void)
{
	setup(true, 0, "user");
	hook = set_session_key_flag;
	pump();
	CHECK(naks_from_server >= 1);
	CHECK(!authenticated(&server));
	CHECK(server.rx_installs == 0);
	teardown();
}

static void test_version_3_refused(void)
{
	struct pkt start3 = { .len = 4, .buf = { 3, EAPOL_TYPE_START, 0, 0 } };
	struct pkt start4 = { .len = 4, .buf = { 4, EAPOL_TYPE_START, 0, 0 } };

	setup(true, 0, "user");
	CHECK(client.count == 1 && client.out[0].buf[0] == 4);
	deliver(&server, &start3);
	CHECK(server.count == 0);
	deliver(&server, &start4);
	CHECK(server.count == 1 && server.out[0].buf[0] == 4);
	teardown();

#if HAVE_EAP_V3
	setup(true, 1, "user");
	deliver(&server, &start3);
	CHECK(server.count == 1);
	teardown();
#endif
}

#if HAVE_EAP_V3
static bool set_session_key_flag_both(bool from_client, uint8_t *buf, size_t *len)
{
	if (*len >= 14 &&
	    (is_srp(buf, *len, EAP_CODE_RESPONSE, EAP_SRP_SYPTYPE_CLIENT_VALIDATOR) ||
	     is_srp(buf, *len, EAP_CODE_REQUEST, EAP_SRP_SUBTYPE_SERVER_VALIDATOR)))
		buf[13] |= 0x01;
	(void)from_client;
	return true;
}

/* The flag is outside the SRP proof: a peer holding a passphrase ignores it. */
static void test_session_key_flag_ignored_with_passphrase(void)
{
	client_allow_v3 = 1;
	setup(true, 1, "user");
	client_allow_v3 = 0;
	hook = set_session_key_flag_both;
	pump();
	CHECK(authenticated(&client) && authenticated(&server));
	CHECK(client.session_key_installs == 0);
	CHECK(server.session_key_installs == 0);
	teardown();
}

static bool all_version_3 = true;

static bool watch_version(bool from_client, uint8_t *buf, size_t *len)
{
	(void)from_client; (void)len;
	if (buf[0] != 3)
		all_version_3 = false;
	return true;
}

static void test_no_passphrase_stays_on_version_3(void)
{
	setup(false, 0, "user");
	hook = watch_version;
	pump();
	CHECK(authenticated(&client) && authenticated(&server));
	CHECK(all_version_3);
	CHECK(client.rx_installs >= 1);
	CHECK(client.session_key_installs >= 1);
	teardown();
}
#endif

static void test_unknown_user_is_challenged(void)
{
	setup(true, 0, "nobody");
	pump();
	CHECK(challenges_from_server >= 1);
	CHECK(!authenticated(&client) && !authenticated(&server));
	teardown();
}

int main(void)
{
	cctx = calloc(1, sizeof(*cctx));
	if (!cctx)
		return 1;

	test_v4_handshake_and_replay();
	test_tag_failures_are_bounded();
	test_nak_for_unsupported_method();
	test_nak_for_session_key_flag();
	test_version_3_refused();
#if HAVE_EAP_V3
	test_session_key_flag_ignored_with_passphrase();
	test_no_passphrase_stays_on_version_3();
#endif
	test_unknown_user_is_challenged();

	free(cctx);
	if (failures == 0) {
		printf("OK\n");
		return 0;
	}
	fprintf(stderr, "Total failures: %d\n", failures);
	return 1;
}
