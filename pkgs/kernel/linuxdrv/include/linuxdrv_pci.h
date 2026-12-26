/*
 * Daemonarchy Linux Driver KBI — PCI / ACPI / MSI-X Facet (kbi_pci)
 */
#ifndef DAEMONARCHY_LINUXDRV_PCI_H
#define DAEMONARCHY_LINUXDRV_PCI_H

#include "linuxdrv_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAEMONARCHY_LINUXDRV_PCI_KBI_VERSION 1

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
    uint16_t domain;
    uint8_t bus, slot, function;
    uint16_t vendor, device, subvendor, subdevice;
    uint32_t class_code;
    int already_owned;
    void *native_device;
    struct linuxdrv_pci_bar bars[6];
};
struct linuxdrv_pci_backend {
    int (*rescan)(void);
    int (*enable)(void *, int);
    int (*master)(void *, int);
    int (*config_read)(void *, unsigned, unsigned, uint32_t *);
    int (*config_write)(void *, unsigned, unsigned, uint32_t);
    int (*map)(void *, unsigned, void **, uint64_t *);
    void (*unmap)(void *, unsigned, void *);
    int (*irq_alloc)(void *, unsigned, unsigned, unsigned);
    void (*irq_free)(void *);
    int (*irq_setup)(void *, unsigned, void *, void *, void *);
    void (*irq_teardown)(void *, unsigned, void *);
    int (*detach)(void *);
};

struct linuxdrv_kbi_provider *linuxdrv_pci_provider_get(void);
int linuxdrv_pci_register_kbi(struct linuxdrv_loader_ctx *ctx);
int linuxdrv_pci_set_backend(const struct linuxdrv_pci_backend *backend);
int linuxdrv_pci_probe_device(const struct linuxdrv_pci_dev_spec *spec,
    struct linuxdrv_pci_dev **out);
int linuxdrv_pci_remove_device(struct linuxdrv_pci_dev *dev);
void *linuxdrv_pci_native_device(const void *linux_device);
int linuxdrv_pci_driver_matches(const struct linuxdrv_pci_dev_spec *spec);
int linuxdrv_pci_reset_runtime(void);
#ifdef _KERNEL
int linuxdrv_pci_freebsd_init(void);
int linuxdrv_pci_freebsd_fini(void);
#endif

int linuxdrv_pci_register_driver(struct linuxdrv_pci_driver *drv);
void linuxdrv_pci_unregister_driver(struct linuxdrv_pci_driver *drv);
int linuxdrv_pci_enable_device(struct linuxdrv_pci_dev *pdev);
void linuxdrv_pci_disable_device(struct linuxdrv_pci_dev *pdev);
void linuxdrv_pci_set_master(struct linuxdrv_pci_dev *pdev);
int linuxdrv_pci_alloc_irq_vectors(struct linuxdrv_pci_dev *pdev, unsigned int min_vecs,
                                   unsigned int max_vecs, unsigned int flags);
void linuxdrv_pci_free_irq_vectors(struct linuxdrv_pci_dev *pdev);
void *linuxdrv_pci_iomap(struct linuxdrv_pci_dev *pdev, int bar, unsigned long maxlen);
void linuxdrv_pci_iounmap(struct linuxdrv_pci_dev *pdev, void *addr);

#ifdef __cplusplus
}
#endif
#endif /* DAEMONARCHY_LINUXDRV_PCI_H */
