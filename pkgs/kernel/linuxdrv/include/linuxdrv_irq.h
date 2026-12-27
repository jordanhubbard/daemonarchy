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
int linuxdrv_irq_synchronize(unsigned);
void linuxdrv_synchronize_irq(unsigned);
int linuxdrv_irq_native_barrier_available(void);
int linuxdrv_irq_native_barrier(void *);
#ifdef __cplusplus
}
#endif
#endif
