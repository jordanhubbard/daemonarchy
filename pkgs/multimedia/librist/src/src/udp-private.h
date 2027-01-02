/* librist. Copyright © 2019-2020 SipRadius LLC. All right reserved.
 * Author: Kuldeep Singh Dhaka <kuldeep@madresistor.com>
 * Author: Sergio Ammirata, Ph.D. <sergio@ammirata.net>
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef RIST_UDP_PRIVATE_H
#define RIST_UDP_PRIVATE_H

#include "common/attributes.h"
#include "rist-private.h"
#include "proto/gre.h"
#include "proto/rtp.h"

#define RIST_PAYLOAD_TYPE_UNKNOWN           0x0
#define RIST_PAYLOAD_TYPE_PING              0x1
#define RIST_PAYLOAD_TYPE_PING_RESP         0x2
#define RIST_PAYLOAD_TYPE_RTCP              0x3
#define RIST_PAYLOAD_TYPE_RTCP_NACK         0x4
#define RIST_PAYLOAD_TYPE_DATA_RAW          0x5
#define RIST_PAYLOAD_TYPE_DATA_OOB          0x6 // Out-of-band data
#define RIST_PAYLOAD_TYPE_DATA_RAW_RTP_EXT  0x7
#define RIST_PAYLOAD_TYPE_EAPOL				0x8

// Maximum offset before the payload that the code can use to put in headers
#define RIST_MAX_PAYLOAD_OFFSET (sizeof(struct rist_gre_key_seq) + sizeof(struct rist_protocol_hdr))

/* shared functions in udp.c */
RIST_PRIV void rist_send_nacks(struct rist_flow *f, struct rist_peer *peer);
RIST_PRIV int rist_receiver_send_nacks(struct rist_peer *peer, uint32_t seq_array[], size_t array_len);
RIST_PRIV int rist_receiver_periodic_rtcp(struct rist_peer *peer);
RIST_PRIV void rist_sender_periodic_rtcp(struct rist_peer *peer);
RIST_PRIV int rist_respond_echoreq(struct rist_peer *peer, const uint64_t echo_request_time, uint32_t ssrc);
RIST_PRIV int rist_request_echo(struct rist_peer *peer);
RIST_PRIV int rist_send_common_rtcp(struct rist_peer *p, uint8_t payload_type, uint8_t *payload, size_t payload_len, uint64_t source_time, uint16_t src_port, uint16_t dst_port, uint32_t seq_rtp, uint16_t ts_null_bytes, uint8_t frag_count);
RIST_PRIV void rist_sender_send_data_balanced(struct rist_sender *ctx, struct rist_buffer *buffer);
RIST_PRIV int rist_sender_enqueue(struct rist_sender *ctx, const void *data, size_t len, uint64_t datagram_time, uint16_t src_port, uint16_t dst_port, uint32_t seq_rtp);
RIST_PRIV void rist_retry_enqueue(struct rist_sender *ctx, uint32_t seq, struct rist_peer *peer);
RIST_PRIV ssize_t rist_retry_dequeue(struct rist_sender *ctx);
RIST_PRIV int rist_set_url(struct rist_peer *peer);
RIST_PRIV void rist_create_socket(struct rist_peer *peer);
RIST_PRIV size_t rist_get_sender_retry_queue_size(struct rist_sender *ctx);

/* Rate-limited log on send failure. Emits a PMTU-specific hint when errno
 * is EMSGSIZE/WSAEMSGSIZE, otherwise the generic failure line. attempted
 * is the size we tried to send; sock_errno is errno (or WSAGetLastError on
 * Windows) captured immediately after the failing send call. */
RIST_PRIV void _librist_log_send_error(struct rist_peer *p, int sock_errno,
                                       size_t attempted, const char *origin);

/* Record a path-MTU event on the peer: bump pmtu_drops and lower the
 * learned ceiling (exact MTU from the kernel error queue, else the wire
 * size attempted minus one). */
RIST_PRIV void _librist_peer_pmtu_error(struct rist_peer *p, size_t attempted);
RIST_PRIV void rist_pmtu_drain_errqueue(struct rist_peer *peer);

/* Set a peer's path-MTU ceiling (wire bytes): store, log, fire the
 * ceiling-change callback. */
RIST_PRIV void rist_pmtu_set_ceiling(struct rist_peer *peer, uint32_t new_bytes);
/* Padded-probe scheduler, called from the peer periodic loop. */
RIST_PRIV void rist_pmtu_probe_periodic(struct rist_peer *peer, uint64_t now);
/* Correlate an echo response with the outstanding acknowledged probe. */
RIST_PRIV bool rist_pmtu_probe_match(struct rist_peer *peer, uint64_t ntp);
RIST_PRIV const char *rist_pmtu_probe_state_str(const struct rist_peer *peer);
/* GRE encapsulation overhead in bytes for a peer (hdr + seq + key + vsf). */
RIST_PRIV size_t rist_pmtu_gre_overhead(const struct rist_peer *peer);
/* Main/Simple reactive pair split: 1 = split in halves, 0 = send whole,
 * -1 = drop (ceiling too small for halves). */
RIST_PRIV int rist_sender_reactive_split_decide(struct rist_sender *ctx, size_t payload_len, bool is_ts, uint64_t now);

#endif
