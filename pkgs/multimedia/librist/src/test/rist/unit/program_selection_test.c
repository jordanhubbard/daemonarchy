/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * VSF TR-06-4 Part 6 - RIST Transport Stream Program Selection unit test.
 *
 * Exercises the sender-side filter engine (program-selection.c) end to end
 * through its public API: parse a contentSelection request, run a synthetic
 * MPTS (PAT + two PMTs + elementary packets) through the filter, and assert
 * that only the selected content survives while non-selected PIDs are replaced
 * by NULL packets (PID 0x1FFF). Also covers PID ranges, blockedPIDs, invalid
 * input, and add/remove lifecycle. No cmocka; compiles the module directly.
 */

#include "program-selection.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define TS 188

static int failures = 0;
#define CHECK(cond, msg) do { \
	if (!(cond)) { fprintf(stderr, "FAIL: %s\n", (msg)); failures++; } \
} while (0)

/* Build a PSI TS packet (PUSI set, pointer_field 0) carrying @section. */
static void psi_packet(uint8_t *pkt, uint16_t pid, const uint8_t *section, size_t slen)
{
	memset(pkt, 0xFF, TS);
	pkt[0] = 0x47;
	pkt[1] = 0x40 | ((pid >> 8) & 0x1F);   /* PUSI=1 */
	pkt[2] = pid & 0xFF;
	pkt[3] = 0x10;                          /* AFC=payload only, CC=0 */
	pkt[4] = 0x00;                          /* pointer_field */
	if (slen > TS - 5)
		slen = TS - 5;
	memcpy(&pkt[5], section, slen);
}

/* Build an elementary-stream TS packet (no PUSI needed for the test). */
static void es_packet(uint8_t *pkt, uint16_t pid)
{
	memset(pkt, 0xFF, TS);
	pkt[0] = 0x47;
	pkt[1] = (pid >> 8) & 0x1F;
	pkt[2] = pid & 0xFF;
	pkt[3] = 0x10;
}

static uint16_t pkt_pid(const uint8_t *pkt)
{
	return ((pkt[1] & 0x1F) << 8) | pkt[2];
}

/* PAT with two programs: prog1->pmt 0x1000, prog2->pmt 0x1001. */
static size_t build_pat(uint8_t *s)
{
	uint8_t prog[8] = {
		0x00, 0x01, 0xF0, 0x00,   /* prog 1 -> PMT 0x1000 */
		0x00, 0x02, 0xF0, 0x01,   /* prog 2 -> PMT 0x1001 */
	};
	uint16_t section_length = 5 + sizeof(prog) + 4;   /* tail + entries + CRC */
	s[0] = 0x00;
	s[1] = 0xB0 | ((section_length >> 8) & 0x0F);
	s[2] = section_length & 0xFF;
	s[3] = 0x00; s[4] = 0x01;   /* transport_stream_id */
	s[5] = 0xC1;                /* version 0, current */
	s[6] = 0x00; s[7] = 0x00;
	memcpy(&s[8], prog, sizeof(prog));
	memset(&s[8 + sizeof(prog)], 0x00, 4);   /* CRC (not validated) */
	return 3 + section_length;
}

/* PMT for one program with PCR pid and two elementary pids. */
static size_t build_pmt(uint8_t *s, uint16_t program_number, uint16_t pcr_pid,
                        uint16_t es1, uint16_t es2)
{
	uint8_t es[10] = {
		0x02, (uint8_t)(0xE0 | (es1 >> 8)), (uint8_t)(es1 & 0xFF), 0xF0, 0x00,
		0x03, (uint8_t)(0xE0 | (es2 >> 8)), (uint8_t)(es2 & 0xFF), 0xF0, 0x00,
	};
	/* tail(5: prog_num2+ver1+secnum1+lastsec1) + pcr(2)+proginfo(2) + es + CRC(4) */
	uint16_t section_length = 5 + 4 + (uint16_t)sizeof(es) + 4;
	s[0] = 0x02;
	s[1] = 0xB0 | ((section_length >> 8) & 0x0F);
	s[2] = section_length & 0xFF;
	s[3] = (program_number >> 8) & 0xFF;
	s[4] = program_number & 0xFF;
	s[5] = 0xC1;
	s[6] = 0x00; s[7] = 0x00;
	s[8] = 0xE0 | ((pcr_pid >> 8) & 0x1F);
	s[9] = pcr_pid & 0xFF;
	s[10] = 0xF0; s[11] = 0x00;   /* program_info_length = 0 */
	memcpy(&s[12], es, sizeof(es));
	memset(&s[12 + sizeof(es)], 0x00, 4);   /* CRC */
	return 3 + section_length;
}

