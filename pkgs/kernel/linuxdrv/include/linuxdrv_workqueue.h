/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_WORKQUEUE_H
#define LINUXDRV_WORKQUEUE_H
#ifdef __cplusplus
extern "C" {
#endif
int linuxdrv_workqueue_runtime_init(void);
int linuxdrv_workqueue_runtime_fini(void);
int linuxdrv_workqueue_quiescent(void);
unsigned linuxdrv_workqueue_count(void);
unsigned linuxdrv_workqueue_waiters(void *);
unsigned long linuxdrv_workqueue_rejections(void);
void *linuxdrv_workqueue_system(int);
void *linuxdrv_workqueue_create(const void *, const char *, unsigned, int);
void *linuxdrv_workqueue_alloc(const char *, unsigned, int, ...);
void linuxdrv_workqueue_destroy(void *);
int linuxdrv_queue_work(int, void *, void *);
int linuxdrv_cancel_work(void *);
int linuxdrv_cancel_work_sync(void *);
int linuxdrv_flush_work(void *);
void linuxdrv_flush_workqueue(void *);
void linuxdrv_drain_workqueue(void *);
unsigned linuxdrv_work_busy(void *);
void *linuxdrv_current_work(void);
#ifdef __cplusplus
}
#endif
#endif
