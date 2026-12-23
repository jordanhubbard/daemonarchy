#include "modulep.h"

void modulep_init(struct modulep *m, void *buf, size_t cap) {
	m->buf = buf;
	m->cap = cap;
	m->len = 0;
	m->overflow = 0;
}

static void put32(uint8_t *p, uint32_t v) {
	for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

void modulep_add(struct modulep *m, uint32_t type, const void *data, size_t size) {
	size_t padded = (size + 7) & ~(size_t)7;
	if (m->overflow || m->len + 8 + padded > m->cap) {
		m->overflow = 1;
		return;
	}
	uint8_t *p = m->buf + m->len;
	put32(p, type);
	put32(p + 4, (uint32_t)size);
	const uint8_t *d = data;
	for (size_t i = 0; i < padded; i++) p[8 + i] = i < size ? d[i] : 0;
	m->len += 8 + padded;
}

void modulep_add_str(struct modulep *m, uint32_t type, const char *s) {
	size_t n = 0;
	while (s[n]) n++;
	modulep_add(m, type, s, n + 1);
}

void modulep_add_u64(struct modulep *m, uint32_t type, uint64_t v) {
	uint8_t b[8];
	for (int i = 0; i < 8; i++) b[i] = (uint8_t)(v >> (8 * i));
	modulep_add(m, type, b, 8);
}

size_t modulep_finish(struct modulep *m) {
	if (m->overflow || m->len + 8 > m->cap) return 0;
	put32(m->buf + m->len, MODINFO_END);
	put32(m->buf + m->len + 4, 0);
	m->len += 8;
	return m->len;
}
