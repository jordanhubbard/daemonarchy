/* Original code from the Linux C library */

#ifndef S10SH_BYTESEX_H
#define S10SH_BYTESEX_H

#include <endian.h>

#if BYTE_ORDER == LITTLE_ENDIAN
#define BYTE_ORDER_LITTLE_ENDIAN
#elif BYTE_ORDER == BIG_ENDIAN
#define BYTE_ORDER_BIG_ENDIAN
#else
# error can not find the byte order for this architecture, fix bytesex.h
#endif

#endif /* S10SH_BYTESEX_H */
