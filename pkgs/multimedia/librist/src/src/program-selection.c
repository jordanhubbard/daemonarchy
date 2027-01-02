/* librist. Copyright (c) 2024 SipRadius LLC. All right reserved.
 * Author: Richard Rawlins
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * VSF TR-06-4 Part 6 - RIST Transport Stream Program Selection (sender side).
 */

#include "program-selection.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <inttypes.h>
#include <stdatomic.h>
#include "pthread-shim.h"
#include "cjson/cJSON.h"

#define MAX_PROGRAMS         64
#define MAX_EMM_PIDS         16
#define MAX_ELEMENTARY_PIDS  64
#define MAX_SECTION_LEN      1024   /* 3-byte header + up to 1021 bytes */
#define MAX_SECTION_ASM      (MAX_PROGRAMS + 4)
#define MAX_PID_LIST         8192   /* hard cap to bound expanded ranges */
#define MAX_FLOWS_PER_PEER   64     /* bound contentSelection entries per peer */

/* program_number -> elementary PIDs (from PAT + PMT parsing) */
struct program_pid_map {
	uint16_t program_number;
	uint16_t pmt_pid;
	uint16_t pcr_pid;
	uint16_t elementary_pids[MAX_ELEMENTARY_PIDS];
	int elementary_pid_count;
	uint8_t pmt_version;
	bool pmt_version_valid;
};

/* Reassembly state for a PSI section that may span multiple TS packets */
struct section_asm {
	uint16_t pid;
	bool active;       /* slot allocated to this PID */
	bool collecting;   /* mid-section */
	size_t need;       /* total section length (3 + section_length), 0 = unknown */
	size_t have;
	uint8_t buf[MAX_SECTION_LEN];
};

/* Per-peer PSI cache (one MPTS per peer). */
struct psi_cache {
	uint8_t pat_version;
	bool pat_version_valid;
	struct program_pid_map programs[MAX_PROGRAMS];
	int program_count;

	uint8_t cat_version;
	bool cat_version_valid;
	uint16_t emm_pids[MAX_EMM_PIDS];
	int emm_pid_count;

	struct section_asm asm_slots[MAX_SECTION_ASM];
};

/* Per-flow selection (one contentSelection array entry). */
struct flow_selection {
	uint16_t udp_port;
	char *destination_ip;       /* optional */
	char *source_ip;            /* optional */
	uint16_t *requested_programs;   /* 0-terminated */
	uint16_t *blocked_programs;     /* 0-terminated */
	uint16_t *requested_pids;       /* 0-terminated, ranges expanded */
	uint16_t *blocked_pids;         /* 0-terminated, ranges expanded */
	struct flow_selection *next;
};

struct peer_program_selection {
	uintptr_t peer_key;
	bool has_selection;
	struct flow_selection *flows;
	struct psi_cache psi;
	pthread_mutex_t lock;       /* protects flows + psi */
	struct peer_program_selection *next;
};

/* Global registry of per-peer selections. */
static struct peer_program_selection *program_selections = NULL;
#if !defined(_WIN32) || HAVE_PTHREADS
static pthread_mutex_t program_selection_lock = PTHREAD_MUTEX_INITIALIZER;
#else
static pthread_mutex_t program_selection_lock;
static INIT_ONCE program_selection_once = INIT_ONCE_STATIC_INIT;
#endif
static atomic_bool program_selection_initialized;

/* Number of peers that currently have a selection. Updated under the global
 * lock but read lock-free as a fast path on the per-packet send path so the
 * common "no program selection anywhere" case never touches the mutex. A stale
 * read is benign (at worst one extra/missed packet of filtering). */
static atomic_int active_selection_count;

static void registry_lock(void)
{
#if defined(_WIN32) && !HAVE_PTHREADS
	init_mutex_once(&program_selection_lock, &program_selection_once);
#endif
	pthread_mutex_lock(&program_selection_lock);
}

