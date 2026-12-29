/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Apple T2 BCE VHCI wire structures, deferred event FIFO, and multi-chunk
 * slice helpers shared between apple_bce_vhci and host unit tests.
 */

#ifndef _APPLE_BCE_VHCI_RING_H_
#define _APPLE_BCE_VHCI_RING_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdint.h>
#ifndef __packed
#define __packed __attribute__((__packed__))
#endif
#endif

#define BCE_VHCI_XFER_BUFSZ	4096U	/* Single 4 KiB page per direct BCE SQ entry (segl_addr == 0) */
#define BCE_VHCI_EVT_RING_SIZE	8U	/* Per-endpoint deferred event FIFO */

/*
 * VHCI message format (16 bytes, matches firmware protocol).
 */
struct bce_vhci_message {
	uint16_t	cmd;
	uint16_t	status;
	uint32_t	param1;
	uint64_t	param2;
} __packed;

/*
 * Control transfer state machine.
 */
enum bce_vhci_ctrl_state {
	BCE_VHCI_CTRL_IDLE	= 0,
	BCE_VHCI_CTRL_SETUP	= 1,	/* Awaiting setup XFER_REQ */
	BCE_VHCI_CTRL_SETUP_DMA	= 2,	/* Setup SQ submitted, awaiting DMA */
	BCE_VHCI_CTRL_DATA	= 3,	/* Awaiting data XFER_REQ */
	BCE_VHCI_CTRL_STATUS	= 4,	/* Awaiting CTRL_XFER_STATUS */
};

struct bce_vhci_evt_fifo {
	uint8_t			head;
	uint8_t			tail;
	struct bce_vhci_message	ring[BCE_VHCI_EVT_RING_SIZE];
};

static inline void
bce_vhci_evt_fifo_clear(struct bce_vhci_evt_fifo *f)
{
	f->head = 0;
	f->tail = 0;
}

static inline void
bce_vhci_evt_fifo_push(struct bce_vhci_evt_fifo *f,
    const struct bce_vhci_message *msg)
{
	uint8_t next = (uint8_t)((f->tail + 1U) % BCE_VHCI_EVT_RING_SIZE);

	if (next == f->head)
		f->head = (uint8_t)((f->head + 1U) % BCE_VHCI_EVT_RING_SIZE);
	f->ring[f->tail] = *msg;
	f->tail = next;
}

static inline int
bce_vhci_evt_fifo_pop(struct bce_vhci_evt_fifo *f,
    struct bce_vhci_message *out)
{
	if (f->head == f->tail)
		return (0);
	*out = f->ring[f->head];
	f->head = (uint8_t)((f->head + 1U) % BCE_VHCI_EVT_RING_SIZE);
	return (1);
}

/*
 * Compute the next bounded DMA slice length for a multi-chunk bulk/interrupt
 * transfer of total length `total_len` with `offset` bytes already completed.
 */
static inline uint32_t
bce_vhci_next_chunk_len(uint32_t total_len, uint32_t offset)
{
	uint32_t rem;

	if (offset >= total_len)
		return (0);
	rem = total_len - offset;
	return (rem > BCE_VHCI_XFER_BUFSZ ? BCE_VHCI_XFER_BUFSZ : rem);
}

/*
 * Advance bulk/interrupt IN transfer progress after receiving `rx_len` bytes
 * for a requested slice of `chunk_len` bytes in a transfer of `total_len`.
 * Updates `*offset_io` (clamped to `total_len`) and returns 1 if another DMA
 * slice should be issued to continue the same USB transfer, or 0 if the USB
 * transfer is now complete (either `total_len` reached or short packet).
 */
static inline int
bce_vhci_advance_in_chunk(uint32_t total_len, uint32_t chunk_len,
    uint32_t rx_len, uint32_t *offset_io, uint32_t *actual_chunk_out)
{
	uint32_t rem = (total_len > *offset_io) ? (total_len - *offset_io) : 0;
	uint32_t copied = rx_len;

	if (copied > BCE_VHCI_XFER_BUFSZ)
		copied = BCE_VHCI_XFER_BUFSZ;
	if (copied > rem)
		copied = rem;
	*offset_io += copied;
	if (actual_chunk_out != NULL)
		*actual_chunk_out = copied;
	return (chunk_len > 0 && copied == chunk_len && *offset_io < total_len);
}

#endif /* _APPLE_BCE_VHCI_RING_H_ */
