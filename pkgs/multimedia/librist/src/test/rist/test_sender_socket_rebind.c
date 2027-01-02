/* librist. Copyright © 2026 SipRadius LLC.
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Sender-caller recovery from receiver silence (plaintext, shared-PSK and
 * EAP-SRP).  Mirror image of test_caller_socket_rebind.c: here it is the
 * receiver (listener) that disappears, and the sender's output peer that
 * must recover by itself.
 *
 * Before the fix, a plaintext/PSK sender caller had no recovery path:
 * try_caller_socket_rebind() returned false for it and the peer was
 * killed, staying dead until a process restart.
 *
 * Usage:
 *   test_sender_socket_rebind [psk|srp]
 *
 * Topology (single hop, in-process):
 *   receiver(listener, 127.0.0.1:PORT) <-- sender(caller, plain|psk|srp)
 *
 * Sequence:
 *   1. Spin up receiver + sender, wait for the session.
 *   2. Push a data burst and confirm the receiver decodes it.
 *   3. Snapshot the sender peer's socket fd and local port.
 *   4. Destroy the receiver.  Sender now sees silence.
 *   5. Wait > session_timeout.  The sender caller must rebind (or, for
 *      SRP, reset EAP) instead of dying.
 *   6. Re-create a receiver on the same listen port.
 *   7. Wait for the rebind + handshake to land.
 *   8. Push another burst.  PASS when the sender peer is alive,
 *      rebind_attempts > 0, the local port changed (non-SRP), and fresh
 *      data flowed end to end after recovery.
 *
 * Exit codes:
 *   0  - recovery fired and data flowed again
 *   1  - peer was killed, never rebound, or no data post-recovery
 *   2  - test setup never reached an initial data path
 *  99  - setup error
 */

#include "librist/librist.h"
#include "librist/librist_srp.h"
#include "rist-private.h"
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define SRP_USER "rebinduser"
#define SRP_PASS "rebindpass-7421"

static struct rist_logging_settings *log_settings = NULL;

static pthread_mutex_t cb_lock;
static unsigned rx_data_count;
static bool first_seen;
static bool second_seen;

static int rx_data_cb(void *arg, struct rist_data_block *b) {
	(void)arg;
	pthread_mutex_lock(&cb_lock);
	rx_data_count++;
	pthread_mutex_unlock(&cb_lock);
	rist_receiver_data_block_free2(&b);
	return 0;
}

static unsigned rx_data_snapshot(void) {
	pthread_mutex_lock(&cb_lock);
	unsigned v = rx_data_count;
	pthread_mutex_unlock(&cb_lock);
	return v;
}

static void rx_status_cb(void *arg, struct rist_peer *peer,
                         enum rist_connection_status status)
{
	(void)peer;
	bool *which = (bool *)arg;
	if (status == RIST_CONNECTION_ESTABLISHED ||
	    status == RIST_CLIENT_CONNECTED) {
		pthread_mutex_lock(&cb_lock);
		*which = true;
		pthread_mutex_unlock(&cb_lock);
	}
}

/* Send a short burst of payload from the sender. */
static void send_burst(struct rist_ctx *tx, uint32_t start, int count) {
	for (int i = 0; i < count; i++) {
		uint32_t v = start + (uint32_t)i;
		struct rist_data_block blk;
		memset(&blk, 0, sizeof(blk));
		blk.payload = &v;
		blk.payload_len = sizeof(v);
		blk.virt_src_port = 1968;
		rist_sender_data_write(tx, &blk);
		usleep(20000); /* ~50 pkt/s */
	}
}

static int log_cb(void *arg, enum rist_log_level level, const char *msg) {
	(void)arg;
	const char *tag = level <= RIST_LOG_ERROR ? "E" :
	                  level <= RIST_LOG_WARN  ? "W" :
	                  level <= RIST_LOG_INFO  ? "I" : "D";
	fprintf(stderr, "%s| %s", tag, msg);
	return 0;
}

