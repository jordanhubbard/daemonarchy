/*- SPDX-License-Identifier: BSD-2-Clause
 * Manual fixture wire format shared by its kernel monitor and native user tool.
 */
#ifndef LINUXDRV_NATIVE_PCM_TEST_H
#define LINUXDRV_NATIVE_PCM_TEST_H
#include <sys/types.h>
#define PCM_TEST_CAPTURE_MAX (512U*1024U)
#define PCM_TEST_BYTES 65536U
struct pcm_test_result {
    uint32_t version,ready;
    int32_t unit,error;
    uint32_t running,starts,stops,periods,opens,closes,exits,errors,bytes,busy_checks;
    uint32_t fault,xrun_requests,suspend_requests;
    int32_t jack_unit;
};
#endif
