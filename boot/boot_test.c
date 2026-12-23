/* Host test of the BOOT-001 loader core: entry parser, ELF64 description, preload metadata builder. */
#include <stdio.h>
#include <string.h>
#include "elf64.h"
#include "entry.h"
#include "modulep.h"

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void test_entry(void) {
	char text[] =
	    "# daemonarchy-boot-entry/1\nformat daemonarchy-boot-entry/1\ntitle Daemonarchy base\nprofile base\ngeneration 3\nset abc\n"
	    "kernel EFI/daemonarchy/g3/kernel\nroot rpool/ROOT/default\nmodule EFI/daemonarchy/g3/zfs.ko\nmodule EFI/daemonarchy/g3/opensolaris.ko\n"
	    "env console=efi,comconsole\nenv vfs.root.mountfrom=zfs:rpool/ROOT/default\ninterim yes\nfuture-key ignored\n";
	struct boot_entry e;
	size_t line;
	CHECK(boot_entry_parse(text, strlen(text), &e, &line) == BOOT_ENTRY_OK);
	CHECK(!strcmp(e.title, "Daemonarchy base") && e.generation == 3 && e.interim == 1);
	CHECK(!strcmp(e.kernel, "EFI/daemonarchy/g3/kernel") && e.nmodules == 2 && !strcmp(e.modules[1], "EFI/daemonarchy/g3/opensolaris.ko"));
	CHECK(e.nenv == 2 && !strcmp(boot_entry_getenv(&e, "vfs.root.mountfrom"), "zfs:rpool/ROOT/default"));
	CHECK(boot_entry_getenv(&e, "nope") == NULL);

	char wrong[] = "format other/9\ntitle t\nkernel k\nroot r\n";
	CHECK(boot_entry_parse(wrong, strlen(wrong), &e, &line) == BOOT_ENTRY_BAD_FORMAT);
	char nokernel[] = "format daemonarchy-boot-entry/1\ntitle t\nroot r\n";
	CHECK(boot_entry_parse(nokernel, strlen(nokernel), &e, &line) == BOOT_ENTRY_MISSING);
	char badenv[] = "format daemonarchy-boot-entry/1\ntitle t\nkernel k\nroot r\nenv novalue\n";
	CHECK(boot_entry_parse(badenv, strlen(badenv), &e, &line) == BOOT_ENTRY_BAD_LINE && line == 5);
	char badgen[] = "format daemonarchy-boot-entry/1\ngeneration x1\n";
	CHECK(boot_entry_parse(badgen, strlen(badgen), &e, &line) == BOOT_ENTRY_BAD_LINE && line == 2);
	char crlf[] = "format daemonarchy-boot-entry/1\r\ntitle t\r\nkernel k\r\nroot r\r\n";
	CHECK(boot_entry_parse(crlf, strlen(crlf), &e, &line) == BOOT_ENTRY_OK && !strcmp(e.root, "r"));
}

static void w(uint8_t *p, int off, uint64_t v, int n) {
	for (int i = 0; i < n; i++) p[off + i] = (uint8_t)(v >> (8 * i));
}

static size_t make_elf(uint8_t *f, uint16_t machine) {
	memset(f, 0, 512);
	memcpy(f, "\x7f" "ELF", 4);
	f[4] = 2, f[5] = 1, f[6] = 1;
	w(f, 16, 2, 2); w(f, 18, machine, 2); w(f, 24, 0xffffffff80200000ULL, 8); w(f, 32, 64, 8);
	w(f, 54, 56, 2); w(f, 56, 2, 2);
	uint8_t *p0 = f + 64, *p1 = f + 64 + 56;
	w(p0, 0, 1, 4); w(p0, 4, 5, 4); w(p0, 8, 256, 8); w(p0, 16, 0xffffffff80200000ULL, 8); w(p0, 32, 128, 8); w(p0, 40, 128, 8);
	w(p1, 0, 1, 4); w(p1, 4, 6, 4); w(p1, 8, 384, 8); w(p1, 16, 0xffffffff80400000ULL, 8); w(p1, 32, 64, 8); w(p1, 40, 4096, 8);
	return 512;
}

static void test_elf(void) {
	uint8_t f[512];
	struct elf64_image img;
	size_t n = make_elf(f, ELF64_MACHINE_X86_64);
	CHECK(elf64_describe(f, n, ELF64_MACHINE_X86_64, &img) == ELF64_OK);
	CHECK(img.nseg == 2 && img.kernbase == 0xffffffff80200000ULL && img.entry == 0xffffffff80200000ULL);
	CHECK(img.span == 0x200000 + 4096);
	CHECK(elf64_describe(f, n, ELF64_MACHINE_AARCH64, &img) == ELF64_BAD_TYPE);
	CHECK(elf64_describe(f, 32, ELF64_MACHINE_X86_64, &img) == ELF64_TOO_SHORT);
	CHECK(elf64_describe(f, 300, ELF64_MACHINE_X86_64, &img) == ELF64_TRUNCATED);
	f[0] = 0;
	CHECK(elf64_describe(f, n, ELF64_MACHINE_X86_64, &img) == ELF64_NOT_ELF);
	n = make_elf(f, ELF64_MACHINE_X86_64);
	f[4] = 1;
	CHECK(elf64_describe(f, n, ELF64_MACHINE_X86_64, &img) == ELF64_NOT_64LE);
	n = make_elf(f, ELF64_MACHINE_X86_64);
	w(f, 56, 0, 2);
	CHECK(elf64_describe(f, n, ELF64_MACHINE_X86_64, &img) == ELF64_BAD_PHDR);
	n = make_elf(f, ELF64_MACHINE_X86_64);
	w(f + 64, 0, 4, 4); w(f + 64 + 56, 0, 4, 4);   /* PT_NOTE only */
	CHECK(elf64_describe(f, n, ELF64_MACHINE_X86_64, &img) == ELF64_NO_LOAD);
}

static uint32_t r32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void test_modulep(void) {
	uint8_t buf[256];
	struct modulep m;
	modulep_init(&m, buf, sizeof buf);
	modulep_add_str(&m, MODINFO_NAME, "/boot/kernel/kernel");
	modulep_add_str(&m, MODINFO_TYPE, "elf kernel");
	modulep_add_u64(&m, MODINFO_METADATA | MODINFOMD_HOWTO, 0);
	modulep_add_u64(&m, MODINFO_METADATA | MODINFOMD_KERNEND, 0x1234);
	size_t n = modulep_finish(&m);
	CHECK(n == (8 + 24) + (8 + 16) + 16 + 16 + 8);
	CHECK(r32(buf) == MODINFO_NAME && r32(buf + 4) == 20);          /* "/boot/kernel/kernel" + NUL */
	CHECK(r32(buf + 32) == MODINFO_TYPE && r32(buf + 36) == 11);
	CHECK(r32(buf + 56) == (MODINFO_METADATA | MODINFOMD_HOWTO));
	CHECK(r32(buf + 72) == (MODINFO_METADATA | MODINFOMD_KERNEND) && r32(buf + 80) == 0x1234);
	CHECK(r32(buf + n - 8) == MODINFO_END && r32(buf + n - 4) == 0);
	uint8_t small[16];
	modulep_init(&m, small, sizeof small);
	modulep_add_str(&m, MODINFO_NAME, "does not fit in sixteen bytes");
	CHECK(modulep_finish(&m) == 0);
}

int main(void) {
	test_entry();
	test_elf();
	test_modulep();
	if (failures) return 1;
	puts("boot core: ok");
	return 0;
}
