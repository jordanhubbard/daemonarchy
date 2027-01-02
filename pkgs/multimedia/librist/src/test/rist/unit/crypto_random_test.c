// SPDX-License-Identifier: BSD-2-Clause
#include "crypto/random.h"
#include "log-private.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define THREAD_COUNT 8
#define CALLS_PER_THREAD 1200
#define ROUNDS 4
#define OUTPUT_SIZE 16

static unsigned char (*output)[OUTPUT_SIZE];
static atomic_int start;
static atomic_int errors;

void rist_log_priv3(enum rist_log_level level, const char *format, ...)
{
	(void)level;
	(void)format;
}

static void *draw_random(void *arg)
{
	size_t thread = (size_t)arg;
	while (!atomic_load_explicit(&start, memory_order_acquire))
		;
	for (size_t i = 0; i < CALLS_PER_THREAD; i++) {
		size_t index = thread * CALLS_PER_THREAD + i;
		if (_librist_crypto_ramdom_get_bytes(output[index], OUTPUT_SIZE) != 0)
			atomic_fetch_add(&errors, 1);
	}
	return NULL;
}

static int compare_output(const void *a, const void *b)
{
	return memcmp(a, b, OUTPUT_SIZE);
}

int main(void)
{
	output = calloc(THREAD_COUNT * CALLS_PER_THREAD, OUTPUT_SIZE);
	if (!output)
		return 1;

	int failed = 0;
	for (int round = 0; round < ROUNDS; round++) {
		pthread_t threads[THREAD_COUNT];
		atomic_store(&start, 0);
		for (size_t i = 0; i < THREAD_COUNT; i++) {
			if (pthread_create(&threads[i], NULL, draw_random, (void *)i) != 0) {
				fprintf(stderr, "pthread_create failed\n");
				return 1;
			}
		}
		atomic_store_explicit(&start, 1, memory_order_release);
		for (size_t i = 0; i < THREAD_COUNT; i++)
			pthread_join(threads[i], NULL);

		qsort(output, THREAD_COUNT * CALLS_PER_THREAD, OUTPUT_SIZE, compare_output);
		size_t duplicates = 0;
		for (size_t i = 1; i < THREAD_COUNT * CALLS_PER_THREAD; i++) {
			if (memcmp(output[i], output[i - 1], OUTPUT_SIZE) == 0)
				duplicates++;
		}
		if (duplicates || atomic_load(&errors)) {
			fprintf(stderr, "round %d: %zu duplicate outputs, %d errors\n",
			        round + 1, duplicates, atomic_load(&errors));
			failed = 1;
		}
	}

	free(output);
	return failed;
}
