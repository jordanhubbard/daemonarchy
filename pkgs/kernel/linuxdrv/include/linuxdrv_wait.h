/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_WAIT_H
#define LINUXDRV_WAIT_H
#ifdef __cplusplus
extern "C" {
#endif
int linuxdrv_wait_runtime_init(void);
int linuxdrv_wait_runtime_fini(void);
int linuxdrv_wait_quiescent(void);
unsigned linuxdrv_wait_count(void);
unsigned linuxdrv_wait_sleepers(void);
unsigned linuxdrv_wait_rejections(void);
void linuxdrv_wait_head_init(void *, const char *, void *);
void linuxdrv_wait_entry_init(void *, int);
long linuxdrv_wait_prepare(void *, void *, int);
long linuxdrv_wait_prepare_for(const void *, void *, void *, int);
void linuxdrv_wait_finish(void *, void *);
int linuxdrv_wait_wake(void *, unsigned, int, void *);
int linuxdrv_wait_autoremove(void *, unsigned, int, void *);
void linuxdrv_schedule(void);
long linuxdrv_schedule_timeout(long);
#ifdef __cplusplus
}
#endif
#endif