/* ---- forward declarations ---- */
static struct peer_program_selection *find_peer_locked(uintptr_t peer_key);
static void free_flow_list(struct flow_selection *flow);
static struct flow_selection *parse_content_selection(cJSON *content_selection);
static uint16_t *parse_pid_array(cJSON *json_array);
static uint16_t *parse_program_array(cJSON *json_array);
static void psi_reset(struct psi_cache *psi);
static const uint8_t *psi_section_feed(struct psi_cache *psi, const uint8_t *packet,
                                       uint16_t pid, size_t *section_len);
static void parse_pat_section(struct psi_cache *psi, const uint8_t *s, size_t len);
static void parse_cat_section(struct psi_cache *psi, const uint8_t *s, size_t len);
static void parse_pmt_section(struct psi_cache *psi, const uint8_t *s, size_t len, uint16_t pmt_pid);
static bool is_pmt_pid(const struct psi_cache *psi, uint16_t pid);
static bool is_emm_pid(const struct psi_cache *psi, uint16_t pid);
static bool pid_belongs_to_program(const struct psi_cache *psi, uint16_t pid, uint16_t program_number);
static bool should_include_pid(const struct psi_cache *psi,
                               const struct flow_selection *flow, uint16_t pid);

/* =========================================================================
 * Public API
 * ========================================================================= */

int program_selection_init(void)
{
	registry_lock();
	if (!atomic_load(&program_selection_initialized)) {
		program_selections = NULL;
		atomic_store(&program_selection_initialized, true);
	}
	pthread_mutex_unlock(&program_selection_lock);
	return 0;
}

int program_selection_add_peer(uintptr_t peer_key, const char *json_content)
{
	if (!json_content || !atomic_load(&program_selection_initialized))
		return -1;

	cJSON *json = cJSON_Parse(json_content);
	if (!json)
		return -1;

	cJSON *content_selection = cJSON_GetObjectItem(json, "contentSelection");
	if (!content_selection || !cJSON_IsArray(content_selection)) {
		cJSON_Delete(json);
		return -1;
	}

	struct flow_selection *flows = parse_content_selection(content_selection);
	cJSON_Delete(json);
	if (!flows)
		return -1;   /* nothing usable parsed */

	registry_lock();

	struct peer_program_selection *sel = find_peer_locked(peer_key);
	if (sel) {
		/* Swap in the new flow list under the peer lock; keep the PSI cache
		 * (same transport stream) so we don't relearn PAT/CAT/PMT. */
		pthread_mutex_lock(&sel->lock);
		free_flow_list(sel->flows);
		sel->flows = flows;
		sel->has_selection = true;
		pthread_mutex_unlock(&sel->lock);
		pthread_mutex_unlock(&program_selection_lock);
		return 0;
	}

	sel = calloc(1, sizeof(*sel));
	if (!sel) {
		pthread_mutex_unlock(&program_selection_lock);
		free_flow_list(flows);
		return -1;
	}
	sel->peer_key = peer_key;
	sel->has_selection = true;
	sel->flows = flows;
	pthread_mutex_init(&sel->lock, NULL);
	psi_reset(&sel->psi);
	sel->next = program_selections;
	program_selections = sel;
	atomic_fetch_add(&active_selection_count, 1);

	pthread_mutex_unlock(&program_selection_lock);
	return 0;
}

int program_selection_remove_peer(uintptr_t peer_key)
{
	if (!atomic_load(&program_selection_initialized))
		return -1;

	registry_lock();
	struct peer_program_selection *cur = program_selections, *prev = NULL;
	while (cur) {
		if (cur->peer_key == peer_key) {
			if (prev)
				prev->next = cur->next;
			else
				program_selections = cur->next;
			if (atomic_load(&active_selection_count) > 0)
				atomic_fetch_sub(&active_selection_count, 1);
			pthread_mutex_unlock(&program_selection_lock);

			/* Drain any in-flight filter that holds this peer's lock. */
			pthread_mutex_lock(&cur->lock);
			free_flow_list(cur->flows);
			pthread_mutex_unlock(&cur->lock);
			pthread_mutex_destroy(&cur->lock);
			free(cur);
			return 0;
		}
		prev = cur;
		cur = cur->next;
	}
	pthread_mutex_unlock(&program_selection_lock);
	return -1;
}

