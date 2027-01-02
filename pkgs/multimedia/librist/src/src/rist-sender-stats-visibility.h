/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * Sender per-peer stats visibility predicate.  Kept in a small standalone
 * header so the decision can be unit-tested without a peer/flow context.
 */

#ifndef RIST_SENDER_STATS_VISIBILITY_H
#define RIST_SENDER_STATS_VISIBILITY_H

#include <stdbool.h>
#include <stdint.h>

/* Decide whether a sender peer should be emitted in the per-peer stats (the
 * rist_sender_peer_* Prometheus family).
 *
 *   listening          the peer is the local bind/listener, not a remote
 *   authenticated      the peer completed the RIST handshake
 *   dead               the peer is currently flagged timed-out
 *   last_pkt_received   timestamp (ticks) of the most recent packet from the
 *                       peer; 0 when none has ever arrived
 *   now                current timestamp (ticks)
 *   session_timeout     the peer liveness window (ticks) the timeout checker
 *                       allows before a silent peer is killed
 *
 * The listener bind peer is never a reportable peer. A fully handshaked,
 * non-dead peer is reported as before. A peer alive within its session
 * timeout is also reported while it only exchanges keepalives, even if it
 * has not completed the data handshake. A peer silent past the timeout
 * remains excluded. */
static inline bool rist_sender_peer_report_visible(bool listening,
                                                    bool authenticated,
                                                    bool dead,
                                                    uint64_t last_pkt_received,
                                                    uint64_t now,
                                                    uint64_t session_timeout)
{
	if (listening)
		return false;
	if (authenticated && !dead)
		return true;
	if (last_pkt_received == 0 || now < last_pkt_received)
		return false;
	return (now - last_pkt_received) <= session_timeout;
}

#endif /* RIST_SENDER_STATS_VISIBILITY_H */
