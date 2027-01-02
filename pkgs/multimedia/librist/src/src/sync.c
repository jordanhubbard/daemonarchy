/* librist. Copyright (c) 2026 SipRadius LLC / SipMX LLC. All rights reserved.
 * Author: Sergio Ammirata, Ph.D. <sergio@ammirata.net>
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * VSF TR-06-4 Part 4: RIST Decoder Synchronization
 */

#include "rist-private.h"
#include "librist/sync.h"
#include "proto/rist_time.h"
#include <string.h>

/* NTP epoch offset from Unix epoch (70 years in seconds) */
#define NTP_UNIX_OFFSET 2208988800ULL

/*
 * ============================================================================
 * UTILITY FUNCTIONS
 * ============================================================================
 */

uint64_t rist_sync_get_ntp_time(void) {
    return timestampNTP_RTC_u64();
}

uint64_t rist_sync_ntp_to_unix_us(uint64_t ntp_time) {
    /* NTP time: upper 32 bits = seconds since 1900, lower 32 bits = fraction */
    uint32_t ntp_sec = (uint32_t)(ntp_time >> 32);
    uint32_t ntp_frac = (uint32_t)(ntp_time & 0xFFFFFFFF);

    /* Convert to Unix time (subtract 70 years) */
    if (ntp_sec < NTP_UNIX_OFFSET) {
        return 0; /* Before Unix epoch */
    }
    uint64_t unix_sec = ntp_sec - NTP_UNIX_OFFSET;

    /* Convert fractional part to microseconds */
    /* frac / 2^32 * 1000000 = frac * 1000000 / 2^32 */
    uint64_t unix_usec = ((uint64_t)ntp_frac * 1000000ULL) >> 32;

    return unix_sec * 1000000ULL + unix_usec;
}

uint64_t rist_sync_unix_us_to_ntp(uint64_t unix_us) {
    uint64_t unix_sec = unix_us / 1000000ULL;
    uint64_t unix_usec = unix_us % 1000000ULL;

    /* Convert to NTP seconds (add 70 years) */
    uint32_t ntp_sec = (uint32_t)(unix_sec + NTP_UNIX_OFFSET);

    /* Convert microseconds to NTP fraction */
    /* usec / 1000000 * 2^32 = usec * 2^32 / 1000000 */
    uint32_t ntp_frac = (uint32_t)((unix_usec << 32) / 1000000ULL);

    return ((uint64_t)ntp_sec << 32) | ntp_frac;
}

uint64_t rist_sync_calculate_delay(const uint64_t *rtt_us, size_t count,
                                   uint32_t buffer_size_ms, uint64_t margin_us) {
    if (!rtt_us || count == 0) {
        return RIST_SYNC_DEFAULT_DELAY_US;
    }

    /* Find maximum RTT */
    uint64_t max_rtt = 0;
    for (size_t i = 0; i < count; i++) {
        if (rtt_us[i] > max_rtt) {
            max_rtt = rtt_us[i];
        }
    }

    /* Calculate recommended delay */
    uint64_t delay = max_rtt + ((uint64_t)buffer_size_ms * 1000ULL) + margin_us;

    /* Clamp to valid range */
    if (delay < RIST_SYNC_MIN_DELAY_US) {
        delay = RIST_SYNC_MIN_DELAY_US;
    } else if (delay > RIST_SYNC_MAX_DELAY_US) {
        delay = RIST_SYNC_MAX_DELAY_US;
    }

    return delay;
}

/*
 * ============================================================================
 * SENDER API
 * ============================================================================
 */

int rist_sender_sync_config_set(struct rist_ctx *ctx, const struct rist_sync_config *config) {
    if (!ctx || ctx->mode != RIST_SENDER_MODE || !ctx->sender_ctx || !config) {
        return -1;
    }

    struct rist_sender *sender = ctx->sender_ctx;

    pthread_mutex_lock(&sender->sync.mutex);
    sender->sync.mode = config->mode;
    sender->sync.capture_time_valid = false;
    pthread_mutex_unlock(&sender->sync.mutex);

    return 0;
}

int rist_sender_sync_config_get(struct rist_ctx *ctx, struct rist_sync_config *config) {
    if (!ctx || ctx->mode != RIST_SENDER_MODE || !ctx->sender_ctx || !config) {
        return -1;
    }

    struct rist_sender *sender = ctx->sender_ctx;

    rist_sync_config_defaults_set(config);

    pthread_mutex_lock(&sender->sync.mutex);
    config->mode = sender->sync.mode;
    pthread_mutex_unlock(&sender->sync.mutex);

    return 0;
}

