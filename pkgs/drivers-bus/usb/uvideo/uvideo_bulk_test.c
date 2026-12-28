/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Host unit tests for UVC 1.5 section 2.4.3.2 bulk payload reassembly
 * (pkgs/kernel/core/dev/usb/video/uvideo_bulk.h).
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UVIDEO_SH_MIN_LEN	2
#define UVIDEO_SH_FLAG_FID	(1 << 0)
#define UVIDEO_SH_FLAG_EOF	(1 << 1)
#define UVIDEO_SH_FLAG_ERR	(1 << 6)
#define V4L2_FMT_FLAG_COMPRESSED 0x0001

struct usb_video_stream_header {
	uint8_t	bLength;
	uint8_t	bFlags;
} __attribute__((__packed__));

#include "pkgs/kernel/core/dev/usb/video/uvideo_bulk.h"

struct test_sink {
	int	frames_ok;
	int	frames_err;
	int	last_len;
	uint8_t	snapshot[16];
};

static void
on_frame(void *arg, int is_error)
{
	struct test_sink *s = arg;

	if (is_error)
		s->frames_err++;
	else
		s->frames_ok++;
}

/*
 * Exercise the Apple T2 UVC 1.5 FaceTime HD bulk stream shape:
 *   - 640x480 NV12 uncompressed frame = 460,800 bytes
 *   - 12-byte UVC header + 460,800 image bytes = 460,812-byte payload
 *   - Delivered in 4,096-byte USB slices over a 512-byte maxp bulk pipe:
 *     slice 0 = 12B UVC header + 4,084B pixels (4,096B)
 *     slices 1..111 = 4,096B raw pixels each (454,656B)
 *     slice 112 = 2,060B raw pixels (short packet: 2060 % 512 != 0)
 */
static void
test_t2_nv12_4k_slices(void)
{
	const int frame_sz = 640 * 480 * 3 / 2; /* 460,800 */
	const uint32_t max_payload = (uint32_t)frame_sz + 12U; /* 460,812 */
	uint8_t *dst = calloc(1, (size_t)frame_sz);
	uint8_t *src = malloc((size_t)frame_sz);
	uint8_t slice[4096];
	struct uvideo_frame_buffer fb;
	struct test_sink sink = {0};

	assert(dst != NULL && src != NULL);
	for (int i = 0; i < frame_sz; i++)
		src[i] = (uint8_t)((i * 37 + 11) & 0xff);

	memset(&fb, 0, sizeof(fb));
	fb.buf = dst;
	fb.buf_size = frame_sz;
	fb.bulk_max_payload = max_payload;

	/* Slice 0: 12-byte UVC header (FID=0, EOF=1) + 4,084 bytes of pixels */
	memset(slice, 0, 12);
	slice[0] = 12;
	slice[1] = UVIDEO_SH_FLAG_EOF;
	memcpy(slice + 12, src, 4084);
	uvideo_bulk_reassemble(&fb, slice, 4096, 512, 4096, on_frame, &sink);

	/* Must NOT prematurely complete or mark error after first 4 KiB slice */
	assert(sink.frames_ok == 0);
	assert(sink.frames_err == 0);
	assert(fb.bulk_header_done == 1);
	assert(fb.offset == 4084);

	int pos = 4084;
	while (pos < frame_sz) {
		int chunk = frame_sz - pos;
		if (chunk > 4096)
			chunk = 4096;
		memcpy(slice, src + pos, (size_t)chunk);
		pos += chunk;
		uvideo_bulk_reassemble(&fb, slice, chunk, 512, 4096,
		    on_frame, &sink);
		if (pos < frame_sz) {
			assert(sink.frames_ok == 0);
			assert(sink.frames_err == 0);
		}
	}

	assert(sink.frames_ok == 1);
	assert(sink.frames_err == 0);
	assert(fb.bulk_header_done == 0);
	assert(memcmp(dst, src, (size_t)frame_sz) == 0);

	/* Second consecutive frame with toggled FID=1 in 64 KiB slices */
	uint8_t *slice64 = malloc(65536);
	assert(slice64 != NULL);
	for (int i = 0; i < frame_sz; i++)
		src[i] = (uint8_t)((i * 19 + 3) & 0xff);
	memset(dst, 0, (size_t)frame_sz);

	memset(slice64, 0, 12);
	slice64[0] = 12;
	slice64[1] = UVIDEO_SH_FLAG_FID | UVIDEO_SH_FLAG_EOF;
	memcpy(slice64 + 12, src, 65536 - 12);
	uvideo_bulk_reassemble(&fb, slice64, 65536, 512, 65536,
	    on_frame, &sink);
	pos = 65536 - 12;
	while (pos < frame_sz) {
		int chunk = frame_sz - pos;
		if (chunk > 65536)
			chunk = 65536;
		memcpy(slice64, src + pos, (size_t)chunk);
		pos += chunk;
		uvideo_bulk_reassemble(&fb, slice64, chunk, 512, 65536,
		    on_frame, &sink);
	}
	assert(sink.frames_ok == 2);
	assert(sink.frames_err == 0);
	assert(memcmp(dst, src, (size_t)frame_sz) == 0);

	free(slice64);
	free(src);
	free(dst);
}

