#include "elf64.h"

static uint64_t rd(const uint8_t *p, int n) {
	uint64_t v = 0;
	for (int i = n - 1; i >= 0; i--) v = v << 8 | p[i];
	return v;
}

enum elf64_status elf64_describe(const void *file, size_t len, uint16_t want_machine, struct elf64_image *out) {
	const uint8_t *f = file;
	*out = (struct elf64_image){0};
	if (len < 64) return ELF64_TOO_SHORT;
	if (f[0] != 0x7f || f[1] != 'E' || f[2] != 'L' || f[3] != 'F') return ELF64_NOT_ELF;
	if (f[4] != 2 || f[5] != 1) return ELF64_NOT_64LE;
	uint16_t type = rd(f + 16, 2), machine = rd(f + 18, 2);
	if ((type != 2 && type != 3) || machine != want_machine) return ELF64_BAD_TYPE;
	uint64_t phoff = rd(f + 32, 8), phentsize = rd(f + 54, 2), phnum = rd(f + 56, 2);
	if (phentsize < 56 || phnum == 0 || phoff > len || phnum > (len - phoff) / phentsize) return ELF64_BAD_PHDR;
	out->entry = rd(f + 24, 8);
	out->machine = machine;
	uint64_t lo = ~0ULL, hi = 0;
	for (uint64_t i = 0; i < phnum; i++) {
		const uint8_t *ph = f + phoff + i * phentsize;
		if (rd(ph, 4) != 1) continue; /* PT_LOAD */
		if (out->nseg == ELF64_MAX_SEGS) return ELF64_TOO_MANY;
		struct elf64_seg *s = &out->seg[out->nseg++];
		s->flags = rd(ph + 4, 4);
		s->offset = rd(ph + 8, 8);
		s->vaddr = rd(ph + 16, 8);
		s->filesz = rd(ph + 32, 8);
		s->memsz = rd(ph + 40, 8);
		if (s->filesz > s->memsz || s->offset > len || s->filesz > len - s->offset) return ELF64_TRUNCATED;
		if (s->vaddr < lo) lo = s->vaddr;
		if (s->vaddr + s->memsz > hi) hi = s->vaddr + s->memsz;
	}
	if (!out->nseg) return ELF64_NO_LOAD;
	out->kernbase = lo;
	out->span = hi - lo;
	return ELF64_OK;
}
