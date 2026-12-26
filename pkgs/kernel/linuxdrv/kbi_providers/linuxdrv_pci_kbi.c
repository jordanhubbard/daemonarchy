/*- SPDX-License-Identifier: BSD-2-Clause
 * Binary PCI adapter. Native resource/interrupt operations are supplied by the
 * OS backend; the Linux pci_dev and pci_driver layouts are never cast to LKPI.
 */
#include "../include/linuxdrv_pci.h"
#define LDRV_ABI_ALLOC_TYPE M_LINUXDRV_PCI
#include "linuxdrv_binary_access.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"

#ifdef _KERNEL
MALLOC_DEFINE(M_LINUXDRV_PCI,"linuxdrv_pci","Linux binary PCI objects");
#endif

#define A(n) LDRV_ABI_##n
#define MAX_DRIVERS 32
#define MAX_IDS 256
struct pci_registration { void *object; const struct linuxdrv_pci_id *ids; };
struct linuxdrv_pci_dev {
    void *object, *bus_object;
    struct linuxdrv_pci_dev_spec spec;
    struct pci_registration *driver;
    void *maps[6];
    unsigned vector_count, references;
    uint64_t dma_mask;
    int enabled, probed;
    struct linuxdrv_pci_dev *next;
};
static const struct linuxdrv_pci_backend *backend;
static struct pci_registration drivers[MAX_DRIVERS];
static struct linuxdrv_pci_dev *devices;

