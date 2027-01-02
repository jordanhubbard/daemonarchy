/* librist. Copyright © 2026 SipRadius LLC. All right reserved.
 * Author: Sergio Ammirata, Ph.D. <sergio@ammirata.net>
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* Per-peer path-MTU probing (RFC 4821 style): a control message the
 * protocol already sends, padded to the size under test, on the live peer
 * socket. Advanced uses the RTT Echo Request (acknowledged per TR-06-3
 * 5.3.4), Main uses the librist RTCP echo. A peer with neither is not
 * probed: its ceiling is learned from send errors only. */

#define LIBRIST_INTERNAL 1
#include "rist-private.h"
#include "udp-private.h"
#include "log-private.h"
#include "logging.h"
#include "proto/rtp.h"
#include "proto/protocol_gre.h"
#include "proto/adv.h"
#include "proto/rist_time.h"
#include "endian-shim.h"

#include <inttypes.h>
#include <string.h>

/* Probe ladder, wire (IP packet) bytes */
static const uint16_t rist_pmtu_ladder[] = {
	1500, 1492, 1472, 1452, 1430, 1400, 1380, 1360, 1340, 1320, 1300, 1280
};
#define RIST_PMTU_LADDER_LEN (sizeof(rist_pmtu_ladder) / sizeof(rist_pmtu_ladder[0]))
#define RIST_PMTU_PROBE_INTERVAL (5 * ONE_SECOND)
/* Upward re-probes run on the kernel PMTU-expiry timescale (~10 min):
 * probing a dead rung above the ceiling every 5 s only makes log noise. */
#define RIST_PMTU_PROBE_UP_INTERVAL (600 * ONE_SECOND)

static uint16_t rist_pmtu_rung_floor(uint32_t size)
{
	for (size_t i = 0; i < RIST_PMTU_LADDER_LEN; i++)
		if (rist_pmtu_ladder[i] <= size)
			return rist_pmtu_ladder[i];
	return rist_pmtu_ladder[RIST_PMTU_LADDER_LEN - 1];
}

/* Smallest rung strictly above size, 0 when size is at/over the top */
static uint16_t rist_pmtu_rung_above(uint32_t size)
{
	uint16_t best = 0;
	for (size_t i = 0; i < RIST_PMTU_LADDER_LEN; i++)
		if (rist_pmtu_ladder[i] > size &&
		    (!best || rist_pmtu_ladder[i] < best))
			best = rist_pmtu_ladder[i];
	return best;
}

static uint16_t rist_pmtu_rung_below(uint16_t size)
{
	for (size_t i = 0; i < RIST_PMTU_LADDER_LEN; i++)
		if (rist_pmtu_ladder[i] < size)
			return rist_pmtu_ladder[i];
	return size;
}

void rist_pmtu_set_ceiling(struct rist_peer *peer, uint32_t new_bytes)
{
	if (!peer || new_bytes == 0 || new_bytes == atomic_load(&peer->pmtu_bytes))
		return;
	struct rist_common_ctx *cctx = get_cctx(peer);
	uint32_t old = atomic_load(&peer->pmtu_bytes);
	atomic_store(&peer->pmtu_bytes, new_bytes);
	peer->pmtu_last_change = timestampNTP_u64();
	rist_log_priv(cctx, RIST_LOG_WARN,
		"Peer #%"PRIu32": path-MTU ceiling %u -> %u bytes.\n",
		peer->adv_peer_id, old, new_bytes);
	if (cctx->pmtu_cb) {
		cctx->pmtu_cb(cctx->pmtu_cb_ctx, peer, old, new_bytes, cctx->pmtu_cb_arg);
	}
}

const char *rist_pmtu_probe_state_str(const struct rist_peer *peer)
{
	if (!peer->pmtu_probe_next)
		return "idle";
	if (atomic_load(&peer->pmtu_bytes) && peer->pmtu_probe_size > atomic_load(&peer->pmtu_bytes))
		return "probing-up";
	if (atomic_load(&peer->pmtu_bytes))
		return "confirmed";
	return "stepping-down";
}

