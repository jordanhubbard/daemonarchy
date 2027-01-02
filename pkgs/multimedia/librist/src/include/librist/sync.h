/*
 * Copyright (c) 2026, SipRadius LLC / SipMX LLC
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * RIST Decoder Synchronization API
 * VSF TR-06-4 Part 4 timestamp association helpers
 *
 * Senders can associate NTP capture timestamps with RTP timestamps in
 * Main-profile RTCP Sender Reports. Receivers can track those associations
 * and configure application-managed playout synchronization. This API does
 * not change the library's packet release schedule.
 */

#ifndef LIBRIST_SYNC_H
#define LIBRIST_SYNC_H

#include "common.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Sync mode for RIST sender or receiver
 */
enum rist_sync_mode {
    RIST_SYNC_MODE_DISABLED = 0,  /**< Sync features disabled (default) */
    RIST_SYNC_MODE_SENDER   = 1,  /**< Sender: embed capture timestamps in RTCP SR */
    RIST_SYNC_MODE_RECEIVER = 2   /**< Receiver: track timestamps for application-managed playout */
};

/**
 * @brief Sync lock state for receivers
 */
enum rist_sync_state {
    RIST_SYNC_STATE_UNLOCKED  = 0,  /**< Not synchronized (no RTCP SR received) */
    RIST_SYNC_STATE_ADJUSTING = 1,  /**< Converging to target delay */
    RIST_SYNC_STATE_LOCKED    = 2   /**< Synchronized within the configured tolerance */
};

/**
 * @brief Default values for sync configuration
 */
#define RIST_SYNC_DEFAULT_DELAY_US       1000000   /**< 1 second default delay */
#define RIST_SYNC_MIN_DELAY_US           100000    /**< 100ms minimum delay */
#define RIST_SYNC_MAX_DELAY_US           10000000  /**< 10 seconds maximum delay */
#define RIST_SYNC_DEFAULT_TOLERANCE_US   1000      /**< 1ms lock tolerance */

/**
 * @brief Sync configuration structure
 *
 * Used to configure sync mode for sender or receiver contexts.
 */
struct rist_sync_config {
    int version;                     /**< Structure version (set to RIST_SYNC_CONFIG_VERSION) */
    enum rist_sync_mode mode;        /**< Sync mode (sender or receiver) */
    bool enabled;                    /**< Enable receiver synchronization accounting */
    uint64_t delay_us;               /**< Total end-to-end delay in microseconds (receiver only) */
    uint32_t lock_tolerance_us;      /**< Lock tolerance in microseconds (default: 1000 = 1ms) */
};

#define RIST_SYNC_CONFIG_VERSION (0)

/**
 * @brief Initialize sync config with defaults
 *
 * @param config Pointer to config structure to initialize
 */
static inline void rist_sync_config_defaults_set(struct rist_sync_config *config) {
    if (config) {
        config->version = RIST_SYNC_CONFIG_VERSION;
        config->mode = RIST_SYNC_MODE_DISABLED;
        config->enabled = false;
        config->delay_us = RIST_SYNC_DEFAULT_DELAY_US;
        config->lock_tolerance_us = RIST_SYNC_DEFAULT_TOLERANCE_US;
    }
}

/**
 * @brief Real-time sync status for receivers
 *
 * Contains detailed sync status information for monitoring and debugging.
 */
struct rist_sync_status {
    bool enabled;                    /**< Sync buffer is active */
    enum rist_sync_state state;      /**< Current lock state */
    uint64_t configured_delay_us;    /**< Configured total delay */
    uint64_t actual_delay_us;        /**< Measured actual delay */
    int64_t drift_us;                /**< Drift from target (positive = late, negative = early) */
    uint64_t frames_dropped;         /**< Frames dropped due to sync adjustment (arrived too late) */
    uint64_t frames_repeated;        /**< Frames repeated due to sync adjustment (buffer underrun) */
    uint32_t buffer_fill_percent;    /**< Sync buffer utilization (0-100) */
    uint64_t last_sr_ntp_time;       /**< NTP time from last RTCP SR (64-bit NTP format) */
    uint32_t last_sr_rtp_time;       /**< RTP timestamp from last RTCP SR */
    int64_t ntp_offset_us;           /**< Local clock offset from NTP reference */
    uint64_t time_since_lock_us;     /**< Time since achieving lock (0 if not locked) */
    uint64_t sr_count;               /**< Total RTCP SRs received */
};

/*
 * ============================================================================
 * SENDER API
 * ============================================================================
 */

/**
 * @brief Configure sync mode for sender context
 *
 * When enabled with RIST_SYNC_MODE_SENDER, the sender will include NTP capture
 * timestamps in RTCP Sender Reports instead of transmission timestamps.
 *
 * @param ctx RIST sender context
 * @param config Sync configuration (mode should be RIST_SYNC_MODE_SENDER)
 * @return 0 on success, negative on error
 */
RIST_API int rist_sender_sync_config_set(struct rist_ctx *ctx, const struct rist_sync_config *config);

/**
 * @brief Get current sync configuration for sender
 *
 * @param ctx RIST sender context
 * @param config Output: current configuration
 * @return 0 on success, negative on error
 */
RIST_API int rist_sender_sync_config_get(struct rist_ctx *ctx, struct rist_sync_config *config);