bool program_selection_peer_has_selection(uintptr_t peer_key)
{
	if (!atomic_load(&program_selection_initialized))
		return false;
	/* Lock-free fast path: skip the mutex when no peer has a selection. */
	if (atomic_load(&active_selection_count) == 0)
		return false;
	registry_lock();
	struct peer_program_selection *sel = find_peer_locked(peer_key);
	bool has = (sel && sel->has_selection);
	pthread_mutex_unlock(&program_selection_lock);
	return has;
}

int program_selection_get_peer_count(void)
{
	if (!atomic_load(&program_selection_initialized))
		return 0;
	int count = 0;
	registry_lock();
	for (struct peer_program_selection *c = program_selections; c; c = c->next)
		if (c->has_selection)
			count++;
	pthread_mutex_unlock(&program_selection_lock);
	return count;
}

void program_selection_cleanup(void)
{
	if (!atomic_load(&program_selection_initialized))
		return;
	registry_lock();
	struct peer_program_selection *cur = program_selections;
	program_selections = NULL;
	atomic_store(&program_selection_initialized, false);
	atomic_store(&active_selection_count, 0);
	pthread_mutex_unlock(&program_selection_lock);

	while (cur) {
		struct peer_program_selection *next = cur->next;
		pthread_mutex_lock(&cur->lock);
		free_flow_list(cur->flows);
		pthread_mutex_unlock(&cur->lock);
		pthread_mutex_destroy(&cur->lock);
		free(cur);
		cur = next;
	}
}

void program_selection_debug_dump(void)
{
	if (!atomic_load(&program_selection_initialized))
		return;
	registry_lock();
	int count = 0;
	for (struct peer_program_selection *c = program_selections; c; c = c->next) {
		if (!c->has_selection)
			continue;
		count++;
		int flows = 0;
		for (struct flow_selection *f = c->flows; f; f = f->next)
			flows++;
		printf("Program Selection Peer %" PRIxPTR ": %d flow(s)\n", c->peer_key, flows);
	}
	printf("Total peers with program selection: %d\n", count);
	pthread_mutex_unlock(&program_selection_lock);
}