/* UDP payload length that makes the IP packet wire_size bytes */
static size_t rist_pmtu_udp_target(const struct rist_peer *peer, uint16_t wire_size)
{
	size_t overhead = peer->address_family == AF_INET6 ? 48 : 28;
	return wire_size > overhead ? wire_size - overhead : 0;
}

/* Bytes _librist_proto_gre_send_data adds around the payload: GRE hdr(4) +
 * seq(4, always sent) + key(4, encrypted) + vsf(4, gre_version >= 2) */
size_t rist_pmtu_gre_overhead(const struct rist_peer *peer)
{
	size_t overhead = 8;
	if (peer->key_tx.key_size > 0)
		overhead += 4;
	if (peer->rist_gre_version >= 2)
		overhead += 4;
	return overhead;
}

/* Main profile, librist far end: standalone RTCP echo request padded with
 * trailing zero words; the parser only enforces the minimum size. */
static int rist_pmtu_send_rtcp_echo_probe(struct rist_peer *peer, size_t udp_target, uint64_t *sent_ntp)
{
	struct rist_common_ctx *cctx = get_cctx(peer);
	size_t base = rist_pmtu_gre_overhead(peer) + 4 /* rist_reduced */ +
		sizeof(struct rist_rtcp_echoext);
	if (udp_target <= base)
		return -1;
	size_t pad = (udp_target - base) & ~(size_t)3;
	uint8_t *rtcp_buf = &cctx->buf.rtcp[RIST_MAX_PAYLOAD_OFFSET];
	size_t pkt_len = sizeof(struct rist_rtcp_echoext) + pad;
	struct rist_rtcp_echoext *echo = (struct rist_rtcp_echoext *)rtcp_buf;
	echo->flags = RTCP_ECHOEXT_REQ_FLAGS;
	echo->ptype = PTYPE_NACK_CUSTOM;
	echo->ssrc = htobe32(peer->peer_ssrc);
	echo->len = htons((uint16_t)(pkt_len / 4 - 1));
	memcpy(echo->name, "RIST", 4);
	uint64_t now = timestampNTP_u64();
	echo->ntp_msw = htobe32((uint32_t)(now >> 32));
	echo->ntp_lsw = htobe32((uint32_t)(now & 0xFFFFFFFF));
	echo->delay = 0;
	if (pad)
		memset(rtcp_buf + sizeof(*echo), 0, pad);
	ssize_t ret = _librist_proto_gre_send_data(peer, RIST_PAYLOAD_TYPE_RTCP,
		RIST_GRE_PROTOCOL_TYPE_REDUCED, rtcp_buf, pkt_len,
		peer->local_port, peer->remote_port, peer->rist_gre_version);
	if (ret <= 0)
		return -1;
	*sent_ntp = now;
	return 0;
}

static bool rist_pmtu_can_probe(const struct rist_peer *peer)
{
	struct rist_common_ctx *cctx = get_cctx((struct rist_peer *)peer);
	if (cctx->profile == RIST_PROFILE_ADVANCED && peer->is_advanced &&
	    peer->remote_supports_advanced)
		return true;
	return cctx->profile >= RIST_PROFILE_MAIN && peer->echo_enabled;
}

static int rist_pmtu_send_probe(struct rist_peer *peer, size_t udp_target, uint64_t *sent_ntp)
{
	struct rist_common_ctx *cctx = get_cctx(peer);
	*sent_ntp = 0;
	if (udp_target == 0)
		return -1;
	peer->pmtu_probe_inflight = true;
	int ret;
	if (cctx->profile == RIST_PROFILE_ADVANCED && peer->is_advanced &&
	    peer->remote_supports_advanced)
		ret = rist_adv_send_rtt_echo_request(peer, udp_target, sent_ntp);
	else if (cctx->profile >= RIST_PROFILE_MAIN && peer->echo_enabled)
		ret = rist_pmtu_send_rtcp_echo_probe(peer, udp_target, sent_ntp);
	else
		ret = -1;
	peer->pmtu_probe_inflight = false;
	return ret;
}