/*
 * Multi-payload frame: camera splits a single video frame across two UVC bulk
 * payloads (first payload has EOF=0 and reaches dwMaxPayloadTransferSize;
 * second payload has a new UVC header with same FID and EOF=1).
 */
static void
test_multi_payload_frame_and_zlp(void)
{
	const int frame_sz = 2048;
	uint8_t dst[2048];
	uint8_t pkt[1024];
	struct uvideo_frame_buffer fb;
	struct test_sink sink = {0};

	memset(&fb, 0, sizeof(fb));
	fb.buf = dst;
	fb.buf_size = frame_sz;
	fb.bulk_max_payload = 1036; /* 12B header + 1024B data */

	/* Payload 1: 12B header (FID=1, EOF=0) + 500B (512B USB packet) + 524B short */
	pkt[0] = 12;
	pkt[1] = UVIDEO_SH_FLAG_FID;
	memset(pkt + 2, 0, 10);
	memset(pkt + 12, 0xAA, 500);
	uvideo_bulk_reassemble(&fb, pkt, 512, 512, 4096, on_frame, &sink);
	assert(fb.bulk_header_done == 1);

	memset(pkt, 0xBB, 524);
	uvideo_bulk_reassemble(&fb, pkt, 524, 512, 4096, on_frame, &sink);
	/* Payload 1 ended (short + hit bulk_max_payload), but EOF=0 -> frame still open */
	assert(fb.bulk_header_done == 0);
	assert(fb.offset == 1024);
	assert(sink.frames_ok == 0);

	/* Payload 2: exact 512B multiples -> terminated by ZLP (len == 0) */
	fb.bulk_max_payload = 4096;
	pkt[0] = 12;
	pkt[1] = UVIDEO_SH_FLAG_FID | UVIDEO_SH_FLAG_EOF;
	memset(pkt + 2, 0, 10);
	memset(pkt + 12, 0xCC, 500);
	uvideo_bulk_reassemble(&fb, pkt, 512, 512, 4096, on_frame, &sink);
	memset(pkt, 0xDD, 512);
	uvideo_bulk_reassemble(&fb, pkt, 512, 512, 4096, on_frame, &sink);
	/* Last 12 bytes to reach 2048, padded to 512? No: 500 + 512 + 12 = 1024 */
	memset(pkt, 0xEE, 12);
	/* Suppose device sends 12 bytes (short packet) -> completes immediately */
	uvideo_bulk_reassemble(&fb, pkt, 12, 512, 4096, on_frame, &sink);
	assert(sink.frames_ok == 1);
	assert(sink.frames_err == 0);

	/* Also verify ZLP termination when payload size is exact multiple of 512 */
	fb.buf_size = 1012; /* 12B header + 1000B data = 1012? Let's use 1012 + 12 = 1024B */
	fb.buf_size = 1012;
	memset(dst, 0, sizeof(dst));
	pkt[0] = 12;
	pkt[1] = UVIDEO_SH_FLAG_EOF;
	memset(pkt + 2, 0, 10);
	memset(pkt + 12, 0x55, 500);
	uvideo_bulk_reassemble(&fb, pkt, 512, 512, 4096, on_frame, &sink);
	memset(pkt, 0x66, 512);
	uvideo_bulk_reassemble(&fb, pkt, 512, 512, 4096, on_frame, &sink);
	assert(sink.frames_ok == 1); /* Still waiting for ZLP because 512 % 512 == 0 */
	uvideo_bulk_reassemble(&fb, pkt, 0, 512, 4096, on_frame, &sink);
	assert(sink.frames_ok == 2);
	assert(sink.frames_err == 0);
}

/*
 * UVC error flag and truncated frame handling must report error and reset
 * bulk payload state cleanly for the next frame.
 */
static void
test_error_and_truncated_payloads(void)
{
	uint8_t dst[1024];
	uint8_t pkt[512];
	struct uvideo_frame_buffer fb;
	struct test_sink sink = {0};

	memset(&fb, 0, sizeof(fb));
	fb.buf = dst;
	fb.buf_size = sizeof(dst);
	fb.bulk_max_payload = 2048;

	/* Payload with UVIDEO_SH_FLAG_ERR + EOF */
	pkt[0] = 12;
	pkt[1] = UVIDEO_SH_FLAG_ERR | UVIDEO_SH_FLAG_EOF;
	memset(pkt + 2, 0, 200);
	uvideo_bulk_reassemble(&fb, pkt, 212, 512, 4096, on_frame, &sink);
	assert(sink.frames_ok == 0);
	assert(sink.frames_err == 1);
	assert(fb.bulk_header_done == 0);

	/* Truncated uncompressed frame with EOF marks error */
	pkt[0] = 12;
	pkt[1] = UVIDEO_SH_FLAG_EOF;
	memset(pkt + 12, 0x77, 100);
	uvideo_bulk_reassemble(&fb, pkt, 112, 512, 4096, on_frame, &sink);
	assert(sink.frames_ok == 0);
	assert(sink.frames_err == 2);
	assert(fb.bulk_header_done == 0);
}

int
main(void)
{
	test_t2_nv12_4k_slices();
	test_multi_payload_frame_and_zlp();
	test_error_and_truncated_payloads();
	printf("uvideo_bulk_test: PASS\n");
	return (0);
}
