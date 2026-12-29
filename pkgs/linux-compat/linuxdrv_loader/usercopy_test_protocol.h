/*- SPDX-License-Identifier: BSD-2-Clause
 * Native test-only ioctl protocol, not a Linux userspace ABI.
 */
#ifndef LINUXDRV_USERCOPY_TEST_PROTOCOL_H
#define LINUXDRV_USERCOPY_TEST_PROTOCOL_H
#include <sys/types.h>
#include <sys/ioccom.h>
struct linuxdrv_usercopy_request {
    uint64_t address,length,residual;
    uint32_t kind,flags;
};
#define LINUXDRV_USERCOPY_ATOMIC 1U
#define LINUXDRV_USERCOPY_REQUEST _IOWR('L',0xc1,struct linuxdrv_usercopy_request)
#endif