int filter_and_compress_for_peer(const uint8_t *input_data, size_t input_len,
                                uint8_t *output_data, size_t *output_len,
                                size_t max_output_len, uintptr_t peer_key,
                                uint16_t udp_port)
{
	if (!output_len)
		return -1;

	if (!input_data || input_len == 0) {
		*output_len = 0;
		return 0;
	}
	if (!output_data || input_len > max_output_len)
		return -1;

	/* Default: pass through unchanged. */
	memcpy(output_data, input_data, input_len);
	*output_len = input_len;

	/* Only filter well-formed MPEG-TS. */
	if (input_len % 188 != 0 || input_data[0] != 0x47)
		return 0;

	registry_lock();
	struct peer_program_selection *sel = find_peer_locked(peer_key);
	if (!sel || !sel->has_selection || !sel->flows) {
		pthread_mutex_unlock(&program_selection_lock);
		return 0;
	}
	pthread_mutex_lock(&sel->lock);
	pthread_mutex_unlock(&program_selection_lock);

	/* Choose the flow: single entry wins regardless of port (common case);
	 * otherwise match UDPPort, falling back to a port-agnostic (0) entry. */
	struct flow_selection *flow = NULL;
	if (sel->flows && !sel->flows->next) {
		flow = sel->flows;
	} else {
		struct flow_selection *wildcard = NULL;
		for (struct flow_selection *f = sel->flows; f; f = f->next) {
			if (f->udp_port == udp_port) { flow = f; break; }
			if (f->udp_port == 0 && !wildcard) wildcard = f;
		}
		if (!flow)
			flow = wildcard;
	}
	if (!flow) {
		pthread_mutex_unlock(&sel->lock);
		return 0;   /* no selection for this flow */
	}

	struct psi_cache *psi = &sel->psi;
	size_t num_packets = input_len / 188;
	for (size_t i = 0; i < num_packets; i++) {
		uint8_t *packet = output_data + (i * 188);
		if (packet[0] != 0x47)
			continue;
		uint16_t pid = ((packet[1] & 0x1F) << 8) | packet[2];

		/* Learn PSI (handles multi-packet sections). */
		if (pid == 0x0000 || pid == 0x0001 || is_pmt_pid(psi, pid)) {
			size_t slen = 0;
			const uint8_t *section = psi_section_feed(psi, packet, pid, &slen);
			if (section) {
				if (pid == 0x0000)
					parse_pat_section(psi, section, slen);
				else if (pid == 0x0001)
					parse_cat_section(psi, section, slen);
				else
					parse_pmt_section(psi, section, slen, pid);
			}
		}

		if (!should_include_pid(psi, flow, pid)) {
			/* Replace with a standard NULL packet (PID 0x1FFF). The header
			 * must equal 0x1FFF exactly so suppress_null_packets() matches. */
			packet[1] = 0x1F;
			packet[2] = 0xFF;
			packet[3] = 0x10;   /* scrambling=0, AFC=payload-only, CC=0 */
			memset(&packet[4], 0xFF, 184);
		}
	}

	pthread_mutex_unlock(&sel->lock);
	return 0;
}

/* =========================================================================
 * JSON parsing
 * ========================================================================= */

static struct flow_selection *parse_content_selection(cJSON *content_selection)
{
	struct flow_selection *head = NULL, *tail = NULL;
	int n = cJSON_GetArraySize(content_selection);
	if (n > MAX_FLOWS_PER_PEER)
		n = MAX_FLOWS_PER_PEER;   /* bound entries from an untrusted keepalive */
	for (int i = 0; i < n; i++) {
		cJSON *entry = cJSON_GetArrayItem(content_selection, i);
		if (!entry || !cJSON_IsObject(entry))
			continue;

		struct flow_selection *fs = calloc(1, sizeof(*fs));
		if (!fs)
			continue;

		cJSON *udp_port = cJSON_GetObjectItem(entry, "UDPPort");
		if (udp_port && cJSON_IsNumber(udp_port))
			fs->udp_port = (uint16_t)cJSON_GetNumberValue(udp_port);

		cJSON *dest_ip = cJSON_GetObjectItem(entry, "DestinationIP");
		if (dest_ip && cJSON_IsString(dest_ip) && cJSON_GetStringValue(dest_ip))
			fs->destination_ip = strdup(cJSON_GetStringValue(dest_ip));

		cJSON *src_ip = cJSON_GetObjectItem(entry, "SourceIP");
		if (src_ip && cJSON_IsString(src_ip) && cJSON_GetStringValue(src_ip))
			fs->source_ip = strdup(cJSON_GetStringValue(src_ip));

		fs->requested_programs = parse_program_array(cJSON_GetObjectItem(entry, "requestedPrograms"));
		fs->blocked_programs   = parse_program_array(cJSON_GetObjectItem(entry, "blockedPrograms"));
		fs->requested_pids     = parse_pid_array(cJSON_GetObjectItem(entry, "requestedPIDs"));
		fs->blocked_pids       = parse_pid_array(cJSON_GetObjectItem(entry, "blockedPIDs"));

		if (tail)
			tail->next = fs;
		else
			head = fs;
		tail = fs;
	}
	return head;
}

/* Parse a single PID token into [lo,hi]. Returns false if invalid.
 * Accepts decimal ("100"), hex ("0x110"), and ranges ("100-200", "0x100-0x10F"). */