int rist_sender_set_capture_ntp(struct rist_ctx *ctx, uint64_t ntp_time) {
    if (!ctx || ctx->mode != RIST_SENDER_MODE || !ctx->sender_ctx) {
        return -1;
    }

    struct rist_sender *sender = ctx->sender_ctx;

    pthread_mutex_lock(&sender->sync.mutex);
    if (sender->sync.mode == RIST_SYNC_MODE_SENDER) {
        sender->sync.capture_ntp_time = ntp_time;
        sender->sync.capture_time_valid = true;
        /* RTP time will be set when the frame is actually sent */
    }
    pthread_mutex_unlock(&sender->sync.mutex);

    return 0;
}

int rist_sender_set_capture_ntp_rtp(struct rist_ctx *ctx, uint64_t ntp_time, uint32_t rtp_time) {
    if (!ctx || ctx->mode != RIST_SENDER_MODE || !ctx->sender_ctx) {
        return -1;
    }

    struct rist_sender *sender = ctx->sender_ctx;

    pthread_mutex_lock(&sender->sync.mutex);
    if (sender->sync.mode == RIST_SYNC_MODE_SENDER) {
        sender->sync.capture_ntp_time = ntp_time;
        sender->sync.capture_rtp_time = rtp_time;
        sender->sync.capture_time_valid = true;
    }
    pthread_mutex_unlock(&sender->sync.mutex);

    return 0;
}

/*
 * ============================================================================
 * RECEIVER API
 * ============================================================================
 */

int rist_receiver_sync_config_set(struct rist_ctx *ctx, const struct rist_sync_config *config) {
    if (!ctx || ctx->mode != RIST_RECEIVER_MODE || !ctx->receiver_ctx || !config) {
        return -1;
    }

    struct rist_receiver *receiver = ctx->receiver_ctx;

    /* Validate delay */
    uint64_t delay = config->delay_us;
    if (delay < RIST_SYNC_MIN_DELAY_US) {
        delay = RIST_SYNC_MIN_DELAY_US;
    } else if (delay > RIST_SYNC_MAX_DELAY_US) {
        delay = RIST_SYNC_MAX_DELAY_US;
    }

    pthread_mutex_lock(&receiver->sync.mutex);
    receiver->sync.mode = config->mode;
    receiver->sync.enabled = config->enabled && (config->mode == RIST_SYNC_MODE_RECEIVER);
    receiver->sync.delay_us = delay;
    receiver->sync.lock_tolerance_us = config->lock_tolerance_us > 0 ?
                                       config->lock_tolerance_us : RIST_SYNC_DEFAULT_TOLERANCE_US;

    /* Reset state when configuration changes */
    receiver->sync.state = RIST_SYNC_STATE_UNLOCKED;
    receiver->sync.current_drift_us = 0;
    receiver->sync.lock_achieved_time = 0;
    pthread_mutex_unlock(&receiver->sync.mutex);

    return 0;
}

int rist_receiver_sync_config_get(struct rist_ctx *ctx, struct rist_sync_config *config) {
    if (!ctx || ctx->mode != RIST_RECEIVER_MODE || !ctx->receiver_ctx || !config) {
        return -1;
    }

    struct rist_receiver *receiver = ctx->receiver_ctx;

    rist_sync_config_defaults_set(config);

    pthread_mutex_lock(&receiver->sync.mutex);
    config->mode = receiver->sync.mode;
    config->enabled = receiver->sync.enabled;
    config->delay_us = receiver->sync.delay_us;
    config->lock_tolerance_us = receiver->sync.lock_tolerance_us;
    pthread_mutex_unlock(&receiver->sync.mutex);

    return 0;
}

