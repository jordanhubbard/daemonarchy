/*- SPDX-License-Identifier: BSD-2-Clause
 * Synchronization for measured foreign Linux objects, never LinuxKPI casts.
 */
#ifndef LINUXDRV_SYNC_H
#define LINUXDRV_SYNC_H
#ifdef __cplusplus
extern "C" {
#endif
int linuxdrv_sync_runtime_init(void);
int linuxdrv_sync_runtime_fini(void);
int linuxdrv_sync_quiescent(void);
void linuxdrv_sync_mutex_init(void *, const char *, void *);
void linuxdrv_sync_mutex_lock(void *);
void linuxdrv_sync_mutex_unlock(void *);
int linuxdrv_sync_mutex_trylock(void *);
void linuxdrv_sync_swait_init(void *, const char *, void *);
void linuxdrv_sync_complete(void *);
void linuxdrv_sync_complete_all(void *);
void linuxdrv_sync_wait(void *);
unsigned long linuxdrv_sync_wait_timeout(void *, unsigned long);
int linuxdrv_sync_try_wait(void *);
void linuxdrv_sync_spin_lock(void *);
void linuxdrv_sync_spin_unlock(void *);
unsigned long linuxdrv_sync_spin_lock_irqsave(void *);
int linuxdrv_sync_spin_trylock_irqsave(void *, unsigned long *);
void linuxdrv_sync_spin_unlock_irqrestore(void *, unsigned long);
#ifdef __cplusplus
}
#endif
#endif
