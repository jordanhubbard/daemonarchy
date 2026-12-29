/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_TIMER_H
#define LINUXDRV_TIMER_H
#ifdef __cplusplus
extern "C" {
#endif
extern unsigned long linuxdrv_timer_jiffies;
int linuxdrv_timer_runtime_init(void);
int linuxdrv_timer_runtime_fini(void);
int linuxdrv_timer_quiescent(void);
unsigned long linuxdrv_timer_now(void);
void linuxdrv_timer_init(void *, void *, unsigned, const char *, void *);
int linuxdrv_timer_mod(void *, unsigned long);
int linuxdrv_timer_delete(void *);
int linuxdrv_timer_delete_sync(void *);
int linuxdrv_timer_shutdown_sync(void *);
#ifdef __cplusplus
}
#endif
#endif