static struct linuxdrv_pci_dev *
find_device(const void *object)
{
    struct linuxdrv_pci_dev *d;
    for (d = devices; d; d = d->next)
        if (d->object == object || (const uint8_t *)d->object + A(PCI_DEV_DEVICE) == object)
            return d;
    return NULL;
}
static int
id_matches(const struct linuxdrv_pci_id *id, const struct linuxdrv_pci_dev_spec *s)
{
    return (id->vendor == UINT32_MAX || id->vendor == s->vendor) &&
        (id->device == UINT32_MAX || id->device == s->device) &&
        (id->subvendor == UINT32_MAX || id->subvendor == s->subvendor) &&
        (id->subdevice == UINT32_MAX || id->subdevice == s->subdevice) &&
        !((s->class_code ^ id->class_code) & id->class_mask);
}
static const struct linuxdrv_pci_id *
match(struct pci_registration *r, const struct linuxdrv_pci_dev_spec *s)
{
    unsigned i;
    if (!r->object) return NULL;
    for (i = 0; i < MAX_IDS; i++) {
        const struct linuxdrv_pci_id *id = &r->ids[i];
        if (!id->vendor && !id->device && !id->subvendor && !id->subdevice &&
            !id->class_code && !id->class_mask && !id->driver_data) break;
        if (id_matches(id, s)) return id;
    }
    return NULL;
}
int linuxdrv_pci_driver_matches(const struct linuxdrv_pci_dev_spec *s)
{
    unsigned i;
    if (!s || s->already_owned) return 0;
    for (i = 0; i < MAX_DRIVERS; i++) if (match(&drivers[i], s)) return 1;
    return 0;
}
int linuxdrv_pci_set_backend(const struct linuxdrv_pci_backend *b)
{
    unsigned i;
    if (devices) return -16;
    for (i = 0; i < MAX_DRIVERS; i++) if (drivers[i].object) return -16;
    backend = b;
    return 0;
}
int linuxdrv_pci_register_driver(struct linuxdrv_pci_driver *object)
{
    unsigned i;
    const void *ids;
    if (!object) return -22;
    ids = ldrv_ptr(object, A(PCI_DRIVER_IDS));
    if (!ids || !ldrv_ptr(object, A(PCI_DRIVER_PROBE))) return -22;
    for (i = 0; i < MAX_DRIVERS; i++) if (drivers[i].object == object) return -17;
    for (i = 0; i < MAX_DRIVERS; i++) if (!drivers[i].object) {
        int error;
        drivers[i].object = object; drivers[i].ids = ids;
        if (backend && backend->rescan && (error = backend->rescan()) != 0) {
            drivers[i].object = NULL; drivers[i].ids = NULL;
            return error;
        }
        return 0;
    }
    return -12;
}
int linuxdrv_pci_probe_device(const struct linuxdrv_pci_dev_spec *s, struct linuxdrv_pci_dev **out)
{
    struct linuxdrv_pci_dev *d;
    const struct linuxdrv_pci_id *id = NULL;
    struct pci_registration *driver = NULL;
    unsigned i;
    int error;
    if (!out || !s) return -22;
    *out = NULL;
    if (s->already_owned) return -16;
    if (!backend) return -38;
    for (d = devices; d; d = d->next)
        if (d->spec.domain == s->domain && d->spec.bus == s->bus &&
            d->spec.slot == s->slot && d->spec.function == s->function) return -17;
    for (i = 0; i < MAX_DRIVERS; i++) if ((id = match(&drivers[i], s)) != NULL) { driver = &drivers[i]; break; }
    if (!driver) return -19;
    d = ldrv_zalloc(sizeof(*d));
    if (!d) return -12;
    d->object = ldrv_zalloc(A(PCI_DEV_SIZE));
    d->bus_object = ldrv_zalloc(A(PCI_BUS_SIZE));
    if (!d->object || !d->bus_object) { ldrv_free(d->object); ldrv_free(d->bus_object); ldrv_free(d); return -12; }
    d->spec = *s; d->driver = driver; d->dma_mask = UINT64_MAX;
    ldrv_wp(d->object, A(PCI_DEV_BUS), d->bus_object);
    *((uint8_t *)d->bus_object + A(PCI_BUS_NUMBER)) = s->bus;
    ldrv_w32(d->object, A(PCI_DEV_DEVFN), (s->slot << 3) | s->function);
    memcpy((uint8_t *)d->object + A(PCI_DEV_VENDOR), &s->vendor, sizeof(s->vendor));
    memcpy((uint8_t *)d->object + A(PCI_DEV_VENDOR) + 2, &s->device, sizeof(s->device));
    ldrv_wp(d->object, A(PCI_DEV_DEVICE) + A(DEVICE_DMA_MASK), &d->dma_mask);
    ldrv_w64(d->object, A(PCI_DEV_DEVICE) + A(DEVICE_COHERENT_DMA_MASK), UINT64_MAX);
    for (i = 0; i < 6; i++) {
        uint8_t *r = (uint8_t *)d->object + A(PCI_DEV_RESOURCES) + i * A(RESOURCE_STRUCT_SIZE);
        if (s->bars[i].size && s->bars[i].address > UINT64_MAX - (s->bars[i].size - 1)) {
            ldrv_free(d->bus_object); ldrv_free(d->object); ldrv_free(d); return -22;
        }
        ldrv_w64(r, A(RESOURCE_START), s->bars[i].address);
        ldrv_w64(r, A(RESOURCE_END), s->bars[i].size ? s->bars[i].address + s->bars[i].size - 1 : 0);
        ldrv_w64(r, A(RESOURCE_FLAGS), s->bars[i].flags);
    }
    d->next = devices; devices = d;
    error = (int)linuxdrv_call2(ldrv_ptr(driver->object, A(PCI_DRIVER_PROBE)), (uintptr_t)d->object, (uintptr_t)id);
    if (error) {
        /* Failed probes must not retain mappings, interrupts, or bus mastering. */
        (void)linuxdrv_pci_remove_device((struct linuxdrv_pci_dev *)d->object);
        return error;
    }
    *out = d->object;
    d->probed = 1;
    return 0;
}
void *linuxdrv_pci_native_device(const void *object)
{ struct linuxdrv_pci_dev *d = find_device(object); return d ? d->spec.native_device : NULL; }
int linuxdrv_pci_enable_device(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    int error;
    if (!d) return -19;
    if (!backend || !backend->enable) return -38;
    error = backend->enable(d->spec.native_device, 1);
    if (!error) d->enabled = 1;
    return error;
}
void linuxdrv_pci_disable_device(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    if (d && d->enabled && backend && backend->enable) {
        if (!backend->enable(d->spec.native_device, 0)) d->enabled = 0;
    }
}
void linuxdrv_pci_set_master(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    if (d && backend && backend->master) (void)backend->master(d->spec.native_device, 1);
}
int linuxdrv_pci_alloc_irq_vectors(struct linuxdrv_pci_dev *object, unsigned min, unsigned max, unsigned flags)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    int result;
    if (!d || !min || max < min || max > 2048 || d->vector_count || !(flags & 7U) || flags & ~15U) return -22;
    if (!backend || !backend->irq_alloc) return -38;
    result = backend->irq_alloc(d->spec.native_device, min, max, flags);
    if (result < 0) return result;
    if ((unsigned)result < min || (unsigned)result > max) {
        if (backend->irq_free) backend->irq_free(d->spec.native_device);
        return -5;
    }
    d->vector_count = (unsigned)result;
    return result;
}
static int free_irq_vectors(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    int error;
    if (d && d->vector_count && backend && backend->irq_free) {
        error = backend->irq_free(d->spec.native_device);
        if (error) return error;
        d->vector_count = 0;
    }
    return 0;
}
void linuxdrv_pci_free_irq_vectors(struct linuxdrv_pci_dev *object)
{ (void)free_irq_vectors(object); }
void *linuxdrv_pci_iomap(struct linuxdrv_pci_dev *object, int bar, unsigned long maxlen)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    uint64_t size = 0;
    void *address = NULL;
    if (!d || bar < 0 || bar >= 6 || !d->spec.bars[bar].size || !backend || !backend->map) return NULL;
    if (d->maps[bar]) return d->maps[bar];
    if (backend->map(d->spec.native_device, (unsigned)bar, &address, &size)) return NULL;
    if (!address || size < (maxlen && maxlen < d->spec.bars[bar].size ? maxlen : d->spec.bars[bar].size)) {
        if (address && backend->unmap) backend->unmap(d->spec.native_device, (unsigned)bar, address);
        return NULL;
    }
    d->maps[bar] = address;
    return address;
}
void linuxdrv_pci_iounmap(struct linuxdrv_pci_dev *object, void *address)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    unsigned i;
    if (d && address) for (i = 0; i < 6; i++) if (d->maps[i] == address) {
        if (backend && backend->unmap) backend->unmap(d->spec.native_device, i, address);
        d->maps[i] = NULL; return;
    }
}
static int pci_config_read(void *object, unsigned off, uint32_t *value)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    if (!value || off > 4092 || off % 4) return -22;
    *value = UINT32_MAX;
    if (!d) return -19;
    return backend && backend->config_read ? backend->config_read(d->spec.native_device,off,4,value) : -38;
}
static int pci_config_write(void *object, unsigned off, uint32_t value)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    if (off > 4092 || off % 4) return -22;
    if (!d) return -19;
    return backend && backend->config_write ? backend->config_write(d->spec.native_device,off,4,value) : -38;
}
static int pci_request_irq(void *object, unsigned vector, void *handler, void *thread, void *cookie, const char *name, ...)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    (void)name;
    if (!d || vector >= d->vector_count || (!handler && !thread)) return -22;
    return backend && backend->irq_setup ? backend->irq_setup(d->spec.native_device,vector,handler,thread,cookie) : -38;
}
static void pci_free_irq(void *object, unsigned vector, void *cookie)
{
    struct linuxdrv_pci_dev *d = find_device(object);
    if (d && vector < d->vector_count && backend && backend->irq_teardown)
        backend->irq_teardown(d->spec.native_device,vector,cookie);
}
int linuxdrv_pci_remove_device(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d = find_device(object), **link;
    unsigned i;
    int error;
    if (!d) return -19;
    if (d->references) return -16;
    if (d->probed) {
        void *remove = ldrv_ptr(d->driver->object,A(PCI_DRIVER_REMOVE));
        if (remove) (void)linuxdrv_call1(remove,(uintptr_t)d->object);
        d->probed = 0;
    }
    /* Stop and drain interrupts before removing registers their handlers use.
     * A failed teardown retains mappings, device identity and callback leases. */
    error = free_irq_vectors(object);
    if (error) return error;
    for (i = 0; i < 6; i++) linuxdrv_pci_iounmap(object,d->maps[i]);
    if (backend && backend->master) (void)backend->master(d->spec.native_device,0);
    linuxdrv_pci_disable_device(object);
    for (link = &devices; *link != d; link = &(*link)->next) {}
    *link = d->next;
    ldrv_free(d->bus_object); ldrv_free(d->object); ldrv_free(d);
    return 0;
}
void linuxdrv_pci_unregister_driver(struct linuxdrv_pci_driver *object)
{
    unsigned i;
    struct linuxdrv_pci_dev *d, *next;
    for (d = devices; d; d = d->next) if (d->driver->object == object && d->references) return;
    for (d = devices; d; d = next) {
        next = d->next;
        if (d->driver->object == object) {
            int error = backend && backend->detach ? backend->detach(d->spec.native_device) :
                linuxdrv_pci_remove_device(d->object);
            if (error) return;
        }
    }
    for (i = 0; i < MAX_DRIVERS; i++) if (drivers[i].object == object) memset(&drivers[i],0,sizeof(drivers[i]));
}
int linuxdrv_pci_reset_runtime(void)
{
    unsigned i;
    if (devices) return -16;
    for (i = 0; i < MAX_DRIVERS; i++) if (drivers[i].object) return -16;
    backend = NULL;
    return 0;
}
static int register_driver(void *drv, void *owner, const char *name)
{ (void)owner; (void)name; return linuxdrv_pci_register_driver(drv); }
static int prepare_unload(const struct linuxdrv_loaded_module *m)
{
    struct linuxdrv_pci_dev *d, *next;
    uintptr_t base=(uintptr_t)m->arena_base;
    for (d=devices; d; d=next) {
        uintptr_t object=(uintptr_t)d->driver->object;
        int error;
        next=d->next;
        if (object<base || object-base>=m->arena_size) continue;
        error=backend && backend->detach ? backend->detach(d->spec.native_device) :
            linuxdrv_pci_remove_device(d->object);
        if (error) return error;
    }
    return 0;
}
#define PCI_FN(n,f) {#n,(uintptr_t)(const void *)&f,LDRV_ABI_CRC_##n,1,0,0, 0U }
static const struct linuxdrv_symbol symbols[] = {
    PCI_FN(__pci_register_driver,register_driver),
    PCI_FN(pci_unregister_driver,linuxdrv_pci_unregister_driver),
    PCI_FN(pci_enable_device,linuxdrv_pci_enable_device),
    PCI_FN(pci_disable_device,linuxdrv_pci_disable_device),
    PCI_FN(pci_set_master,linuxdrv_pci_set_master),
    PCI_FN(pci_iomap,linuxdrv_pci_iomap),
    PCI_FN(pci_iounmap,linuxdrv_pci_iounmap),
    PCI_FN(pci_alloc_irq_vectors,linuxdrv_pci_alloc_irq_vectors),
    PCI_FN(pci_free_irq_vectors,linuxdrv_pci_free_irq_vectors),
    PCI_FN(pci_request_irq,pci_request_irq),
    PCI_FN(pci_free_irq,pci_free_irq),
    PCI_FN(pci_read_config_dword,pci_config_read),
    PCI_FN(pci_write_config_dword,pci_config_write),
};
static struct linuxdrv_kbi_provider provider = {
    .name="linuxdrv_pci", .syms=symbols, .sym_count=sizeof(symbols)/sizeof(symbols[0]), .active_modules=0,
    .required_machine=LINUXDRV_EM_X86_64, .prepare_unload=prepare_unload,
};
struct linuxdrv_kbi_provider *linuxdrv_pci_provider_get(void) { return &provider; }
int linuxdrv_pci_register_kbi(struct linuxdrv_loader_ctx *ctx) { return linuxdrv_loader_register_provider(ctx,&provider); }