int rist_receiver_sync_status_get(struct rist_ctx *ctx, struct rist_sync_status *status) {
    if (!ctx || ctx->mode != RIST_RECEIVER_MODE || !ctx->receiver_ctx || !status) {
        return -1;
    }

    struct rist_receiver *receiver = ctx->receiver_ctx;

    memset(status, 0, sizeof(*status));

    pthread_mutex_lock(&receiver->sync.mutex);
    status->enabled = receiver->sync.enabled;
    status->state = receiver->sync.state;
    status->configured_delay_us = receiver->sync.delay_us;
    status->drift_us = receiver->sync.current_drift_us;
    status->frames_dropped = receiver->sync.frames_dropped;
    status->frames_repeated = receiver->sync.frames_repeated;
    status->last_sr_ntp_time = receiver->sync.last_sr_ntp_time;
    status->last_sr_rtp_time = receiver->sync.last_sr_rtp_time;
    status->sr_count = receiver->sync.sr_count;

    /* Calculate actual delay and time since lock */
    if (receiver->sync.state == RIST_SYNC_STATE_LOCKED && receiver->sync.lock_achieved_time > 0) {
        uint64_t now = rist_sync_get_ntp_time();
        status->time_since_lock_us = rist_sync_ntp_to_unix_us(now) -
                                     rist_sync_ntp_to_unix_us(receiver->sync.lock_achieved_time);
    }

    /* Estimate actual delay based on drift */
    status->actual_delay_us = receiver->sync.delay_us + receiver->sync.current_drift_us;

    pthread_mutex_unlock(&receiver->sync.mutex);

    return 0;
}

int rist_receiver_sync_delay_set(struct rist_ctx *ctx, uint64_t delay_us) {
    if (!ctx || ctx->mode != RIST_RECEIVER_MODE || !ctx->receiver_ctx) {
        return -1;
    }

    /* Validate delay */
    if (delay_us < RIST_SYNC_MIN_DELAY_US) {
        delay_us = RIST_SYNC_MIN_DELAY_US;
    } else if (delay_us > RIST_SYNC_MAX_DELAY_US) {
        delay_us = RIST_SYNC_MAX_DELAY_US;
    }

    struct rist_receiver *receiver = ctx->receiver_ctx;

    pthread_mutex_lock(&receiver->sync.mutex);
    receiver->sync.delay_us = delay_us;
    /* Transition to adjusting state since delay changed */
    if (receiver->sync.state == RIST_SYNC_STATE_LOCKED) {
        receiver->sync.state = RIST_SYNC_STATE_ADJUSTING;
    }
    pthread_mutex_unlock(&receiver->sync.mutex);

    return 0;
}

int rist_receiver_sync_callback_set(struct rist_ctx *ctx,
                                    rist_sync_state_callback_t callback,
                                    void *user_data) {
    if (!ctx || ctx->mode != RIST_RECEIVER_MODE || !ctx->receiver_ctx) {
        return -1;
    }

    struct rist_receiver *receiver = ctx->receiver_ctx;

    pthread_mutex_lock(&receiver->sync.mutex);
    receiver->sync.callback = callback;
    receiver->sync.callback_user_data = user_data;
    pthread_mutex_unlock(&receiver->sync.mutex);

    return 0;
}

/*
 * ============================================================================
 * INTERNAL FUNCTIONS (called from rist-common.c)
 * ============================================================================
 */

/* Initialize sender sync state */
void rist_sender_sync_init(struct rist_sender *sender) {
    if (!sender) return;

    memset(&sender->sync, 0, sizeof(sender->sync));
    sender->sync.mode = RIST_SYNC_MODE_DISABLED;
    pthread_mutex_init(&sender->sync.mutex, NULL);
}

/* Cleanup sender sync state */
void rist_sender_sync_destroy(struct rist_sender *sender) {
    if (!sender) return;

    pthread_mutex_destroy(&sender->sync.mutex);
}

/* Initialize receiver sync state */
void rist_receiver_sync_init(struct rist_receiver *receiver) {
    if (!receiver) return;

    memset(&receiver->sync, 0, sizeof(receiver->sync));
    receiver->sync.mode = RIST_SYNC_MODE_DISABLED;
    receiver->sync.delay_us = RIST_SYNC_DEFAULT_DELAY_US;
    receiver->sync.lock_tolerance_us = RIST_SYNC_DEFAULT_TOLERANCE_US;
    receiver->sync.state = RIST_SYNC_STATE_UNLOCKED;
    pthread_mutex_init(&receiver->sync.mutex, NULL);
}

/* Cleanup receiver sync state */
void rist_receiver_sync_destroy(struct rist_receiver *receiver) {
    if (!receiver) return;

    pthread_mutex_destroy(&receiver->sync.mutex);
}

