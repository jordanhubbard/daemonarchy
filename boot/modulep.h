/* BOOT-001: the preload metadata chain (`modulep`) the FreeBSD kernel reads at boot (sys/sys/linker.h; amd64 machdep.c native_parse_preload_data).
 * Records are { uint32 type, uint32 size, data padded to 8 bytes }, ending with { 0, 0 }. A file starts with NAME, TYPE, (ADDR, SIZE, ARGS)
 * and its METADATA records follow; the kernel's own come first. The builder writes into a buffer the caller owns. Freestanding. */
#ifndef DAEMONARCHY_BOOT_MODULEP_H
#define DAEMONARCHY_BOOT_MODULEP_H
#include <stddef.h>
#include <stdint.h>

#define MODINFO_END 0x0000
#define MODINFO_NAME 0x0001
#define MODINFO_TYPE 0x0002
#define MODINFO_ADDR 0x0003
#define MODINFO_SIZE 0x0004
#define MODINFO_ARGS 0x0006
#define MODINFO_METADATA 0x8000
#define MODINFOMD_ELFHDR 0x0002
#define MODINFOMD_ENVP 0x0006
#define MODINFOMD_HOWTO 0x0007
#define MODINFOMD_KERNEND 0x0008
#define MODINFOMD_FW_HANDLE 0x000c
#define MODINFOMD_EFI_MAP 0x1004   /* amd64 (sys/amd64/include/metadata.h): MODINFOMD_* with the arch bits */
#define MODINFOMD_EFI_FB 0x1005
#define MODINFOMD_EFI_ARCH 0x1008

struct modulep {
	uint8_t *buf;
	size_t cap, len;
	int overflow;
};

void modulep_init(struct modulep *m, void *buf, size_t cap);
void modulep_add(struct modulep *m, uint32_t type, const void *data, size_t size);
void modulep_add_str(struct modulep *m, uint32_t type, const char *s);
void modulep_add_u64(struct modulep *m, uint32_t type, uint64_t v);
/* Write the terminator. Returns the length, or 0 if the buffer was too small. */
size_t modulep_finish(struct modulep *m);

#endif
