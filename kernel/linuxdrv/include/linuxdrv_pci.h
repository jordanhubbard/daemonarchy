/*
 * Daemonarchy Linux Driver KBI — PCI / ACPI / MSI-X Facet (kbi_pci)
 */
#ifndef DAEMONARCHY_LINUXDRV_PCI_H
#define DAEMONARCHY_LINUXDRV_PCI_H

#include "linuxdrv_core.h"

#define DAEMONARCHY_LINUXDRV_PCI_KBI_VERSION 1

struct linuxdrv_pci_dev;
struct linuxdrv_pci_driver;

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

#endif /* DAEMONARCHY_LINUXDRV_PCI_H */