static bool parse_pid_token(const char *s, long *lo, long *hi)
{
	if (!s || !*s)
		return false;

	const char *dash = strchr(s, '-');
	char tmp[64];
	if (strlen(s) >= sizeof(tmp))
		return false;

	if (dash) {
		size_t lo_len = (size_t)(dash - s);
		if (lo_len == 0 || lo_len >= sizeof(tmp))
			return false;
		memcpy(tmp, s, lo_len);
		tmp[lo_len] = '\0';
		char *end = NULL;
		int base_lo = (strncmp(tmp, "0x", 2) == 0 || strncmp(tmp, "0X", 2) == 0) ? 16 : 10;
		long a = strtol(tmp, &end, base_lo);
		if (!end || *end != '\0')
			return false;
		const char *hs = dash + 1;
		int base_hi = (strncmp(hs, "0x", 2) == 0 || strncmp(hs, "0X", 2) == 0) ? 16 : 10;
		long b = strtol(hs, &end, base_hi);
		if (!end || *end != '\0')
			return false;
		if (a < 0 || b < 0 || a > 8191 || b > 8191 || a > b)
			return false;   /* invalid range per spec */
		*lo = a;
		*hi = b;
		return true;
	}

	char *end = NULL;
	int base = (strncmp(s, "0x", 2) == 0 || strncmp(s, "0X", 2) == 0) ? 16 : 10;
	long v = strtol(s, &end, base);
	if (!end || *end != '\0')
		return false;
	if (v < 0 || v > 8191)
		return false;
	*lo = *hi = v;
	return true;
}

static uint16_t *pid_list_append(uint16_t *arr, size_t *n, size_t *cap, uint16_t v)
{
	if (v == 0)
		return arr;   /* PID 0 (PAT) is mandatory anyway; avoid 0-terminator clash */
	if (*n + 2 > *cap) {
		size_t ncap = *cap ? *cap * 2 : 16;
		uint16_t *na = realloc(arr, ncap * sizeof(uint16_t));
		if (!na)
			return arr;
		arr = na;
		*cap = ncap;
	}
	arr[(*n)++] = v;
	return arr;
}

static uint16_t *parse_pid_array(cJSON *json_array)
{
	if (!json_array || !cJSON_IsArray(json_array))
		return NULL;

	uint16_t *arr = NULL;
	size_t n = 0, cap = 0;
	int size = cJSON_GetArraySize(json_array);
	for (int i = 0; i < size && n < MAX_PID_LIST; i++) {
		cJSON *item = cJSON_GetArrayItem(json_array, i);
		if (!item)
			continue;
		long lo = 0, hi = 0;
		bool ok = false;
		if (cJSON_IsString(item)) {
			ok = parse_pid_token(cJSON_GetStringValue(item), &lo, &hi);
		} else if (cJSON_IsNumber(item)) {
			double d = cJSON_GetNumberValue(item);
			if (d >= 0 && d <= 8191 && d == (double)(long)d) {
				lo = hi = (long)d;
				ok = true;
			}
		}
		if (!ok)
			continue;   /* ignore invalid items (spec 4.2) */
		for (long v = lo; v <= hi && n < MAX_PID_LIST; v++)
			arr = pid_list_append(arr, &n, &cap, (uint16_t)v);
	}

	if (n == 0) {
		free(arr);
		return NULL;
	}
	/* NUL-terminate */
	if (n + 1 > cap) {
		uint16_t *na = realloc(arr, (n + 1) * sizeof(uint16_t));
		if (!na) { free(arr); return NULL; }
		arr = na;
	}
	arr[n] = 0;
	return arr;
}

