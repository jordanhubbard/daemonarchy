/* librist. SPDX-License-Identifier: BSD-2-Clause
 *
 * The SRP file parser must release its buffers on every path. */

#include "config.h"
#include <librist/librist_config.h>
#include <librist/librist_srp.h>
#if HAVE_MBEDTLS
#include <mbedtls/base64.h>
#elif HAVE_NETTLE
#include <nettle/base64.h>
#endif
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#endif

static int live;

static void *test_malloc(size_t n)
{
	void *p = malloc(n);
	if (p)
		live++;
	return p;
}

static void *test_calloc(size_t n, size_t size)
{
	void *p = calloc(n, size);
	if (p)
		live++;
	return p;
}

static void test_free(void *p)
{
	if (p)
		live--;
	free(p);
}

/* Count the parser's allocations; the system headers are already included. */
#define malloc test_malloc
#define calloc test_calloc
#define free test_free
#include "../../../tools/srp_shared.c"
#undef malloc
#undef calloc
#undef free

int main(void)
{
	int failures = 0;
	uint8_t *verifier = NULL, *salt = NULL;
	size_t verifier_len = 0, salt_len = 0;

	static char line[READ_VERIFIER_LEN + 64];
	memset(line, 'A', READ_VERIFIER_LEN + 8);
	strcpy(&line[READ_VERIFIER_LEN + 8], ":QUJD");
	int ret = parse_line(line, strlen(line), &verifier, &verifier_len, &salt, &salt_len);
	if (ret == 0 || live != 0) {
		fprintf(stderr, "FAIL: overlong verifier: ret=%d, %d buffers not released\n", ret, live);
		failures++;
	}

	live = 0;
	const char *good = "QUJDRA:QUJD";
	ret = parse_line(good, strlen(good), &verifier, &verifier_len, &salt, &salt_len);
	if (ret != 0 || verifier_len != 4 || salt_len != 3 || live != 2) {
		fprintf(stderr, "FAIL: valid line: ret=%d verifier=%zu salt=%zu live=%d\n",
		        ret, verifier_len, salt_len, live);
		failures++;
	} else {
		free(verifier);
		free(salt);
	}

	if (failures)
		return 1;
	printf("OK\n");
	return 0;
}
