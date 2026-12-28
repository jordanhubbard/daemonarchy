/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Daemonarchy 1.7 Core Linux Binary Driver KBI Provider Module
 * (pkgs/linux-compat/linuxdrv_core/linuxdrv_core_kmod.c).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/module.h>

#include <compat/linuxkpi/include/linuxdrv_core.h>
#include <compat/linuxkpi/include/linuxdrv_vm_pager.h>

static int
linuxdrv_core_modevent(module_t mod __unused, int type, void *data __unused)
{
    int error;

    switch (type) {
    case MOD_LOAD:
        /* Owned string parameters require loader application/destruction.
         * The strong feature import also rejects an older Loader 3 binary. */
        if(linuxdrv_loader_cpu_family_abi()!=1U ||
            linuxdrv_loader_data_mirror_limit()!=512U ||
            linuxdrv_loader_parameter_abi()!=LINUXDRV_PARAMETER_PROFILE_ABI)
            return (EOPNOTSUPP);
        if(linuxdrv_cpu_family_init()!=0)return (EOPNOTSUPP);
        error = linuxdrv_sync_runtime_init();
        if (error != 0)
            return (ENOMEM);
        error = linuxdrv_irq_runtime_init();
        if (error != 0) {
            (void)linuxdrv_sync_runtime_fini();
            return (ENOMEM);
        }
        error = linuxdrv_timer_runtime_init();
        if (error != 0) {
            (void)linuxdrv_irq_runtime_fini();
            (void)linuxdrv_sync_runtime_fini();
            return (ENOMEM);
        }
        error = linuxdrv_workqueue_runtime_init();
        if (error != 0) {
            (void)linuxdrv_timer_runtime_fini();
            (void)linuxdrv_irq_runtime_fini();
            (void)linuxdrv_sync_runtime_fini();
            return (ENOMEM);
        }
        error = linuxdrv_memory_runtime_init();
        if (error == 0) error = linuxdrv_wait_runtime_init();
        if (error == 0) error = linuxdrv_ida_runtime_init();
        if (error == 0) error = linuxdrv_srcu_runtime_init();
        if (error == 0) error = linuxdrv_hrtimer_runtime_init();
        if (error == 0) error = linuxdrv_namespace_init();
        if (error == 0) error = linuxdrv_device_init();
        if (error == 0) error = linuxdrv_rawclock_init();
        if (error == 0) error = linuxdrv_kmod_register_provider(linuxdrv_core_provider_get());
        if (error != 0) {
            linuxdrv_rawclock_fini();
            (void)linuxdrv_device_fini();
            (void)linuxdrv_namespace_fini();
            (void)linuxdrv_hrtimer_runtime_fini();
            (void)linuxdrv_srcu_runtime_fini();
            (void)linuxdrv_ida_runtime_fini();
            (void)linuxdrv_wait_runtime_fini();
            (void)linuxdrv_memory_runtime_fini();
            (void)linuxdrv_workqueue_runtime_fini();
            (void)linuxdrv_timer_runtime_fini();
            (void)linuxdrv_irq_runtime_fini();
            (void)linuxdrv_sync_runtime_fini();
        }
        if (error == 0)
            printf("linuxdrv_core: registered core Linux 6.12 KBI provider (backed by linuxkpi)\n");
        return (error);

    case MOD_UNLOAD:
        if(linuxdrv_vm_pager_busy())return (EBUSY);
        (void)linuxdrv_dma_drain_retired();
        linuxdrv_dma_pool_drain();
        linuxdrv_memory_drain();
        linuxdrv_device_drain();
        if (linuxdrv_pv_active() || linuxdrv_param_allocation_count() || !linuxdrv_device_quiescent() || !linuxdrv_namespace_quiescent() || !linuxdrv_hrtimer_quiescent() || !linuxdrv_srcu_quiescent() || !linuxdrv_ida_quiescent() || !linuxdrv_wait_quiescent() || !linuxdrv_sync_quiescent() || !linuxdrv_timer_quiescent() ||
            !linuxdrv_workqueue_quiescent() || linuxdrv_irq_callback_count() != 0 || !linuxdrv_dma_quiescent() || !linuxdrv_memory_quiescent() || !linuxdrv_dma_pool_quiescent())
            return (EBUSY);
        error = linuxdrv_kmod_unregister_provider(linuxdrv_core_provider_get());
        if (error == 0) {
            error = linuxdrv_workqueue_runtime_fini();
            if (error == 0) error = linuxdrv_timer_runtime_fini();
            if (error == 0) error = linuxdrv_irq_runtime_fini();
            if (error == 0) error = linuxdrv_sync_runtime_fini();
            if (error == 0) error = linuxdrv_memory_runtime_fini();
            if (error == 0) error = linuxdrv_wait_runtime_fini();
            if (error == 0) error = linuxdrv_ida_runtime_fini();
            if (error == 0) error = linuxdrv_srcu_runtime_fini();
            if (error == 0) error = linuxdrv_hrtimer_runtime_fini();
            if (error == 0) error = linuxdrv_device_fini();
            if (error == 0) error = linuxdrv_namespace_fini();
            if (error != 0) {
                (void)linuxdrv_memory_runtime_init();
                (void)linuxdrv_sync_runtime_init();
                (void)linuxdrv_irq_runtime_init();
                (void)linuxdrv_timer_runtime_init();
                (void)linuxdrv_workqueue_runtime_init();
                (void)linuxdrv_wait_runtime_init();
                (void)linuxdrv_ida_runtime_init();
                (void)linuxdrv_srcu_runtime_init();
                (void)linuxdrv_hrtimer_runtime_init();
                (void)linuxdrv_namespace_init();
                (void)linuxdrv_device_init();
                (void)linuxdrv_kmod_register_provider(linuxdrv_core_provider_get());
                return (EBUSY);
            }
            linuxdrv_rawclock_fini();
            linuxdrv_core_reset_runtime();
        }
        return (error);

    default:
        return (EOPNOTSUPP);
    }
}

static moduledata_t linuxdrv_core_moddata = {
    "linuxdrv_core",
    linuxdrv_core_modevent,
    NULL,
};

DECLARE_MODULE(linuxdrv_core, linuxdrv_core_moddata, SI_SUB_KLD, SI_ORDER_ANY);
/* Core 2 excludes older PCI providers whose native IRQ registrations do not
 * bind a filter/ithread barrier. Mixing them would make synchronize_irq empty. */
MODULE_VERSION(linuxdrv_core, 4);
MODULE_DEPEND(linuxdrv_core, linuxdrv_loader, 3, 3, 3);
MODULE_DEPEND(linuxdrv_core, linuxkpi, 1, 1, 1);