static uint16_t *parse_program_array(cJSON *json_array)
{
	if (!json_array || !cJSON_IsArray(json_array))
		return NULL;

	int size = cJSON_GetArraySize(json_array);
	if (size == 0)
		return NULL;

	uint16_t *arr = calloc(size + 1, sizeof(uint16_t));
	if (!arr)
		return NULL;

	int count = 0;
	for (int i = 0; i < size; i++) {
		cJSON *item = cJSON_GetArrayItem(json_array, i);
		if (!item || !cJSON_IsNumber(item))
			continue;
		double v = cJSON_GetNumberValue(item);
		if (v >= 1 && v <= 65535 && v == (double)(int)v)
			arr[count++] = (uint16_t)v;
	}
	arr[count] = 0;
	if (count == 0) {
		free(arr);
		return NULL;
	}
	return arr;
}

/* =========================================================================
 * PSI section reassembly + parsing
 * ========================================================================= */

static void psi_reset(struct psi_cache *psi)
{
	memset(psi, 0, sizeof(*psi));
}

static struct section_asm *asm_get(struct psi_cache *psi, uint16_t pid)
{
	struct section_asm *free_slot = NULL;
	for (int i = 0; i < MAX_SECTION_ASM; i++) {
		if (psi->asm_slots[i].active && psi->asm_slots[i].pid == pid)
			return &psi->asm_slots[i];
		if (!psi->asm_slots[i].active && !free_slot)
			free_slot = &psi->asm_slots[i];
	}
	if (free_slot) {
		memset(free_slot, 0, sizeof(*free_slot));
		free_slot->active = true;
		free_slot->pid = pid;
		return free_slot;
	}
	return NULL;
}

/* Feed one TS packet into the PSI reassembler for @pid. When a complete section
 * is available, returns a pointer to it (starting at table_id) and sets
 * *section_len; otherwise returns NULL. */
static const uint8_t *psi_section_feed(struct psi_cache *psi, const uint8_t *packet,
                                       uint16_t pid, size_t *section_len)
{
	*section_len = 0;
	struct section_asm *as = asm_get(psi, pid);
	if (!as)
		return NULL;

	uint8_t afc = (packet[3] >> 4) & 0x03;
	int off = 4;
	if (afc == 0x02)
		return NULL;             /* adaptation only, no payload */
	if (afc == 0x03)
		off += 1 + packet[4];    /* skip adaptation field */
	if (off >= 188)
		return NULL;

	bool pusi = (packet[1] & 0x40) != 0;
	const uint8_t *payload = packet + off;
	size_t payload_len = 188 - off;

	if (pusi) {
		/* pointer_field then the start of a section */
		uint8_t pointer = payload[0];
		if ((size_t)(1 + pointer) >= payload_len)
			return NULL;
		const uint8_t *start = payload + 1 + pointer;
		size_t avail = payload_len - 1 - pointer;
		as->collecting = true;
		as->have = 0;
		as->need = 0;
		size_t copy = avail < MAX_SECTION_LEN ? avail : MAX_SECTION_LEN;
		memcpy(as->buf, start, copy);
		as->have = copy;
	} else {
		if (!as->collecting)
			return NULL;
		size_t space = MAX_SECTION_LEN - as->have;
		size_t copy = payload_len < space ? payload_len : space;
		memcpy(as->buf + as->have, payload, copy);
		as->have += copy;
	}

	if (as->need == 0 && as->have >= 3) {
		uint16_t section_length = ((as->buf[1] & 0x0F) << 8) | as->buf[2];
		as->need = (size_t)section_length + 3;
		if (as->need > MAX_SECTION_LEN) {
			as->collecting = false;   /* too large, drop */
			as->need = 0;
			return NULL;
		}
	}

	if (as->need > 0 && as->have >= as->need) {
		as->collecting = false;
		*section_len = as->need;
		return as->buf;
	}
	return NULL;
}