bool rist_pmtu_probe_match(struct rist_peer *peer, uint64_t ntp)
{
	if (!peer->pmtu_probe_sent_ntp || peer->pmtu_probe_sent_ntp != ntp)
		return false;
	uint32_t size = peer->pmtu_probe_sent_size;
	peer->pmtu_probe_sent_ntp = 0;
	peer->pmtu_probe_unanswered = 0;
	if (size > atomic_load(&peer->pmtu_bytes))
		rist_pmtu_set_ceiling(peer, size);
	/* Next: one rung above the ceiling (re-probe upward) */
	uint16_t up = rist_pmtu_rung_above(atomic_load(&peer->pmtu_bytes));
	peer->pmtu_probe_size = up ? up : (uint16_t)atomic_load(&peer->pmtu_bytes);
	return true;
}

void rist_pmtu_probe_periodic(struct rist_peer *peer, uint64_t now)
{
	struct rist_common_ctx *cctx = get_cctx(peer);
	if (cctx->profile == RIST_PROFILE_SIMPLE || peer->sd < 0 ||
	    peer->remote_port == 0 || !rist_pmtu_can_probe(peer))
		return;
	if (!peer->pmtu_probe_next) {
		peer->pmtu_probe_size = rist_pmtu_ladder[0];
		peer->pmtu_probe_next = now;
	}
	/* A ceiling learned below the probe size (data-path EMSGSIZE) wins */
	if (atomic_load(&peer->pmtu_bytes)) {
		uint16_t up = rist_pmtu_rung_above(atomic_load(&peer->pmtu_bytes));
		uint16_t max_probe = up ? up : (uint16_t)atomic_load(&peer->pmtu_bytes);
		if (peer->pmtu_probe_size > max_probe) {
			peer->pmtu_probe_size = rist_pmtu_rung_floor(atomic_load(&peer->pmtu_bytes));
			peer->pmtu_probe_sent_ntp = 0;
			peer->pmtu_probe_unanswered = 0;
		}
	}
	if (now < peer->pmtu_probe_next)
		return;
	/* An acknowledged probe unanswered for a full interval */
	if (peer->pmtu_probe_sent_ntp) {
		peer->pmtu_probe_sent_ntp = 0;
		if (++peer->pmtu_probe_unanswered >= 2) {
			peer->pmtu_probe_unanswered = 0;
			peer->pmtu_probe_size = rist_pmtu_rung_below(peer->pmtu_probe_size);
		}
	}
	/* Probing above the confirmed ceiling is a background re-check, not
	 * failure discovery; run it on the slow cadence. */
	uint64_t interval = RIST_PMTU_PROBE_INTERVAL;
	if (atomic_load(&peer->pmtu_bytes) && peer->pmtu_probe_size > atomic_load(&peer->pmtu_bytes))
		interval = RIST_PMTU_PROBE_UP_INTERVAL;
	peer->pmtu_probe_next = now + interval;
	/* Confirmed at the top rung: quiet until evidence says otherwise */
	if (atomic_load(&peer->pmtu_bytes) >= rist_pmtu_ladder[0] &&
	    peer->pmtu_probe_size <= atomic_load(&peer->pmtu_bytes))
		return;
	uint64_t sent_ntp = 0;
	if (rist_pmtu_send_probe(peer, rist_pmtu_udp_target(peer, peer->pmtu_probe_size),
	                         &sent_ntp) == 0 && sent_ntp) {
		peer->pmtu_probe_sent_ntp = sent_ntp;
		peer->pmtu_probe_sent_size = peer->pmtu_probe_size;
	} else if (atomic_load(&peer->pmtu_bytes) && peer->pmtu_probe_size > atomic_load(&peer->pmtu_bytes)) {
		/* Refused locally (EMSGSIZE): the rung above is dead, hold the
		 * ceiling until the next slow re-probe. */
		peer->pmtu_probe_size = rist_pmtu_rung_floor(atomic_load(&peer->pmtu_bytes));
	}
}
