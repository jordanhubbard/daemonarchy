/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_BINARY_ACCESS_H
#define LINUXDRV_BINARY_ACCESS_H
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#ifndef LDRV_ABI_ALLOC_TYPE
#define LDRV_ABI_ALLOC_TYPE M_LINUXDRV_ABI
#endif
MALLOC_DECLARE(LDRV_ABI_ALLOC_TYPE);
static inline void *ldrv_zalloc(size_t n) { return malloc(n, LDRV_ABI_ALLOC_TYPE, M_WAITOK | M_ZERO); }
static inline void ldrv_free(void *p) { free(p, LDRV_ABI_ALLOC_TYPE); }
#else
#include <stdlib.h>
#include <string.h>
static inline void *ldrv_zalloc(size_t n) { return calloc(1, n); }
static inline void ldrv_free(void *p) { free(p); }
#endif
static inline uint32_t ldrv_u32(const void *p, size_t o) { uint32_t v; memcpy(&v, (const uint8_t *)p + o, sizeof(v)); return v; }
static inline uint64_t ldrv_u64(const void *p, size_t o) { uint64_t v; memcpy(&v, (const uint8_t *)p + o, sizeof(v)); return v; }
static inline void *ldrv_ptr(const void *p, size_t o) { void *v; memcpy(&v, (const uint8_t *)p + o, sizeof(v)); return v; }
static inline void ldrv_w32(void *p, size_t o, uint32_t v) { memcpy((uint8_t *)p + o, &v, sizeof(v)); }
static inline void ldrv_w64(void *p, size_t o, uint64_t v) { memcpy((uint8_t *)p + o, &v, sizeof(v)); }
static inline void ldrv_wp(void *p, size_t o, const void *v) { memcpy((uint8_t *)p + o, &v, sizeof(v)); }
#endif