static void parse_pat_section(struct psi_cache *psi, const uint8_t *s, size_t len)
{
	if (len < 8 || s[0] != 0x00)
		return;
	uint16_t section_length = ((s[1] & 0x0F) << 8) | s[2];
	if ((size_t)section_length + 3 > len || section_length < 9)
		return;
	uint8_t version = (s[5] >> 1) & 0x1F;
	bool current = s[5] & 0x01;
	if (!current)
		return;
	if (psi->pat_version_valid && psi->pat_version == version)
		return;

	psi->program_count = 0;
	int data_len = section_length - 5 - 4;   /* minus header tail and CRC */
	const uint8_t *data = &s[8];
	for (int i = 0; i + 4 <= data_len && psi->program_count < MAX_PROGRAMS; i += 4) {
		uint16_t program_number = (data[i] << 8) | data[i + 1];
		uint16_t pmt_pid = ((data[i + 2] & 0x1F) << 8) | data[i + 3];
		if (program_number == 0)
			continue;   /* network PID, not a program */
		struct program_pid_map *prog = &psi->programs[psi->program_count++];
		prog->program_number = program_number;
		prog->pmt_pid = pmt_pid;
		prog->pcr_pid = 0x1FFF;
		prog->elementary_pid_count = 0;
		prog->pmt_version_valid = false;
	}
	psi->pat_version = version;
	psi->pat_version_valid = true;
}

static void parse_cat_section(struct psi_cache *psi, const uint8_t *s, size_t len)
{
	if (len < 8 || s[0] != 0x01)
		return;
	uint16_t section_length = ((s[1] & 0x0F) << 8) | s[2];
	if ((size_t)section_length + 3 > len || section_length < 9)
		return;
	uint8_t version = (s[5] >> 1) & 0x1F;
	bool current = s[5] & 0x01;
	if (!current)
		return;
	if (psi->cat_version_valid && psi->cat_version == version)
		return;

	psi->emm_pid_count = 0;
	int data_len = section_length - 5 - 4;
	const uint8_t *data = &s[8];
	for (int i = 0; i + 2 <= data_len && psi->emm_pid_count < MAX_EMM_PIDS;) {
		uint8_t tag = data[i];
		uint8_t dlen = data[i + 1];
		if (i + 2 + dlen > data_len)
			break;
		if (tag == 0x09 && dlen >= 4) {
			uint16_t emm_pid = ((data[i + 4] & 0x1F) << 8) | data[i + 5];
			psi->emm_pids[psi->emm_pid_count++] = emm_pid;
		}
		i += 2 + dlen;
	}
	psi->cat_version = version;
	psi->cat_version_valid = true;
}

static struct program_pid_map *find_program_by_pmt_pid(struct psi_cache *psi, uint16_t pmt_pid)
{
	for (int i = 0; i < psi->program_count; i++)
		if (psi->programs[i].pmt_pid == pmt_pid)
			return &psi->programs[i];
	return NULL;
}

static void parse_pmt_section(struct psi_cache *psi, const uint8_t *s, size_t len, uint16_t pmt_pid)
{
	if (len < 12 || s[0] != 0x02)
		return;
	uint16_t section_length = ((s[1] & 0x0F) << 8) | s[2];
	if ((size_t)section_length + 3 > len || section_length < 13)
		return;
	uint16_t program_number = (s[3] << 8) | s[4];
	uint8_t version = (s[5] >> 1) & 0x1F;
	bool current = s[5] & 0x01;
	if (!current)
		return;

	struct program_pid_map *prog = find_program_by_pmt_pid(psi, pmt_pid);
	if (!prog || prog->program_number != program_number)
		return;
	if (prog->pmt_version_valid && prog->pmt_version == version)
		return;

	prog->pcr_pid = ((s[8] & 0x1F) << 8) | s[9];
	uint16_t prog_info_len = ((s[10] & 0x0F) << 8) | s[11];
	prog->elementary_pid_count = 0;
	int pos = 12 + prog_info_len;
	/* CRC starts at (total section length - 4). 'len' already includes the
	 * 3-byte table header, so this is len-4 (not section_length-4). */
	int end = (int)len - 4;
	while (pos + 5 <= end && prog->elementary_pid_count < MAX_ELEMENTARY_PIDS) {
		uint16_t es_pid = ((s[pos + 1] & 0x1F) << 8) | s[pos + 2];
		uint16_t es_info_len = ((s[pos + 3] & 0x0F) << 8) | s[pos + 4];
		prog->elementary_pids[prog->elementary_pid_count++] = es_pid;
		pos += 5 + es_info_len;
	}
	prog->pmt_version = version;
	prog->pmt_version_valid = true;
}