/**
 * @brief Set capture NTP timestamp for current/next frame
 *
 * Call this before sending each video frame to specify when the frame was
 * captured. The timestamp will be included in the next RTCP Sender Report,
 * enabling receivers to calculate the correct playout time.
 *
 * @param ctx RIST sender context
 * @param ntp_time NTP timestamp of frame capture (64-bit NTP format:
 *                 upper 32 bits = seconds since 1900-01-01,
 *                 lower 32 bits = fractional seconds)
 * @return 0 on success, negative on error
 *
 * @note If not called, librist will use the current NTP time as capture time,
 *       which may not be accurate for encoder pipelines with processing delay.
 *
 * @note The NTP timestamp should be captured at the video frame's actual
 *       capture instant, not at the encoding or transmission time.
 */
RIST_API int rist_sender_set_capture_ntp(struct rist_ctx *ctx, uint64_t ntp_time);

/**
 * @brief Set capture NTP timestamp with RTP timestamp association
 *
 * Extended version that explicitly associates the capture time with a
 * specific RTP timestamp. This is useful when the application needs
 * precise control over the NTP-to-RTP mapping.
 *
 * @param ctx RIST sender context
 * @param ntp_time NTP timestamp of frame capture
 * @param rtp_time RTP timestamp of the captured frame
 * @return 0 on success, negative on error
 */
RIST_API int rist_sender_set_capture_ntp_rtp(struct rist_ctx *ctx, uint64_t ntp_time, uint32_t rtp_time);

/*
 * ============================================================================
 * RECEIVER API
 * ============================================================================
 */

/**
 * @brief Configure sync mode for receiver context
 *
 * When enabled with RIST_SYNC_MODE_RECEIVER, the receiver tracks RTCP Sender
 * Reports and maintains synchronization status for the application. Packet
 * release timing is unchanged; the application controls timed playout.
 *
 * @param ctx RIST receiver context
 * @param config Sync configuration (mode should be RIST_SYNC_MODE_RECEIVER)
 * @return 0 on success, negative on error
 *
 * @note The delay_us value should be set to accommodate the highest-latency
 *       path in the sync group, plus safety margin:
 *       delay_us = max(RTT of all paths) + rist_buffer_size_ms * 1000 + margin
 */
RIST_API int rist_receiver_sync_config_set(struct rist_ctx *ctx, const struct rist_sync_config *config);

/**
 * @brief Get current sync configuration for receiver
 *
 * @param ctx RIST receiver context
 * @param config Output: current configuration
 * @return 0 on success, negative on error
 */
RIST_API int rist_receiver_sync_config_get(struct rist_ctx *ctx, struct rist_sync_config *config);

/**
 * @brief Get real-time sync status for receiver
 *
 * @param ctx RIST receiver context
 * @param status Output: current sync status
 * @return 0 on success, negative on error
 */
RIST_API int rist_receiver_sync_status_get(struct rist_ctx *ctx, struct rist_sync_status *status);

/**
 * @brief Adjust sync delay at runtime
 *
 * Updates the configured target delay used by application-managed
 * synchronization accounting without restarting the receiver.
 *
 * @param ctx RIST receiver context
 * @param delay_us New total delay in microseconds
 * @return 0 on success, negative on error
 */
RIST_API int rist_receiver_sync_delay_set(struct rist_ctx *ctx, uint64_t delay_us);

/**
 * @brief Sync state change callback type
 *
 * @param user_data User-provided context pointer
 * @param state New sync lock state
 * @param drift_us Current drift in microseconds (positive = late)
 */
typedef void (*rist_sync_state_callback_t)(void *user_data,
                                           enum rist_sync_state state,
                                           int64_t drift_us);

/**
 * @brief Register callback for sync state changes
 *
 * The callback is invoked when sync state transitions (locked/unlocked/adjusting)
 * or when drift exceeds tolerance.
 *
 * @param ctx RIST receiver context
 * @param callback Callback function (NULL to unregister)
 * @param user_data User-provided context pointer
 * @return 0 on success, negative on error
 */
RIST_API int rist_receiver_sync_callback_set(struct rist_ctx *ctx,
                                             rist_sync_state_callback_t callback,
                                             void *user_data);

/*
 * ============================================================================
 * UTILITY FUNCTIONS
 * ============================================================================
 */

/**
 * @brief Get current system NTP time
 *
 * Returns the current time in 64-bit NTP format (seconds since 1900 in
 * upper 32 bits, fractional seconds in lower 32 bits).
 *
 * @return Current NTP timestamp
 */
RIST_API uint64_t rist_sync_get_ntp_time(void);

/**
 * @brief Convert NTP timestamp to microseconds since Unix epoch
 *
 * @param ntp_time 64-bit NTP timestamp
 * @return Microseconds since 1970-01-01 00:00:00
 */
RIST_API uint64_t rist_sync_ntp_to_unix_us(uint64_t ntp_time);

/**
 * @brief Convert Unix microseconds to NTP timestamp
 *
 * @param unix_us Microseconds since 1970-01-01 00:00:00
 * @return 64-bit NTP timestamp
 */
RIST_API uint64_t rist_sync_unix_us_to_ntp(uint64_t unix_us);

/**
 * @brief Calculate recommended delay for sync group
 *
 * Given an array of path RTTs, calculates the recommended total delay
 * for a sync group.
 *
 * @param rtt_us Array of RTT values in microseconds for each path
 * @param count Number of RTT values
 * @param buffer_size_ms RIST ARQ buffer size in milliseconds
 * @param margin_us Safety margin in microseconds (recommended: 100000-200000)
 * @return Recommended delay_us value
 */
RIST_API uint64_t rist_sync_calculate_delay(const uint64_t *rtt_us,
                                            size_t count,
                                            uint32_t buffer_size_ms,
                                            uint64_t margin_us);

#ifdef __cplusplus
}
#endif

#endif /* LIBRIST_SYNC_H */
