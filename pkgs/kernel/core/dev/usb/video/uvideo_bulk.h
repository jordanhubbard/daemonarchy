/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * UVC 1.5 section 2.4.3.2 bulk video payload reassembly state machine.
 * Shared between the uvideo(4) kernel driver and host unit tests.
 */

#ifndef _DEV_USB_VIDEO_UVIDEO_BULK_H_
#define _DEV_USB_VIDEO_UVIDEO_BULK_H_

#ifdef _KERNEL
#include <sys/types.h>
#include <sys/systm.h>
#else
#include <stdint.h>
#include <string.h>
#endif

#define UVIDEO_BULK_SH_MIN_LEN		2
#define UVIDEO_BULK_FLAG_FID		(1U << 0)
#define UVIDEO_BULK_FLAG_EOF		(1U << 1)
#define UVIDEO_BULK_FLAG_ERR		(1U << 6)
#define UVIDEO_BULK_FMT_COMPRESSED	0x00000001U

struct uvideo_frame_buffer {
	int		 sample;
	uint8_t		 fid;
	uint8_t		 error;
	uint8_t		 mmap_q_full;
	int		 offset;
	int		 buf_size;
	uint8_t		*buf;
	uint32_t	 fmt_flags;
	/* UVC 1.5 bulk payload transfer reassembly */
	uint32_t	 bulk_max_payload;
	uint32_t	 bulk_payload_size;
	uint8_t		 bulk_header_done;
	uint8_t		 bulk_header_flags;
	uint8_t		 bulk_skip_payload;
};

typedef void (*uvideo_bulk_frame_cb_t)(void *arg, int is_error);

static inline void
uvideo_bulk_reset_payload(struct uvideo_frame_buffer *fb)
{
	fb->bulk_payload_size = 0;
	fb->bulk_header_done = 0;
	fb->bulk_header_flags = 0;
	fb->bulk_skip_payload = 0;
}

/*
 * Process one USB bulk IN completion of `len` bytes (`0` for a ZLP) from a
 * bulk endpoint with USB max-packet-size `psize` and host transfer buffer size
 * `max_xfer_len`.  Invokes `frame_cb(cb_arg, is_error)` whenever a video frame
 * finishes (either via UVC EOF at the end of a payload or via an clean FID
 * toggle at the start of the next payload).
 */
static inline void
uvideo_bulk_reassemble(struct uvideo_frame_buffer *fb, const uint8_t *buf,
    int len, uint32_t psize, int max_xfer_len,
    uvideo_bulk_frame_cb_t frame_cb, void *cb_arg)
{
	const uint8_t *data = NULL;
	int data_len = 0;
	int payload_end;

	if (fb == NULL || fb->buf == NULL || len < 0)
		return;

	if (len == 0) {
		if (!fb->bulk_header_done)
			return;
		payload_end = 1;
		goto finish_payload;
	}

	if (!fb->bulk_header_done) {
		uint8_t hdr_len = (len >= 1) ? buf[0] : 0;
		uint8_t hdr_flags = (len >= 2) ? buf[1] : 0;

		if (len < UVIDEO_BULK_SH_MIN_LEN ||
		    hdr_len < UVIDEO_BULK_SH_MIN_LEN ||
		    hdr_len > len) {
			fb->bulk_header_done = 1;
			fb->bulk_header_flags = 0;
			fb->bulk_skip_payload = 1;
			fb->bulk_payload_size = (uint32_t)len;
		} else {
			uint8_t fid = hdr_flags & UVIDEO_BULK_FLAG_FID;

			if (fb->sample == 0) {
				fb->sample = 1;
				fb->fid = fid;
				fb->offset = 0;
				fb->error = 0;
				fb->mmap_q_full = 0;
			} else if (fb->fid != fid) {
				if (!fb->error && (fb->offset == fb->buf_size ||
				    ((fb->fmt_flags &
				    UVIDEO_BULK_FMT_COMPRESSED) &&
				    fb->offset > 0))) {
					if (frame_cb != NULL)
						frame_cb(cb_arg, 0);
				}
				fb->sample = 1;
				fb->fid = fid;
				fb->offset = 0;
				fb->error = 0;
				fb->mmap_q_full = 0;
			}

			if (hdr_flags & UVIDEO_BULK_FLAG_ERR) {
				fb->error = 1;
				fb->bulk_skip_payload = 1;
			} else {
				fb->bulk_skip_payload = 0;
			}

			fb->bulk_header_done = 1;
			fb->bulk_header_flags = hdr_flags;
			fb->bulk_payload_size = (uint32_t)len;
			data = buf + hdr_len;
			data_len = len - hdr_len;
		}
	} else {
		fb->bulk_payload_size += (uint32_t)len;
		data = buf;
		data_len = len;
	}

	if (!fb->bulk_skip_payload && data_len > 0) {
		if (data_len > fb->buf_size - fb->offset) {
			data_len = fb->buf_size - fb->offset;
			fb->error = 1;
		}
		if (data_len > 0) {
			memcpy(fb->buf + fb->offset, data, (size_t)data_len);
			fb->offset += data_len;
		}
	}

	payload_end = (psize > 0 && ((uint32_t)len % psize) != 0) ||
	    (fb->bulk_max_payload > 0 &&
	    fb->bulk_payload_size >= fb->bulk_max_payload) ||
	    ((fb->fmt_flags & UVIDEO_BULK_FMT_COMPRESSED) &&
	    max_xfer_len > 0 && len < max_xfer_len);

finish_payload:
	if (payload_end) {
		if ((fb->bulk_header_flags & UVIDEO_BULK_FLAG_EOF) &&
		    (fb->offset > 0 || fb->error)) {
			if (fb->offset < fb->buf_size &&
			    !(fb->fmt_flags & UVIDEO_BULK_FMT_COMPRESSED)) {
				fb->error = 1;
			}

			if (frame_cb != NULL)
				frame_cb(cb_arg, fb->error != 0);

			fb->sample = 0;
			fb->fid = 0;
			fb->offset = 0;
			fb->error = 0;
			fb->mmap_q_full = 0;
		}

		uvideo_bulk_reset_payload(fb);
	}
}

#endif /* _DEV_USB_VIDEO_UVIDEO_BULK_H_ */