/* Assemble the 7-packet MPTS used by the tests. */
static void build_mpts(uint8_t buf[7 * TS])
{
	uint8_t section[64];
	size_t n;

	n = build_pat(section);
	psi_packet(&buf[0 * TS], 0x0000, section, n);

	n = build_pmt(section, 1, 0x0100, 0x0101, 0x0102);
	psi_packet(&buf[1 * TS], 0x1000, section, n);

	n = build_pmt(section, 2, 0x0200, 0x0201, 0x0202);
	psi_packet(&buf[2 * TS], 0x1001, section, n);

	es_packet(&buf[3 * TS], 0x0101);
	es_packet(&buf[4 * TS], 0x0102);
	es_packet(&buf[5 * TS], 0x0201);
	es_packet(&buf[6 * TS], 0x0202);
}

static int run_filter(uint32_t peer_id, const char *json, uint8_t out[7 * TS])
{
	uint8_t in[7 * TS];
	build_mpts(in);
	if (program_selection_add_peer(peer_id, json) != 0)
		return -1;
	size_t out_len = 0;
	int r = filter_and_compress_for_peer(in, sizeof(in), out, &out_len,
	                                     sizeof(in), peer_id, 0);
	if (r != 0 || out_len != sizeof(in))
		return -1;
	return 0;
}

int main(void)
{
	program_selection_init();

	uint8_t out[7 * TS] = {0};

	/* --- Test 1: requestedPrograms=[1] keeps prog1, nulls prog2 --- */
	const char *sel_prog1 =
		"{\"contentSelection\":[{\"UDPPort\":5000,\"requestedPrograms\":[1]}]}";
	CHECK(run_filter(1001, sel_prog1, out) == 0, "filter prog1 selection");
	CHECK(pkt_pid(&out[0 * TS]) == 0x0000, "PAT preserved");
	CHECK(pkt_pid(&out[1 * TS]) == 0x1000, "PMT1 preserved");
	CHECK(pkt_pid(&out[2 * TS]) == 0x1001, "PMT2 preserved");
	CHECK(pkt_pid(&out[3 * TS]) == 0x0101, "prog1 video kept");
	CHECK(pkt_pid(&out[4 * TS]) == 0x0102, "prog1 audio kept");
	CHECK(pkt_pid(&out[5 * TS]) == 0x1FFF, "prog2 video nulled");
	CHECK(pkt_pid(&out[6 * TS]) == 0x1FFF, "prog2 audio nulled");

	/* --- Test 2: requestedPIDs range "0x201-0x202" keeps only those ES --- */
	const char *sel_range =
		"{\"contentSelection\":[{\"UDPPort\":5000,"
		"\"requestedPIDs\":[\"0x201-0x202\"]}]}";
	CHECK(run_filter(1001, sel_range, out) == 0, "filter pid range selection");
	CHECK(pkt_pid(&out[0 * TS]) == 0x0000, "PAT preserved (range)");
	CHECK(pkt_pid(&out[3 * TS]) == 0x1FFF, "0x101 nulled (not requested)");
	CHECK(pkt_pid(&out[4 * TS]) == 0x1FFF, "0x102 nulled (not requested)");
	CHECK(pkt_pid(&out[5 * TS]) == 0x0201, "0x201 kept (range lo)");
	CHECK(pkt_pid(&out[6 * TS]) == 0x0202, "0x202 kept (range hi)");

	/* --- Test 3: requestedPrograms=[1] + blockedPIDs=[0x102] --- */
	const char *sel_block =
		"{\"contentSelection\":[{\"UDPPort\":5000,"
		"\"requestedPrograms\":[1],\"blockedPIDs\":[\"0x102\"]}]}";
	CHECK(run_filter(1001, sel_block, out) == 0, "filter blockedPIDs selection");
	CHECK(pkt_pid(&out[3 * TS]) == 0x0101, "prog1 video kept (blocked test)");
	CHECK(pkt_pid(&out[4 * TS]) == 0x1FFF, "prog1 audio blocked by blockedPIDs");

	/* --- Test 4: lifecycle + invalid input --- */
	CHECK(program_selection_peer_has_selection(1001) == true, "peer has selection");
	CHECK(program_selection_add_peer(2002, "{}") != 0, "missing contentSelection rejected");
	CHECK(program_selection_add_peer(2002, "not json") != 0, "invalid json rejected");
	CHECK(program_selection_peer_has_selection(2002) == false, "no selection for 2002");
	CHECK(program_selection_remove_peer(1001) == 0, "remove peer 1001");
	CHECK(program_selection_peer_has_selection(1001) == false, "selection cleared after remove");

	program_selection_cleanup();

	if (failures == 0)
		printf("program_selection_test: all checks passed\n");
	else
		fprintf(stderr, "program_selection_test: %d check(s) failed\n", failures);
	return failures ? 1 : 0;
}
