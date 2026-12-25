/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Host unit tests for Apple T2 BCE VHCI deferred event FIFO and multi-chunk
 * 4 KiB DMA transfer slicing (pkgs/kernel/core/dev/apple_bce/apple_bce_vhci_ring.h).
 */

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pkgs/kernel/core/dev/apple_bce/apple_bce_vhci_ring.h"

static void
test_evt_fifo_order_and_wrap(void)
{
	struct bce_vhci_evt_fifo f;
	struct bce_vhci_message in, out;

	assert(sizeof(struct bce_vhci_message) == 16);
	bce_vhci_evt_fifo_clear(&f);
	assert(bce_vhci_evt_fifo_pop(&f, &out) == 0);

	/*
	 * Simulate ep0 UVC SET_CUR(VS_PROBE_CONTROL, 48B) where firmware sends
	 * setup TRANSFER_REQUEST(8) followed immediately by data
	 * TRANSFER_REQUEST(48) before setup DMA CQ is polled.
	 */
	memset(&in, 0, sizeof(in));
	in.cmd = 0x1000;
	in.param1 = 0x0002;
	in.param2 = 48;
	bce_vhci_evt_fifo_push(&f, &in);

	assert(bce_vhci_evt_fifo_pop(&f, &out) == 1);
	assert(out.cmd == 0x1000);
	assert(out.param1 == 0x0002);
	assert(out.param2 == 48);
	assert(bce_vhci_evt_fifo_pop(&f, &out) == 0);

	/* Wraparound + overflow drops oldest while keeping newest (N - 1) */
	for (uint32_t i = 1; i <= 12; i++) {
		memset(&in, 0, sizeof(in));
		in.cmd = 0x1000;
		in.param1 = i;
		in.param2 = i * 64;
		bce_vhci_evt_fifo_push(&f, &in);
	}

	/* Capacity is BCE_VHCI_EVT_RING_SIZE - 1 = 7 items: 6..12 */
	for (uint32_t expect = 6; expect <= 12; expect++) {
		assert(bce_vhci_evt_fifo_pop(&f, &out) == 1);
		assert(out.param1 == expect);
		assert(out.param2 == expect * 64);
	}
	assert(bce_vhci_evt_fifo_pop(&f, &out) == 0);
}

static void
test_multi_chunk_in_slicing(void)
{
	/*
	 * Case 1: 64 KiB USB bulk IN xfer (uvideo bulk buffer) where device
	 * sends 16 full 4 KiB slices.
	 */
	uint32_t total = 65536;
	uint32_t offset = 0;
	uint32_t copied = 0;
	int slices = 0;

	while (1) {
		uint32_t req = bce_vhci_next_chunk_len(total, offset);
		assert(req == 4096);
		int more = bce_vhci_advance_in_chunk(total, req, 4096,
		    &offset, &copied);
		assert(copied == 4096);
		slices++;
		if (!more)
			break;
	}
	assert(slices == 16);
	assert(offset == 65536);
	assert(bce_vhci_next_chunk_len(total, offset) == 0);

	/*
	 * Case 2: 64 KiB USB bulk IN xfer where device sends two 4 KiB chunks
	 * followed by a 2,060-byte short packet (end of UVC frame).
	 * Must stop immediately on short completion with offset == 10,252.
	 */
	offset = 0;
	assert(bce_vhci_advance_in_chunk(total, 4096, 4096, &offset, &copied) == 1);
	assert(bce_vhci_advance_in_chunk(total, 4096, 4096, &offset, &copied) == 1);
	assert(bce_vhci_advance_in_chunk(total, 4096, 2060, &offset, &copied) == 0);
	assert(copied == 2060);
	assert(offset == 4096 + 4096 + 2060);

	/*
	 * Case 3: 8,248-byte CDC-NCM / Ethernet bulk transfer (2 x 4096 + 56).
	 */
	total = 8248;
	offset = 0;
	uint32_t c0 = bce_vhci_next_chunk_len(total, offset);
	assert(c0 == 4096);
	assert(bce_vhci_advance_in_chunk(total, c0, 4096, &offset, &copied) == 1);

	uint32_t c1 = bce_vhci_next_chunk_len(total, offset);
	assert(c1 == 4096);
	assert(bce_vhci_advance_in_chunk(total, c1, 4096, &offset, &copied) == 1);

	uint32_t c2 = bce_vhci_next_chunk_len(total, offset);
	assert(c2 == 56);
	assert(bce_vhci_advance_in_chunk(total, c2, 56, &offset, &copied) == 0);
	assert(offset == 8248);
}

int
main(void)
{
	test_evt_fifo_order_and_wrap();
	test_multi_chunk_in_slicing();
	printf("apple_bce_vhci_test: PASS\n");
	return (0);
}
