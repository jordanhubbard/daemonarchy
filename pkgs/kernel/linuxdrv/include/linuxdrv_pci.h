/*
 * Daemonarchy Linux Driver KBI — PCI / ACPI / MSI-X Facet (kbi_pci)
 */
#ifndef DAEMONARCHY_LINUXDRV_PCI_H
#define DAEMONARCHY_LINUXDRV_PCI_H

#include "linuxdrv_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAEMONARCHY_LINUXDRV_PCI_KBI_VERSION 7
#define LINUXDRV_PCI_BACKEND_ABI_VERSION 6U

struct linuxdrv_pci_dev;
struct linuxdrv_pci_driver;

struct linuxdrv_pci_id {
    uint32_t vendor, device, subvendor, subdevice, class_code, class_mask;
    uint64_t driver_data;
};
struct linuxdrv_pci_bar {
    uint64_t address, size;
    uint64_t flags;
};
struct linuxdrv_pci_dev_spec {
    uint32_t domain;
    uint8_t bus, slot, function;
    uint16_t vendor, device, subvendor, subdevice;
    uint32_t class_code;
    uint8_t revision;
    uint32_t irq; /* Native legacy IRQ identity; zero means unassigned. */
    int already_owned;
    void *native_device;
    struct linuxdrv_pci_bar bars[6];
};
struct linuxdrv_pci_backend {
    unsigned abi_version, struct_size;
    int (*rescan)(void);
    /* Non-sleeping configuration operations; on=1 means IO+MEM, on=2 MEM. */
    int (*enable)(void *, int, uint16_t);
    int (*master)(void *, int);
    int (*config_read)(void *, unsigned, unsigned, uint32_t *);
    int (*config_write)(void *, unsigned, unsigned, uint32_t);
    int (*map)(void *, unsigned, void **, uint64_t *);
    int (*unmap)(void *, unsigned, void *);
    int (*irq_alloc)(void *, unsigned, unsigned, unsigned);
    int (*irq_free)(void *);
    /* Assigned IRQ identity, valid before handler setup. Called sleepably
     * once per allocated vector, returning INTx/MSI/MSI-X type 1/2/4;
     * common lookup uses an IRQ-safe cache. */
    int (*irq_vector)(void *, unsigned, unsigned *actual_type);
    int (*irq_setup)(void *, unsigned, void *, void *, void *);
    int (*irq_teardown)(void *, unsigned, void *);
    int (*detach)(void *);
    int (*reserve)(void *, unsigned);
    int (*release)(void *, unsigned);
    /* Successful lookup holds one native device reference, released by put. */
    int (*lookup)(uint32_t, uint8_t, uint8_t, uint8_t, struct linuxdrv_pci_dev_spec *);
    void (*put)(void *);
    /* Explicit native PM order and managed consumer-first detach. These
     * sleepable operations are called outside the PCI spin gate. */
    int (*dependency_add)(void *,void *,unsigned,void **);
    void (*dependency_del)(void *);
    int (*dependency_unbind)(void *);
    /* Sleepable memory BAR mapping with native write-combining attributes.
     * A missing callback refuses WC; it must never fall back to map(). */
    int (*map_wc)(void *, unsigned, void **, uint64_t *);
};

/* Sleepable user-mapping holds exclude detach/power transitions before a
 * foreign remove callback. The caller retains its foreign code owner. */
struct linuxdrv_pci_user_ref;
int linuxdrv_pci_user_hold(void *, struct linuxdrv_pci_user_ref **);
int linuxdrv_pci_user_bar_pin(struct linuxdrv_pci_user_ref *,
    struct linuxdrv_callback_ref *, uint64_t, size_t, unsigned, void **);
int linuxdrv_pci_user_release(struct linuxdrv_pci_user_ref *);
unsigned linuxdrv_pci_user_mapping_count(void);
struct linuxdrv_kbi_provider *linuxdrv_pci_provider_get(void);
int linuxdrv_pci_register_kbi(struct linuxdrv_loader_ctx *ctx);
int linuxdrv_pci_set_backend(const struct linuxdrv_pci_backend *backend);
int linuxdrv_pci_probe_device(const struct linuxdrv_pci_dev_spec *spec,
    struct linuxdrv_pci_dev **out);