/* Get capture NTP time for RTCP SR (called from rtp.c) */
bool rist_sender_sync_get_capture_time(struct rist_sender *sender,
                                       uint64_t *ntp_time, uint32_t *rtp_time) {
    if (!sender || !ntp_time) return false;

    pthread_mutex_lock(&sender->sync.mutex);
    bool valid = (sender->sync.mode == RIST_SYNC_MODE_SENDER &&
                  sender->sync.capture_time_valid);
    if (valid) {
        *ntp_time = sender->sync.capture_ntp_time;
        if (rtp_time) {
            *rtp_time = sender->sync.capture_rtp_time;
        }
        /* Don't clear capture_time_valid here - let it persist until next frame */
    }
    pthread_mutex_unlock(&sender->sync.mutex);

    return valid;
}

/* Process received RTCP SR (called from rist-common.c) */
void rist_receiver_sync_process_sr(struct rist_receiver *receiver,
                                   uint64_t sr_ntp_time, uint32_t sr_rtp_time) {
    if (!receiver) return;

    pthread_mutex_lock(&receiver->sync.mutex);

    receiver->sync.last_sr_ntp_time = sr_ntp_time;
    receiver->sync.last_sr_rtp_time = sr_rtp_time;
    receiver->sync.sr_received = true;
    receiver->sync.sr_count++;

    /* If sync is enabled, update state */
    if (receiver->sync.enabled) {
        enum rist_sync_state old_state = receiver->sync.state;

        if (receiver->sync.state == RIST_SYNC_STATE_UNLOCKED) {
            /* First SR received, start adjusting */
            receiver->sync.state = RIST_SYNC_STATE_ADJUSTING;
        }

        /* Fire callback if state changed */
        if (old_state != receiver->sync.state && receiver->sync.callback) {
            rist_sync_state_callback_t cb = receiver->sync.callback;
            void *arg = receiver->sync.callback_user_data;
            enum rist_sync_state state = receiver->sync.state;
            int64_t drift = receiver->sync.current_drift_us;
            pthread_mutex_unlock(&receiver->sync.mutex);
            cb(arg, state, drift);
            return;
        }
    }

    pthread_mutex_unlock(&receiver->sync.mutex);
}

/* Update sync status during frame output (called from flow.c) */
void rist_receiver_sync_update_drift(struct rist_receiver *receiver, int64_t drift_us) {
    if (!receiver) return;

    pthread_mutex_lock(&receiver->sync.mutex);

    if (!receiver->sync.enabled) {
        pthread_mutex_unlock(&receiver->sync.mutex);
        return;
    }

    receiver->sync.current_drift_us = drift_us;

    enum rist_sync_state old_state = receiver->sync.state;
    int64_t abs_drift = drift_us < 0 ? -drift_us : drift_us;

    if (abs_drift <= (int64_t)receiver->sync.lock_tolerance_us) {
        /* Within tolerance - locked */
        if (receiver->sync.state != RIST_SYNC_STATE_LOCKED) {
            receiver->sync.state = RIST_SYNC_STATE_LOCKED;
            receiver->sync.lock_achieved_time = rist_sync_get_ntp_time();
        }
    } else if (receiver->sync.state == RIST_SYNC_STATE_LOCKED) {
        /* Lost lock */
        receiver->sync.state = RIST_SYNC_STATE_ADJUSTING;
        receiver->sync.lock_achieved_time = 0;
    }

    /* Fire callback if state changed */
    if (old_state != receiver->sync.state && receiver->sync.callback) {
        rist_sync_state_callback_t cb = receiver->sync.callback;
        void *arg = receiver->sync.callback_user_data;
        enum rist_sync_state state = receiver->sync.state;
        int64_t drift = receiver->sync.current_drift_us;
        pthread_mutex_unlock(&receiver->sync.mutex);
        cb(arg, state, drift);
        return;
    }

    pthread_mutex_unlock(&receiver->sync.mutex);
}

/* Record dropped frame for sync */
void rist_receiver_sync_frame_dropped(struct rist_receiver *receiver) {
    if (!receiver) return;

    pthread_mutex_lock(&receiver->sync.mutex);
    receiver->sync.frames_dropped++;
    pthread_mutex_unlock(&receiver->sync.mutex);
}

/* Record repeated frame for sync */
void rist_receiver_sync_frame_repeated(struct rist_receiver *receiver) {
    if (!receiver) return;

    pthread_mutex_lock(&receiver->sync.mutex);
    receiver->sync.frames_repeated++;
    pthread_mutex_unlock(&receiver->sync.mutex);
}