/* Receiver listener on 127.0.0.1:port. */
static struct rist_ctx *spawn_receiver(int port, void *cb_arg, const char *crypto, bool srp) {
	struct rist_ctx *rx = NULL;
	if (rist_receiver_create(&rx, RIST_PROFILE_MAIN, log_settings) != 0)
		return NULL;
	if (rist_connection_status_callback_set(rx, rx_status_cb, cb_arg) != 0) {
		rist_destroy(rx);
		return NULL;
	}
	char url[256];
	snprintf(url, sizeof(url),
	         "rist://@127.0.0.1:%d?session-timeout=2000&keepalive-interval=500"
	         "&buffer=200%s",
	         port, crypto);
	struct rist_peer_config *pcfg = NULL;
	if (rist_parse_address2(url, (void *)&pcfg) != 0) {
		rist_destroy(rx);
		return NULL;
	}
	struct rist_peer *peer = NULL;
	if (rist_peer_create(rx, &peer, pcfg) != 0) {
		free(pcfg);
		rist_destroy(rx);
		return NULL;
	}
	free(pcfg);
	/* Listener side is the SRP authenticator. */
	if (srp && rist_enable_eap_srp_2(peer, SRP_USER, SRP_PASS, NULL, NULL) != 0) {
		rist_destroy(rx);
		return NULL;
	}
	if (rist_receiver_data_callback_set2(rx, rx_data_cb, NULL) != 0) {
		rist_destroy(rx);
		return NULL;
	}
	if (rist_start(rx) != 0) {
		rist_destroy(rx);
		return NULL;
	}
	return rx;
}