/* =========================================================================
 * Filtering rules (spec section 4.2 / 4.3)
 * ========================================================================= */

static bool is_pmt_pid(const struct psi_cache *psi, uint16_t pid)
{
	for (int i = 0; i < psi->program_count; i++)
		if (psi->programs[i].pmt_pid == pid)
			return true;
	return false;
}

static bool is_emm_pid(const struct psi_cache *psi, uint16_t pid)
{
	for (int i = 0; i < psi->emm_pid_count; i++)
		if (psi->emm_pids[i] == pid)
			return true;
	return false;
}

static bool pid_belongs_to_program(const struct psi_cache *psi, uint16_t pid, uint16_t program_number)
{
	for (int i = 0; i < psi->program_count; i++) {
		const struct program_pid_map *prog = &psi->programs[i];
		if (prog->program_number != program_number)
			continue;
		if (prog->pcr_pid == pid && prog->pcr_pid != 0x1FFF)
			return true;
		for (int j = 0; j < prog->elementary_pid_count; j++)
			if (prog->elementary_pids[j] == pid)
				return true;
		return false;
	}
	return false;
}

static bool pid_in_list(const uint16_t *list, uint16_t pid)
{
	if (!list)
		return false;
	for (int i = 0; list[i] != 0; i++)
		if (list[i] == pid)
			return true;
	return false;
}

static bool should_include_pid(const struct psi_cache *psi,
                               const struct flow_selection *flow, uint16_t pid)
{
	if (!flow)
		return true;

	/* Section 4.3: mandatory PIDs always pass (PAT/CAT/PSI-SI, PMTs, EMMs). */
	if (pid <= 0x1F)
		return true;
	if (is_pmt_pid(psi, pid))
		return true;
	if (is_emm_pid(psi, pid))
		return true;

	/* Explicit requested PID wins over blocked (spec 4.2). */
	if (pid_in_list(flow->requested_pids, pid))
		return true;
	/* Explicit blocked PID excludes, even if part of a requested program. */
	if (pid_in_list(flow->blocked_pids, pid))
		return false;

	/* Program-based inclusion. */
	if (flow->requested_programs) {
		for (int i = 0; flow->requested_programs[i] != 0; i++)
			if (pid_belongs_to_program(psi, pid, flow->requested_programs[i]))
				return true;
		return false;   /* requestedPrograms present -> exclude everything else */
	}

	if (flow->blocked_programs) {
		for (int i = 0; flow->blocked_programs[i] != 0; i++)
			if (pid_belongs_to_program(psi, pid, flow->blocked_programs[i]))
				return false;
	}

	/* If only specific PIDs were requested, exclude the rest. */
	if (flow->requested_pids)
		return false;

	/* Otherwise (no program/PID requests, or only blocks) include by default. */
	return true;
}

/* =========================================================================
 * Internal helpers
 * ========================================================================= */

static struct peer_program_selection *find_peer_locked(uintptr_t peer_key)
{
	for (struct peer_program_selection *c = program_selections; c; c = c->next)
		if (c->peer_key == peer_key)
			return c;
	return NULL;
}

static void free_flow_list(struct flow_selection *flow)
{
	while (flow) {
		struct flow_selection *next = flow->next;
		free(flow->destination_ip);
		free(flow->source_ip);
		free(flow->requested_programs);
		free(flow->blocked_programs);
		free(flow->requested_pids);
		free(flow->blocked_pids);
		free(flow);
		flow = next;
	}
}
