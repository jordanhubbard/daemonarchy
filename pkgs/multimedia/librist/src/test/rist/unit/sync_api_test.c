// SPDX-License-Identifier: BSD-2-Clause
#include "librist/librist.h"
#include "librist/sync.h"
#include "rist-private.h"

#include <stdio.h>

static int failures;

#define CHECK(condition) do { \
	if (!(condition)) { \
		fprintf(stderr, "FAIL %s:%d: %s\n", __func__, __LINE__, #condition); \
		failures++; \
	} \
} while (0)

int main(void)
{
	const uint64_t unix_us = 1700000000123456ULL;
	uint64_t ntp = rist_sync_unix_us_to_ntp(unix_us);
	uint64_t converted = rist_sync_ntp_to_unix_us(ntp);
	CHECK(converted <= unix_us && unix_us - converted <= 1);
	CHECK(rist_sync_ntp_to_unix_us(0) == 0);

	struct rist_ctx *sender = NULL;
	CHECK(rist_sender_create(&sender, RIST_PROFILE_MAIN, 0, NULL) == 0);
	CHECK(sender != NULL);
	if (!sender)
		return 1;

	struct rist_sync_config config;
	rist_sync_config_defaults_set(&config);
	config.mode = RIST_SYNC_MODE_SENDER;
	CHECK(rist_sender_sync_config_set(sender, &config) == 0);
	CHECK(rist_sender_set_capture_ntp_rtp(sender, ntp, 27000000) == 0);
	CHECK(sender->sender_ctx->sync.capture_time_valid);
	CHECK(sender->sender_ctx->sync.capture_ntp_time == ntp);
	CHECK(sender->sender_ctx->sync.capture_rtp_time == 27000000);

	struct rist_sync_config readback;
	CHECK(rist_sender_sync_config_get(sender, &readback) == 0);
	CHECK(readback.mode == RIST_SYNC_MODE_SENDER);
	CHECK(rist_sender_set_capture_ntp(sender, ntp) == 0);
	CHECK(sender->sender_ctx->sync.capture_ntp_time == ntp);
	CHECK(rist_sender_set_capture_ntp_rtp(NULL, ntp, 0) == -1);
	CHECK(rist_destroy(sender) == 0);

	struct rist_ctx *receiver = NULL;
	CHECK(rist_receiver_create(&receiver, RIST_PROFILE_MAIN, NULL) == 0);
	CHECK(receiver != NULL);

	rist_sync_config_defaults_set(&config);
	config.mode = RIST_SYNC_MODE_RECEIVER;
	config.enabled = true;
	config.delay_us = 500000;
	config.lock_tolerance_us = 2000;
	CHECK(rist_receiver_sync_config_set(receiver, &config) == 0);
	CHECK(rist_receiver_sync_config_get(receiver, &readback) == 0);
	CHECK(readback.enabled);
	CHECK(readback.mode == RIST_SYNC_MODE_RECEIVER);
	CHECK(readback.delay_us == 500000);
	CHECK(readback.lock_tolerance_us == 2000);

	struct rist_sync_status status;
	CHECK(rist_receiver_sync_status_get(receiver, &status) == 0);
	CHECK(status.enabled);
	CHECK(status.state == RIST_SYNC_STATE_UNLOCKED);
	CHECK(status.sr_count == 0);
	CHECK(status.configured_delay_us == 500000);
	CHECK(rist_receiver_sync_status_get(NULL, &status) == -1);
	CHECK(rist_destroy(receiver) == 0);

	if (failures) {
		fprintf(stderr, "%d sync API checks failed\n", failures);
		return 1;
	}
	puts("sync API tests passed");
	return 0;
}