int main(int argc, char *argv[]) {
	bool use_psk = (argc > 1 && strcmp(argv[1], "psk") == 0);
	bool use_srp = (argc > 1 && strcmp(argv[1], "srp") == 0);
	const char *crypto_suffix = use_psk ? "&secret=testkey1234&aes-type=128" : "";
	const int listen_port = use_psk ? 22101 : use_srp ? 22102 : 22100;
	/* SRP needs a full re-handshake after the restart, so give the
	 * handshake and reconnect windows more slack than plaintext/PSK. */
	const unsigned handshake_wait = use_srp ? 5000000 : 2000000;
	const unsigned reconnect_wait = use_srp ? 6000000 : 4000000;
	pthread_mutex_init(&cb_lock, NULL);

	if (rist_logging_set(&log_settings, RIST_LOG_INFO, log_cb,
	                     NULL, NULL, stderr) != 0) {
		fprintf(stderr, "logging setup failed\n");
		return 99;
	}

	fprintf(stderr, "== mode: %s ==\n",
	        use_psk ? "PSK encrypted" : use_srp ? "SRP authenticated" : "plaintext");

	/* first receiver listener */
	fprintf(stderr, "== spawning first receiver on :%d ==\n", listen_port);
	struct rist_ctx *rx1 = spawn_receiver(listen_port, &first_seen, crypto_suffix, use_srp);
	if (!rx1) {
		fprintf(stderr, "receiver create failed\n");
		return 99;
	}
	usleep(200000);

	/* sender caller, no local-port pin, short session_timeout */
	fprintf(stderr, "== spawning sender caller ==\n");
	struct rist_ctx *tx = NULL;
	if (rist_sender_create(&tx, RIST_PROFILE_MAIN, 0, log_settings) != 0) {
		rist_destroy(rx1);
		return 99;
	}
	char tx_url[256];
	snprintf(tx_url, sizeof(tx_url),
	         "rist://127.0.0.1:%d?session-timeout=2000&keepalive-interval=500"
	         "&buffer=200&cname=rebind-sender%s",
	         listen_port, crypto_suffix);
	struct rist_peer_config *tx_pcfg = NULL;
	if (rist_parse_address2(tx_url, (void *)&tx_pcfg) != 0) {
		rist_destroy(tx); rist_destroy(rx1);
		return 99;
	}
	struct rist_peer *tx_peer = NULL;
	if (rist_peer_create(tx, &tx_peer, tx_pcfg) != 0) {
		free(tx_pcfg); rist_destroy(tx); rist_destroy(rx1);
		return 99;
	}
	free(tx_pcfg);
	/* Caller side is the SRP authenticatee. */
	if (use_srp && rist_enable_eap_srp_2(tx_peer, SRP_USER, SRP_PASS, NULL, NULL) != 0) {
		fprintf(stderr, "tx SRP enable failed\n");
		rist_destroy(tx); rist_destroy(rx1);
		return 99;
	}
	if (rist_start(tx) != 0) {
		fprintf(stderr, "tx start failed\n");
		rist_destroy(tx); rist_destroy(rx1);
		return 99;
	}

	/* wait for the session, then prove the data path works */
	usleep(handshake_wait);
	int original_sd = tx_peer->sd;
	uint16_t original_port = tx_peer->local_port;
	fprintf(stderr, "== session up: sender peer sd=%d local_port=%u ==\n",
	        original_sd, (unsigned)original_port);

	send_burst(tx, 0, 25);
	usleep(1000000); /* let the receiver buffer (200ms) drain to the cb */
	if (rx_data_snapshot() == 0) {
		fprintf(stderr, "INDETERMINATE: no data received before the outage; "
		                "test setup is broken.\n");
		rist_destroy(tx); rist_destroy(rx1);
		free(log_settings);
		return 2;
	}

	/* destroy the receiver: sender now sees silence */
	fprintf(stderr, "== destroying first receiver, waiting for silence "
	                "(> session_timeout) ==\n");
	rist_destroy(rx1);
	usleep(5000000); /* > 2 * session_timeout so the sender's timeout
	                  * check and the rebind both ran. */

	bool dead_now = tx_peer->dead;
	uint32_t rebinds = tx_peer->rebind_attempts;
	int sd_now = tx_peer->sd;
	uint16_t port_now = tx_peer->local_port;
	fprintf(stderr, "== after silence window: rebind_attempts=%"PRIu32
	                ", dead=%d, sd=%d (was %d), local_port=%u (was %u) ==\n",
	        rebinds, dead_now, sd_now, original_sd,
	        (unsigned)port_now, (unsigned)original_port);

	if (rebinds == 0) {
		fprintf(stderr, "FAIL: recovery never fired; rebind_attempts is 0. "
		                "The peer was killed and will stay dead until a "
		                "process restart.\n");
		rist_destroy(tx);
		free(log_settings);
		return 1;
	}
	if (dead_now) {
		fprintf(stderr, "FAIL: sender peer was killed; the rebind should "
		                "have kept it alive across the silence.\n");
		rist_destroy(tx);
		free(log_settings);
		return 1;
	}
	/* SRP sender legs reset EAP on the existing socket and keep their
	 * local port; plaintext/PSK legs must actually re-bind. */
	if (!use_srp && port_now == original_port) {
		fprintf(stderr, "FAIL: local port did not change; rebind did "
		                "not actually re-bind the socket.\n");
		rist_destroy(tx);
		free(log_settings);
		return 1;
	}

	/* bring the receiver back up; expect the recovered caller to find it */
	fprintf(stderr, "== bringing a new receiver up on :%d ==\n", listen_port);
	struct rist_ctx *rx2 = spawn_receiver(listen_port, &second_seen, crypto_suffix, use_srp);
	if (!rx2) {
		fprintf(stderr, "second receiver create failed\n");
		rist_destroy(tx);
		return 99;
	}

	/* give the next keepalive + (re-)handshake time to land */
	usleep(reconnect_wait);

	unsigned data_before = rx_data_snapshot();
	send_burst(tx, 1000, 50);
	usleep(1200000); /* > buffer so post-recovery payload reaches the cb */
	unsigned data_after = rx_data_snapshot();
	uint32_t rebinds_after = tx_peer->rebind_attempts;

	pthread_mutex_lock(&cb_lock);
	bool second = second_seen;
	pthread_mutex_unlock(&cb_lock);

	rist_destroy(rx2);
	rist_destroy(tx);
	free(log_settings);

	if (data_after <= data_before) {
		fprintf(stderr, "FAIL: caller recovered but no data flowed after "
		                "recovery (before=%u after=%u).\n",
		        data_before, data_after);
		return 1;
	}

	if (!second)
		fprintf(stderr, "note: receiver-side reconnect callback did not fire, "
		                "but data flow confirms recovery.\n");

	if (rebinds_after != 0) {
		fprintf(stderr, "WARN: rebind_attempts did not reset after "
		                "reconnect (=%"PRIu32").\n", rebinds_after);
	}

	fprintf(stderr, "PASS: sender caller recovered from local_port %u to %u "
	                "after %"PRIu32" attempt(s) and %u data blocks flowed "
	                "after recovery without operator intervention.\n",
	        (unsigned)original_port, (unsigned)port_now, rebinds,
	        data_after - data_before);
	return 0;
}
