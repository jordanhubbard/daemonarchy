/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * Unit test for the sender per-peer stats visibility predicate
 * (rist_sender_peer_report_visible).  Header-only, no library link or threads.
 *
 * Coverage:
 *   - the listener bind peer is never reported;
 *   - a handshaked, non-dead peer is reported (legacy behavior);
 *   - an idle/pre-auth peer still alive within its session timeout IS
 *     reported (a receiver that only sends keepalives must still show);
 *   - a peer silent past the session timeout is NOT reported (dead-peer
 *     pruning preserved);
 *   - a peer that never sent a packet (last_pkt_received == 0) is NOT
 *     reported on the alive path.
 */

#include "../../../src/rist-sender-stats-visibility.h"

#include <stdio.h>

static int failures = 0;

static void check(const char *name, bool got, bool want)
{
	if (got != want) {
		fprintf(stderr, "FAIL: %s -> %d (want %d)\n", name, got, want);
		failures++;
	}
}

int main(void)
{
	const uint64_t now = 1000000;     /* arbitrary tick base */
	const uint64_t to  = 250000;      /* session timeout (ticks) */

	/* Listener bind peer: never reported, whatever its other state. */
	check("listener_never",
	      rist_sender_peer_report_visible(true, true, false, now, now, to),
	      false);

	/* Fully handshaked, non-dead remote: reported (legacy path). */
	check("authed_alive",
	      rist_sender_peer_report_visible(false, true, false, now, now, to),
	      true);

	/* Idle/pre-auth remote, last packet just now: alive within timeout -> shown. */
	check("idle_preauth_alive",
	      rist_sender_peer_report_visible(false, false, false, now, now, to),
	      true);

	/* Idle/pre-auth remote, last packet exactly at the timeout edge -> shown. */
	check("idle_preauth_edge",
	      rist_sender_peer_report_visible(false, false, false, now - to, now, to),
	      true);

	/* Silent past the session timeout: gone -> not shown (pruning preserved). */
	check("silent_past_timeout",
	      rist_sender_peer_report_visible(false, false, false, now - (to + 1), now, to),
	      false);

	/* Authenticated but flagged dead and silent past timeout: not shown. */
	check("authed_dead_silent",
	      rist_sender_peer_report_visible(false, true, true, now - (to + 1), now, to),
	      false);

	/* Never received a packet: not shown on the alive path. */
	check("never_seen",
	      rist_sender_peer_report_visible(false, false, false, 0, now, to),
	      false);

	if (failures == 0) {
		printf("OK: all sender-peer visibility predicate tests passed\n");
		return 0;
	}
	fprintf(stderr, "FAIL: %d sender-peer visibility assertion(s)\n", failures);
	return 1;
}
