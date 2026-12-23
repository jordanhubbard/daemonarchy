/* BOOT-001: the kernel ELF (little-endian ELF64, ET_EXEC or ET_DYN as FreeBSD builds it) as the loader reads it: its PT_LOAD segments, its
 * entry point and the span it needs in memory. Freestanding: no libc, no allocation. The loader copies each segment to `vaddr - kernbase +
 * base` itself; this file only validates and describes. */
#ifndef DAEMONARCHY_BOOT_ELF64_H
#define DAEMONARCHY_BOOT_ELF64_H
#include <stddef.h>
#include <stdint.h>

#define ELF64_MAX_SEGS 16

struct elf64_seg {
	uint64_t offset, vaddr, filesz, memsz, flags;
};

struct elf64_image {
	uint64_t entry, kernbase;     /* entry and the lowest PT_LOAD vaddr */
	uint64_t span;                /* highest vaddr + memsz minus kernbase */
	uint16_t machine;
	size_t nseg;
	struct elf64_seg seg[ELF64_MAX_SEGS];
};

enum elf64_status { ELF64_OK = 0, ELF64_TOO_SHORT, ELF64_NOT_ELF, ELF64_NOT_64LE, ELF64_BAD_TYPE, ELF64_BAD_PHDR, ELF64_NO_LOAD, ELF64_TOO_MANY, ELF64_TRUNCATED };

#define ELF64_MACHINE_X86_64 62
#define ELF64_MACHINE_AARCH64 183

enum elf64_status elf64_describe(const void *file, size_t len, uint16_t want_machine, struct elf64_image *out);

#endif