int linuxdrv_pci_remove_device(struct linuxdrv_pci_dev *dev);
/* Coordinated native detach must quiesce registered clients before newbus
 * checks parent busy counts. On success removal ownership stays with this
 * thread until the detach/remove path finishes or its registration retries. */
int linuxdrv_pci_prepare_remove_device(struct linuxdrv_pci_dev *dev);
void *linuxdrv_pci_native_device(const void *linux_device);
int linuxdrv_pci_driver_matches(const struct linuxdrv_pci_dev_spec *spec);
int linuxdrv_pci_reset_runtime(void);
/* Native dependent clients quiesce before foreign remove may free private data.
 * Unregister refuses while a callback is active. Callers must keep their KLD
 * loaded until successful unregister. */
int linuxdrv_pci_register_client(int (*)(void *));
int linuxdrv_pci_unregister_client(int (*)(void *));
unsigned linuxdrv_pci_device_count(void);
unsigned linuxdrv_pci_driver_count(void);
unsigned linuxdrv_pci_failed_probe_count(void);
/* Managed devices only. A DMA hold prevents removal and callback-code release. */
int linuxdrv_pci_dma_acquire(void *, void **, void **, uint64_t *);
int linuxdrv_pci_dma_acquire_for(void *, int, void **, void **, uint64_t *);
void linuxdrv_pci_dma_release(void *);
int linuxdrv_pci_dma_set_mask(void *, uint64_t, int);
#ifdef _KERNEL
int linuxdrv_pci_freebsd_init(void);
int linuxdrv_pci_freebsd_fini(void);
#endif

int linuxdrv_pci_register_driver(struct linuxdrv_pci_driver *drv);
void linuxdrv_pci_unregister_driver(struct linuxdrv_pci_driver *drv);
int linuxdrv_pci_enable_device(struct linuxdrv_pci_dev *pdev);
int linuxdrv_pci_enable_device_mem(struct linuxdrv_pci_dev *pdev);
void linuxdrv_pci_disable_device(struct linuxdrv_pci_dev *pdev);
void linuxdrv_pci_set_master(struct linuxdrv_pci_dev *pdev);
int linuxdrv_pci_alloc_irq_vectors(struct linuxdrv_pci_dev *pdev, unsigned int min_vecs,
                                   unsigned int max_vecs, unsigned int flags);
void linuxdrv_pci_free_irq_vectors(struct linuxdrv_pci_dev *pdev);
int linuxdrv_pci_irq_vector(struct linuxdrv_pci_dev *, unsigned);
void *linuxdrv_pci_iomap(struct linuxdrv_pci_dev *pdev, int bar, unsigned long maxlen);
void *linuxdrv_pci_iomap_wc(struct linuxdrv_pci_dev *, int, unsigned long);
void linuxdrv_pci_iounmap(struct linuxdrv_pci_dev *pdev, void *addr);
int linuxdrv_pci_request_regions(struct linuxdrv_pci_dev *, const char *);
void linuxdrv_pci_release_regions(struct linuxdrv_pci_dev *);
struct linuxdrv_pci_dev *linuxdrv_pci_get_slot(void *, unsigned);
struct linuxdrv_pci_dev *linuxdrv_pci_get_domain_bus_and_slot(int, unsigned, unsigned);
struct linuxdrv_pci_dev *linuxdrv_pci_dev_get(struct linuxdrv_pci_dev *);
void linuxdrv_pci_dev_put(struct linuxdrv_pci_dev *);
const struct linuxdrv_device_external_ops *linuxdrv_pci_device_ops(void);
void linuxdrv_pci_drain_disposals(void);
/* Selected prepare/complete/suspend/resume profile. A session freezes PCI
 * binding/removal, prepares every live device before native suspension, and
 * keeps registrations/code alive until every resume and complete finishes.
 * Calls are sleepable and belong to one native power-transition thread. */
int linuxdrv_pci_pm_prepare_all(void);
int linuxdrv_pci_pm_suspend(struct linuxdrv_pci_dev *);
int linuxdrv_pci_pm_resume(struct linuxdrv_pci_dev *);
int linuxdrv_pci_pm_complete_all(void);
int linuxdrv_pci_pm_active(void);

#ifdef __cplusplus
}
#endif
#endif /* DAEMONARCHY_LINUXDRV_PCI_H */
