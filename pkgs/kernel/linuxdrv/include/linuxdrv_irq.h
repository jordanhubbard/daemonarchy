/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef LINUXDRV_IRQ_H
#define LINUXDRV_IRQ_H
#include "linuxdrv_loader.h"
#ifdef __cplusplus
extern "C" {
#endif
struct linuxdrv_irq_callback;
int linuxdrv_irq_runtime_init(void);
int linuxdrv_irq_runtime_fini(void);
unsigned linuxdrv_irq_callback_count(void);
int linuxdrv_irq_callback_create(void *, void *, void *, struct linuxdrv_irq_callback **);
unsigned linuxdrv_irq_callback_primary(struct linuxdrv_irq_callback *, unsigned);
unsigned linuxdrv_irq_callback_thread(struct linuxdrv_irq_callback *, unsigned);
/* Sleepable. Stop native callback admission before destroying the binding. */
void linuxdrv_irq_callback_destroy(struct linuxdrv_irq_callback *);
void linuxdrv_irq_callback_synchronize(struct linuxdrv_irq_callback *);
/* Bind after native handler setup. The native barrier serializes against
 * teardown. Unbind only after native teardown has drained queued callbacks;
 * it waits for every borrowed native barrier/cookie reference to return. */
int linuxdrv_irq_callback_bind(struct linuxdrv_irq_callback *,unsigned,
    int (*)(void *),void *);
void linuxdrv_irq_callback_unbind(struct linuxdrv_irq_callback *);
/* Selected control commands are sleepable. The backend serializes nesting,
 * hardware masking and native replay. Registrations remain borrowed until the
 * control returns, and unbind waits before releasing its native storage. */
#define LINUXDRV_IRQ_DISABLE 1
#define LINUXDRV_IRQ_ENABLE 2
int linuxdrv_irq_callback_bind_control(struct linuxdrv_irq_callback *,unsigned,
    int (*)(void *),int (*)(void *,int),void *);
int linuxdrv_irq_callback_set_mask(struct linuxdrv_irq_callback *,int);
int linuxdrv_irq_control(unsigned,int);
/* Single-registration snapshot: bit 0 masked, bit 1 pending, or -errno. */
int linuxdrv_irq_mask_snapshot(unsigned);
void linuxdrv_disable_irq(unsigned);
void linuxdrv_enable_irq(unsigned);
int linuxdrv_irq_native_replay_available(void);
int linuxdrv_irq_native_replay(void *);
int linuxdrv_irq_synchronize(unsigned);
void linuxdrv_synchronize_irq(unsigned);
int linuxdrv_irq_native_barrier_available(void);
int linuxdrv_irq_native_barrier(void *);
#ifdef __cplusplus
}
#endif
#endif
