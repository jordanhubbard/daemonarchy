/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_VM_TEST_PROTOCOL_H
#define LINUXDRV_VM_TEST_PROTOCOL_H
#include <sys/ioccom.h>
#include <sys/types.h>
struct linuxdrv_vm_test_request { unsigned operation,which,value,mappings,exits,removes; };
#define LINUXDRV_VM_TEST_REQUEST _IOWR('V',67,struct linuxdrv_vm_test_request)
#endif
