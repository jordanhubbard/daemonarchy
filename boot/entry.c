#include "entry.h"

static int streq(const char *a, const char *b) {
	while (*a && *a == *b) a++, b++;
	return *a == *b;
}

const char *boot_entry_getenv(const struct boot_entry *e, const char *name) {
	for (size_t i = 0; i < e->nenv; i++)
		if (streq(e->env_name[i], name)) return e->env_value[i];
	return NULL;
}

enum boot_entry_status boot_entry_parse(char *text, size_t len, struct boot_entry *e, size_t *line_no) {
	const char *format = NULL;
	char *p = text, *end = text + len;
	size_t n = 0;
	*e = (struct boot_entry){0};
	*line_no = 0;
	while (p < end) {
		char *eol = p;
		while (eol < end && *eol != '\n') eol++;
		char *next = eol < end ? eol + 1 : eol;
		*eol = '\0';
		n++;
		while (*p == ' ' || *p == '\t') p++;
		char *q = eol;
		while (q > p && (q[-1] == ' ' || q[-1] == '\t' || q[-1] == '\r')) *--q = '\0';
		if (*p && *p != '#') {
			char *key = p, *val = p;
			while (*val && *val != ' ' && *val != '\t') val++;
			if (*val) {
				*val++ = '\0';
				while (*val == ' ' || *val == '\t') val++;
			}
			if (streq(key, "format")) format = val;
			else if (streq(key, "title")) e->title = val;
			else if (streq(key, "profile")) e->profile = val;
			else if (streq(key, "set")) e->set = val;
			else if (streq(key, "kernel")) e->kernel = val;
			else if (streq(key, "root")) e->root = val;
			else if (streq(key, "dtb")) e->dtb = val;
			else if (streq(key, "interim")) e->interim = streq(val, "yes");
			else if (streq(key, "generation")) {
				long g = 0;
				const char *d = val;
				if (!*d) goto bad;
				for (; *d; d++) {
					if (*d < '0' || *d > '9') goto bad;
					g = g * 10 + (*d - '0');
				}
				e->generation = g;
			} else if (streq(key, "module")) {
				if (e->nmodules == BOOT_MAX_MODULES) { *line_no = n; return BOOT_ENTRY_TOO_MANY; }
				e->modules[e->nmodules++] = val;
			} else if (streq(key, "env")) {
				char *eq = val;
				while (*eq && *eq != '=') eq++;
				if (!*eq || eq == val) goto bad;
				if (e->nenv == BOOT_MAX_ENV) { *line_no = n; return BOOT_ENTRY_TOO_MANY; }
				*eq = '\0';
				e->env_name[e->nenv] = val;
				e->env_value[e->nenv++] = eq + 1;
			}
			/* unknown keys are ignored: a newer installer may add them */
		}
		p = next;
		continue;
	bad:
		*line_no = n;
		return BOOT_ENTRY_BAD_LINE;
	}
	if (!format || !streq(format, BOOT_ENTRY_FORMAT)) return BOOT_ENTRY_BAD_FORMAT;
	if (!e->kernel || !e->root || !e->title) return BOOT_ENTRY_MISSING;
	return BOOT_ENTRY_OK;
}
