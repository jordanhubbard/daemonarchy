/* BOOT-001: boot entries on the ESP, one per Nix system generation (docs/roadmap/boot-path-replacement.md, option B).
 * The format is the one the installer writes (pkgs/sysutils/daemonarchy-install/cc/plan.cc, BootEntry::render): text, one `key value` per
 * line, `#` comments; keys format title profile generation set kernel root module* dtb env* interim. Freestanding: no libc, no allocation. */
#ifndef DAEMONARCHY_BOOT_ENTRY_H
#define DAEMONARCHY_BOOT_ENTRY_H
#include <stddef.h>

#define BOOT_ENTRY_FORMAT "daemonarchy-boot-entry/1"
#define BOOT_MAX_MODULES 32
#define BOOT_MAX_ENV 64

/* Strings point into the text passed to boot_entry_parse (which is modified: lines are NUL terminated in place). */
struct boot_entry {
	const char *title, *profile, *set, *kernel, *root, *dtb;
	long generation;
	int interim;
	size_t nmodules, nenv;
	const char *modules[BOOT_MAX_MODULES];
	const char *env_name[BOOT_MAX_ENV];
	const char *env_value[BOOT_MAX_ENV];
};

enum boot_entry_status { BOOT_ENTRY_OK = 0, BOOT_ENTRY_BAD_FORMAT, BOOT_ENTRY_MISSING, BOOT_ENTRY_TOO_MANY, BOOT_ENTRY_BAD_LINE };

/* Parse `text` of `len` bytes (modified). On error `*line` is the 1-based line number, or 0 for a missing key. */
enum boot_entry_status boot_entry_parse(char *text, size_t len, struct boot_entry *e, size_t *line);

/* The value of environment variable `name`, or NULL. */
const char *boot_entry_getenv(const struct boot_entry *e, const char *name);

#endif
