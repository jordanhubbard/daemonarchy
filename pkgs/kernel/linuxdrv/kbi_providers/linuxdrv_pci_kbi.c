/*- SPDX-License-Identifier: BSD-2-Clause
 * Binary PCI objects and ownership. Registry transitions use a short IRQ-safe
 * gate; native allocations, resource operations and foreign callbacks run
 * outside it. Permanent driver leases cover asynchronous native probing.
 */
#include "../include/linuxdrv_pci.h"
#define LDRV_ABI_ALLOC_TYPE M_LINUXDRV_PCI
#include "linuxdrv_binary_access.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/taskqueue.h>
#include <machine/cpufunc.h>
MALLOC_DEFINE(M_LINUXDRV_PCI, "linuxdrv_pci", "Linux binary PCI objects");
static struct mtx gate;
MTX_SYSINIT(linuxdrv_pci_gate, &gate, "linuxdrv pci", MTX_SPIN);
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
static void wait_change(void *p) { (void)msleep_spin(p, &gate, "ldrv_pci", 0); }
static void wake(void *p) { wakeup(p); }
static uintptr_t thread_token(void) { return (uintptr_t)curthread; }
#define REQUIRE(c) KASSERT((c), ("linuxdrv pci invariant: " #c))
#else
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static void lock(void) { assert(pthread_mutex_lock(&gate) == 0); }
static void unlock(void) { assert(pthread_mutex_unlock(&gate) == 0); }
static void wait_change(void *p) { (void)p; assert(pthread_cond_wait(&changed, &gate) == 0); }
static void wake(void *p) { (void)p; assert(pthread_cond_broadcast(&changed) == 0); }
static uintptr_t thread_token(void) { static _Thread_local unsigned token; return (uintptr_t)&token; }
#define REQUIRE(c) assert(c)
#endif
#define A(n) LDRV_ABI_##n
#define MAX_DRIVERS 32U
#define MAX_IDS 256U
struct pci_registration {
    void *object, *probe, *remove;
    const struct linuxdrv_pci_id *ids;
    struct linuxdrv_callback_ref *probe_lease, *remove_lease;
    void *pm[4];
    struct linuxdrv_callback_ref *pm_leases[4];
    uintptr_t unregistering;
    uint64_t sequence;
    unsigned probes;
    int registering, closing;
};
struct pci_bus {
    uint32_t domain;
    uint8_t number;
    unsigned devices;
    void *object;
    struct pci_bus *next;
};
struct linuxdrv_pci_dev {
    void *object;
    char name[32];
    struct pci_bus *bus, *retired_bus;
    struct linuxdrv_pci_dev_spec spec;
    const struct linuxdrv_pci_backend *backend;
    struct pci_registration *driver;
    void *maps[6];
    uint64_t map_sizes[6];
    unsigned bar_users[6],user_maps,deferred_unmap;
    unsigned vector_count, references, operations, region_mask, bar_busy, mapped_mask, wc_mask;
    unsigned enabled, dma_users, irq_type;
    int *irq_numbers;
    uint16_t original_decode;
    uint64_t dma_mask;
    uintptr_t probe_owner, remove_owner;
    int probed, native_hold, regions_busy, irq_busy, failed, probe_failed;
    unsigned pm_prepared,pm_suspended,pm_resume_attempted;
    int pm_error;
    struct linuxdrv_pci_dev *next;
};
struct linuxdrv_pci_user_ref {
    struct linuxdrv_pci_dev *device;
    unsigned bar;
};
static unsigned user_mapping_holds;
static int unmap_index(struct linuxdrv_pci_dev *,unsigned,void *,int);
struct closing_range {
    const struct linuxdrv_loaded_module *module;
    uintptr_t base;
    size_t size;
    struct linuxdrv_cleanup *cleanup;
    struct closing_range *next;
};
static const struct linuxdrv_pci_backend *backend;
static struct pci_registration drivers[MAX_DRIVERS];
static struct linuxdrv_pci_dev *devices;
/* Only name is exposed by the admitted bus-type profile. Its remaining image
 * bytes are zero; it is not a native bus object or a Linux callback table. */
static const struct {
    const char *name;
    uint8_t remaining[LDRV_ABI_BUS_SIZE-sizeof(void *)];
} pci_type={"pci",{0}};
_Static_assert(sizeof(pci_type)==LDRV_ABI_BUS_SIZE,"PCI bus type image");
static struct pci_bus *buses;
static struct closing_range *closing_ranges;
static unsigned transactions;
static uint64_t registration_sequence;
static struct pci_pm_session {
    struct linuxdrv_pci_dev **devices;
    unsigned count,prepared;
    uintptr_t owner;
    int callback,finishing;
} power_session;
static struct linuxdrv_pci_dev *find_device(const void *object)
{
    struct linuxdrv_pci_dev *d;
    for (d = devices; d; d = d->next)
        if (d->object == object || (const uint8_t *)d->object + A(PCI_DEV_DEVICE) == object) return d;
    return NULL;
}
static struct linuxdrv_pci_dev *find_bdf(uint32_t domain, unsigned bus, unsigned devfn)
{
    struct linuxdrv_pci_dev *d;
    for (d = devices; d; d = d->next)
        if (d->spec.domain == domain && d->spec.bus == bus &&
            ((unsigned)d->spec.slot << 3 | d->spec.function) == devfn) return d;
    return NULL;
}
static int admitted(struct linuxdrv_pci_dev *d)
{ return d != NULL && (!d->remove_owner || d->remove_owner == thread_token()); }
static int managed(struct linuxdrv_pci_dev *d)
{ return admitted(d) && d->driver != NULL; }
int linuxdrv_pci_dma_acquire_for(void *object, int coherent, void **owner, void **native, uint64_t *mask)
{
    struct linuxdrv_pci_dev *d;
    if (!owner || !native || !mask || (coherent != 0 && coherent != 1)) return -22;
    lock(); d = find_device(object);
    if (!managed(d) || d->failed || d->driver->closing || d->references == UINT32_MAX) {
        unlock(); return -19;
    }
    d->references++; d->dma_users++;
    *owner = d; *native = d->spec.native_device;
    *mask = coherent ? ldrv_u64(d->object, A(PCI_DEV_DEVICE) + A(DEVICE_COHERENT_DMA_MASK)) : d->dma_mask;
    unlock(); return 0;
}
int linuxdrv_pci_dma_acquire(void *object, void **owner, void **native, uint64_t *mask)
{ return linuxdrv_pci_dma_acquire_for(object, 1, owner, native, mask); }
void linuxdrv_pci_dma_release(void *owner)
{
    struct linuxdrv_pci_dev *d = owner;
    lock(); REQUIRE(d->dma_users && d->references);
    d->dma_users--; d->references--; wake(d); unlock();
}
int linuxdrv_pci_dma_set_mask(void *object, uint64_t mask, int coherent)
{
    struct linuxdrv_pci_dev *d; int error = 0;
    if (mask < UINT32_MAX || (mask & (mask + 1)) || (coherent != 0 && coherent != 1)) return -22;
    lock(); d = find_device(object);
    if (!managed(d) || d->failed || d->driver->closing) error = -19;
    else if (d->dma_users) error = -16;
    else if (coherent) ldrv_w64(d->object, A(PCI_DEV_DEVICE) + A(DEVICE_COHERENT_DMA_MASK), mask);
    else d->dma_mask = mask;
    unlock(); return error;
}
static struct pci_client { int (*prepare)(void *); unsigned running; } clients[8];
int linuxdrv_pci_register_client(int (*prepare)(void *))
{
    unsigned i,free_slot=8;
    if(!prepare)return -22;
    lock();
    for(i=0;i<8;i++) {
        if(clients[i].prepare==prepare) { unlock();return -17; }
        if(!clients[i].prepare)free_slot=i;
    }
    if(free_slot<8)clients[free_slot].prepare=prepare;
    unlock();return free_slot<8 ? 0 : -12;
}
int linuxdrv_pci_unregister_client(int (*prepare)(void *))
{
    unsigned i;int error=-2;
    lock();
    for(i=0;i<8;i++) {
        if(clients[i].prepare!=prepare)continue;
        if(clients[i].running)error=-16;else { clients[i].prepare=NULL;error=0; }
        break;
    }
    unlock();return error;
}
static int prepare_clients(struct linuxdrv_pci_dev *d)
{
    unsigned i;int error=0;
    for(i=0;i<8;i++) {
        int (*prepare)(void *);
        lock();prepare=clients[i].prepare;if(prepare)clients[i].running++;unlock();
        if(!prepare)continue;
        error=prepare(d->object);
        lock();clients[i].running--;unlock();if(error)break;
    }
    return error;
}
static int in_range(uintptr_t value, uintptr_t base, size_t size)
{ return value >= base && value - base < size; }
static int closing(const void *fn)
{
    struct closing_range *r;
    for (r = closing_ranges; r; r = r->next) if (in_range((uintptr_t)fn, r->base, r->size)) return 1;
    return 0;
}
static int closing_descriptor(const void *object)
{
    struct closing_range *r;
    for (r = closing_ranges; r; r = r->next)
        if (in_range((uintptr_t)object, (uintptr_t)r->module->arena_base, r->module->arena_size)) return 1;
    return 0;
}
static void clear_closing_range(void *argument)
{
    struct closing_range *r = argument, **link;
    lock();
    for (link = &closing_ranges; *link && *link != r; link = &(*link)->next) {}
    if (*link) *link = r->next;
    unlock();
    linuxdrv_cleanup_put(r->cleanup);
    ldrv_free(r);
}
static int close_registration_admission(const struct linuxdrv_loaded_module *module)
{
    struct closing_range *r, *old;
    struct linuxdrv_callback_ref *lease;
    int error;
    if (module->e_machine != linuxdrv_host_elf_machine() || !module->exec_size) return 0;
    lock();
    for (r = closing_ranges; r; r = r->next) if (r->module == module) { unlock(); return 0; }
    unlock();
    r = ldrv_zalloc(sizeof(*r));
    if (!r) return -12;
    r->module = module; r->base = (uintptr_t)module->exec_base; r->size = module->exec_size;
    error = linuxdrv_callback_acquire(module->exec_base, &lease);
    if (error) { ldrv_free(r); return error; }
    error = linuxdrv_callback_add_cleanup(lease, clear_closing_range, r, &r->cleanup);
    if (error) { linuxdrv_callback_release(lease); ldrv_free(r); return error; }
    lock();
    for (old = closing_ranges; old; old = old->next) if (old->module == module) break;
    if (!old) { r->next = closing_ranges; closing_ranges = r; }
    unlock();
    if (old) linuxdrv_cleanup_run(r->cleanup);
    linuxdrv_callback_release(lease);
    return 0;
}
static int id_matches(const struct linuxdrv_pci_id *id, const struct linuxdrv_pci_dev_spec *s)
{
    return (id->vendor == UINT32_MAX || id->vendor == s->vendor) &&
        (id->device == UINT32_MAX || id->device == s->device) &&
        (id->subvendor == UINT32_MAX || id->subvendor == s->subvendor) &&
        (id->subdevice == UINT32_MAX || id->subdevice == s->subdevice) &&
        !((s->class_code ^ id->class_code) & id->class_mask);
}
static const struct linuxdrv_pci_id *match(struct pci_registration *r, const struct linuxdrv_pci_dev_spec *s)
{
    unsigned i;
    if (!r->object || r->closing) return NULL;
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
    unsigned i; int found = 0;
    if (!s || s->already_owned) return 0;
    lock();
    for (i = 0; i < MAX_DRIVERS; i++) if (match(&drivers[i], s)) { found = 1; break; }
    unlock(); return found;
}
int linuxdrv_pci_set_backend(const struct linuxdrv_pci_backend *b)
{
    unsigned i; int error = 0;
    if (b && (b->abi_version != LINUXDRV_PCI_BACKEND_ABI_VERSION || b->struct_size != sizeof(*b))) return -22;
    lock();
    if (devices || transactions || closing_ranges) error = -16;
    for (i = 0; i < MAX_DRIVERS; i++) if (drivers[i].object) error = -16;
    if (!error) { backend = b; registration_sequence = 0; }
    unlock(); return error;
}
/* New objects are private until committed under the gate. The candidate bus is
 * discarded if another function already created the canonical bus object. */
static struct linuxdrv_pci_dev *allocate_device(const struct linuxdrv_pci_dev_spec *s)
{
    struct linuxdrv_pci_dev *d;
    unsigned i;
    if (s->slot > 31 || s->function > 7) return NULL;
    for (i = 0; i < 6; i++) if (s->bars[i].size && s->bars[i].address > UINT64_MAX - (s->bars[i].size - 1)) return NULL;
    d = ldrv_zalloc(sizeof(*d));
    if (!d) return NULL;
    d->bus = ldrv_zalloc(sizeof(*d->bus));
    d->object = ldrv_zalloc(A(PCI_DEV_SIZE));
    if (d->bus) d->bus->object = ldrv_zalloc(A(PCI_BUS_SIZE));
    if (!d->object || !d->bus || !d->bus->object) {
        if (d->bus) { ldrv_free(d->bus->object); ldrv_free(d->bus); }
        ldrv_free(d->object); ldrv_free(d); return NULL;
    }
    d->spec = *s; d->dma_mask = UINT32_MAX;
    (void)snprintf(d->name,sizeof(d->name),"%04x:%02x:%02x.%u",s->domain,s->bus,s->slot,s->function);
    ldrv_wp(d->object,A(PCI_DEV_DEVICE)+A(DEVICE_KOBJECT_NAME),d->name);
    ldrv_wp(d->object,A(PCI_DEV_DEVICE)+A(DEVICE_BUS),&pci_type);
    ldrv_w32(d->object,A(PCI_DEV_IRQ),s->irq);
    d->bus->domain = s->domain; d->bus->number = s->bus;
    *((uint8_t *)d->bus->object + A(PCI_BUS_NUMBER)) = s->bus;
    ldrv_w32(d->object, A(PCI_DEV_DEVFN), (s->slot << 3) | s->function);
    memcpy((uint8_t *)d->object + A(PCI_DEV_VENDOR), &s->vendor, sizeof(s->vendor));
    memcpy((uint8_t *)d->object + A(PCI_DEV_VENDOR) + 2, &s->device, sizeof(s->device));
    memcpy((uint8_t *)d->object + A(PCI_DEV_SUBVENDOR), &s->subvendor, sizeof(s->subvendor));
    memcpy((uint8_t *)d->object + A(PCI_DEV_SUBDEVICE), &s->subdevice, sizeof(s->subdevice));
    ldrv_w32(d->object, A(PCI_DEV_CLASS), s->class_code);
    *((uint8_t *)d->object + A(PCI_DEV_REVISION)) = s->revision;
    ldrv_wp(d->object, A(PCI_DEV_DEVICE) + A(DEVICE_DMA_MASK), &d->dma_mask);
    ldrv_w64(d->object, A(PCI_DEV_DEVICE) + A(DEVICE_COHERENT_DMA_MASK), UINT32_MAX);
    for (i = 0; i < 6; i++) {
        uint8_t *r = (uint8_t *)d->object + A(PCI_DEV_RESOURCES) + i * A(RESOURCE_STRUCT_SIZE);
        ldrv_w64(r, A(RESOURCE_START), s->bars[i].address);
        ldrv_w64(r, A(RESOURCE_END), s->bars[i].size ? s->bars[i].address + s->bars[i].size - 1 : 0);
        ldrv_w64(r, A(RESOURCE_FLAGS), s->bars[i].flags);
    }
    return d;
}
static struct pci_bus *commit_device(struct linuxdrv_pci_dev *d)
{
    struct pci_bus *b, *unused = NULL;
    for (b = buses; b; b = b->next) if (b->domain == d->spec.domain && b->number == d->spec.bus) break;
    if (b) { unused = d->bus; d->bus = b; }
    else { b = d->bus; b->next = buses; buses = b; }
    b->devices++;
    ldrv_wp(d->object, A(PCI_DEV_BUS), b->object);
    d->next = devices; devices = d;
    return unused;
}
static void free_bus(struct pci_bus *b)
{ if (b) { ldrv_free(b->object); ldrv_free(b); } }
static void discard_device(struct linuxdrv_pci_dev *d)
{ if (d) { free_bus(d->bus); ldrv_free(d->object); ldrv_free(d); } }
static void unlink_device(struct linuxdrv_pci_dev *d)
{
    struct linuxdrv_pci_dev **link;
    struct pci_bus **bp;
    for (link = &devices; *link != d; link = &(*link)->next) {}
    *link = d->next;
    REQUIRE(d->bus->devices); d->bus->devices--;
    if (!d->bus->devices) {
        for (bp = &buses; *bp != d->bus; bp = &(*bp)->next) {}
        *bp = d->bus->next; d->retired_bus = d->bus;
    }
    transactions++; /* keeps the backend alive until disposal finishes */
}
static void dispose_device(struct linuxdrv_pci_dev *d)
{
    if (!d) return;
    if (d->native_hold) d->backend->put(d->spec.native_device);
    free_bus(d->retired_bus); ldrv_free(d->object); ldrv_free(d);
    lock(); REQUIRE(transactions); transactions--; unlock();
}
#ifdef _KERNEL
static struct linuxdrv_pci_dev *retired_devices;
static void dispose_worker(void *argument,int pending)
{
    struct linuxdrv_pci_dev *d;(void)argument;(void)pending;
    for(;;) {
        lock();d=retired_devices;if(d)retired_devices=d->next;unlock();
        if(!d)break;dispose_device(d);
    }
}
static struct task dispose_task=TASK_INITIALIZER(0,dispose_worker,NULL);
#endif
/* The interrupt flag is read on amd64 only, as in the rest of linuxdrv: elsewhere the critical-section and interrupt-nesting tests stand alone. */
#if defined(__amd64__)
#define LDRV_IRQS_ENABLED() ((read_rflags()&0x200)!=0)
#else
#define LDRV_IRQS_ENABLED() 1
#endif
/* Lookup-only objects release a native newbus reference under the topology
 * lock. Never take that sleep lock from a foreign IRQ's last put_device. */
static void dispose_reference(struct linuxdrv_pci_dev *d)
{
#ifdef _KERNEL
    if(d && (curthread->td_critnest || curthread->td_intr_nesting_level ||
        !THREAD_CAN_SLEEP() || !LDRV_IRQS_ENABLED())) {
        lock();d->next=retired_devices;retired_devices=d;unlock();
        taskqueue_enqueue(taskqueue_thread,&dispose_task);return;
    }
#endif
    dispose_device(d);
}
void linuxdrv_pci_drain_disposals(void)
{
#ifdef _KERNEL
    taskqueue_drain(taskqueue_thread,&dispose_task);
#endif
}
static struct linuxdrv_pci_dev *retire_lookup(struct linuxdrv_pci_dev *d)
{
    if (!d->driver && !d->references && !d->operations && !d->probe_owner && !d->enabled) {
        unlink_device(d); return d;
    }
    return NULL;
}
static void operation_put(struct linuxdrv_pci_dev *d)
{
    struct linuxdrv_pci_dev *retired;
    lock(); REQUIRE(d->operations); d->operations--; wake(d); retired = retire_lookup(d); unlock();
    dispose_device(retired);
}
static int pm_sleepable(void)
{
#ifdef _KERNEL
    return !curthread->td_critnest && !curthread->td_intr_nesting_level &&
        THREAD_CAN_SLEEP() && LDRV_IRQS_ENABLED();
#else
    return 1;
#endif
}
int linuxdrv_pci_pm_active(void)
{ int active;lock();active=power_session.owner!=0;unlock();return active; }
static int pm_owned(void)
{ return power_session.owner==thread_token() && !power_session.callback && !power_session.finishing; }
static int bdf_after(struct linuxdrv_pci_dev *a,struct linuxdrv_pci_dev *b)
{
    if(a->spec.domain!=b->spec.domain)return a->spec.domain>b->spec.domain;
    if(a->spec.bus!=b->spec.bus)return a->spec.bus>b->spec.bus;
    if(a->spec.slot!=b->spec.slot)return a->spec.slot>b->spec.slot;
    return a->spec.function>b->spec.function;
}
unsigned linuxdrv_pci_user_mapping_count(void)
{ unsigned n;lock();n=user_mapping_holds;unlock();return n; }
int linuxdrv_pci_user_hold(void *device,struct linuxdrv_pci_user_ref **out)
{
    struct linuxdrv_pci_user_ref *ref;struct linuxdrv_pci_dev *d;int error=0;
    if(!out)return -22;
    *out=NULL;if(!pm_sleepable())return -11;
    ref=ldrv_zalloc(sizeof(*ref));if(!ref)return -12;
    lock();d=find_device(device);
    if(!managed(d) || d->failed || !d->probed || !d->enabled || d->probe_owner ||
        d->remove_owner || d->driver->closing || d->pm_prepared || power_session.owner)error=-16;
    else if(d->references==UINT32_MAX || d->user_maps==UINT32_MAX || user_mapping_holds==UINT32_MAX)error=-75;
    else { d->references++;d->user_maps++;user_mapping_holds++;ref->device=d;ref->bar=UINT32_MAX;*out=ref; }
    unlock();if(error)ldrv_free(ref);return error;
}
int linuxdrv_pci_user_bar_pin(struct linuxdrv_pci_user_ref *ref,
    struct linuxdrv_callback_ref *owner,uint64_t start,size_t length,unsigned mode,void **mapped)
{
    struct linuxdrv_pci_dev *d;uint64_t offset;unsigned bar;int error=-22;
    uint64_t identity=linuxdrv_callback_owner_id(owner);
    if(!ref || !mapped || !length || ((start|length)&4095U))return -22;
    *mapped=NULL;if(!pm_sleepable())return -11;
#ifdef _KERNEL
    if(!identity)return -22;
#endif
    if(mode!=1 && mode!=2 && mode!=3)return -95;
    d=ref->device;lock();
    if(ref->bar!=UINT32_MAX || d->remove_owner || d->failed || d->driver->closing ||
        linuxdrv_callback_owner_id(d->driver->probe_lease)!=identity) { unlock();return -16; }
    for(bar=0;bar<6;bar++) {
        if(!(d->spec.bars[bar].flags&0x200) || start<d->spec.bars[bar].address)continue;
        offset=start-d->spec.bars[bar].address;
        if(offset>=d->spec.bars[bar].size || length>d->spec.bars[bar].size-offset)continue;
        while(d->bar_busy&(1U<<bar))wait_change(d);
        if(d->failed || d->driver->closing || d->remove_owner ||
            !(d->mapped_mask&(1U<<bar)) || (d->deferred_unmap&(1U<<bar)) ||
            !!(d->wc_mask&(1U<<bar))!=(mode==1) || offset>=d->map_sizes[bar] || length>d->map_sizes[bar]-offset ||
            offset>UINTPTR_MAX-(uintptr_t)d->maps[bar] || length>UINTPTR_MAX-(uintptr_t)d->maps[bar]-offset)break;
        if(d->bar_users[bar]==UINT32_MAX) { error=-75;break; }
        d->bar_users[bar]++;ref->bar=bar;*mapped=(char *)d->maps[bar]+offset;error=0;break;
    }
    unlock();return error;
}
int linuxdrv_pci_user_release(struct linuxdrv_pci_user_ref *ref)
{
    struct linuxdrv_pci_dev *d;unsigned bar;int deferred=0,error=0;
    if(!ref)return -22;
    d=ref->device;bar=ref->bar;lock();REQUIRE(d->user_maps && d->references && user_mapping_holds);
    if(bar!=UINT32_MAX) {
        REQUIRE(d->bar_users[bar]);d->bar_users[bar]--;
        deferred=!d->bar_users[bar] && (d->deferred_unmap&(1U<<bar));
    }
    unlock();
    /* Keep the device mapping hold until native unmap finishes. */
    if(deferred)error=unmap_index(d->object,bar,NULL,2);
    lock();d->user_maps--;d->references--;user_mapping_holds--;wake(d);unlock();ldrv_free(ref);return error;
}

int linuxdrv_pci_pm_prepare_all(void)
{
    struct linuxdrv_pci_dev *d,**items,*value;unsigned i,j,count=0;int error=0;
    if(!pm_sleepable())return -11;
    error=linuxdrv_device_power_begin();if(error)return error;
    lock();
    if(!backend || power_session.owner || transactions)error=-16;
    for(i=0;!error && i<MAX_DRIVERS;i++)if(drivers[i].object &&
        (drivers[i].closing || drivers[i].registering || drivers[i].unregistering || drivers[i].probes))error=-16;
    for(d=devices;!error && d;d=d->next)if(d->driver) {
        if(d->failed || !d->probed || d->probe_owner || d->remove_owner || d->user_maps || d->operations==UINT32_MAX || count==UINT32_MAX)error=-16;
        else count++;
    }
    if(error) { unlock();linuxdrv_device_power_end();return error; }
    power_session.owner=thread_token();transactions++;unlock();
    items=count ? ldrv_zalloc((size_t)count*sizeof(*items)) : NULL;
    if(count && !items) {
        lock();memset(&power_session,0,sizeof(power_session));transactions--;unlock();linuxdrv_device_power_end();return -12;
    }
    lock();i=0;
    for(d=devices;d;d=d->next)if(d->driver) {
        REQUIRE(i<count && d->probed && !d->remove_owner);
        d->operations++;d->pm_prepared=d->pm_suspended=d->pm_resume_attempted=0;d->pm_error=0;items[i++]=d;
    }
    REQUIRE(i==count);power_session.devices=items;power_session.count=count;power_session.callback=1;unlock();
    /* Stable parent-bus/BDF order for the all-device prepare/complete phases.
     * Actual suspend/resume order remains native newbus's responsibility. */
    for(i=1;i<count;i++) {
        value=items[i];j=i;while(j && bdf_after(items[j-1],value)) { items[j]=items[j-1];j--; }items[j]=value;
    }
    for(i=0;i<count;i++) {
        d=items[i];
        error=d->driver->pm[0] ? (int)linuxdrv_call1(d->driver->pm[0],(uintptr_t)d->object+A(PCI_DEV_DEVICE)) : 0;
        if(error<0)break;
        /* Positive prepare permits direct-complete only for a runtime-suspended
         * device. This profile has no runtime PM, so it still suspends. */
        lock();d->pm_prepared=1;power_session.prepared++;unlock();
    }
    lock();power_session.callback=0;unlock();
    if(error<0) { (void)linuxdrv_pci_pm_complete_all();return error; }
    return 0;
}
static int pm_device(struct linuxdrv_pci_dev *object,int resume)
{
    struct linuxdrv_pci_dev *d;void *function;int error;
    if(!pm_sleepable())return -11;
    lock();d=find_device(object);
    if(!pm_owned() || !d || !d->pm_prepared || power_session.prepared!=power_session.count) { unlock();return -16; }
    if(resume && !d->pm_suspended) { error=d->pm_error;unlock();return error; }
    if((!resume && d->pm_suspended) || (resume && d->pm_resume_attempted)) { unlock();return -16; }
    function=d->driver->pm[resume ? 3 : 2];power_session.callback=1;
    if(resume)d->pm_resume_attempted=1;
    unlock();error=function ? (int)linuxdrv_call1(function,(uintptr_t)d->object+A(PCI_DEV_DEVICE)) : 0;
    if(error>0)error=-5;
    lock();power_session.callback=0;d->pm_error=error;
    if(resume) {
        d->pm_suspended=0;
        if(error)d->failed=1;
    } else if(!error) { d->pm_suspended=1;d->pm_resume_attempted=0; }
    unlock();return error;
}
int linuxdrv_pci_pm_suspend(struct linuxdrv_pci_dev *d) { return pm_device(d,0); }
int linuxdrv_pci_pm_resume(struct linuxdrv_pci_dev *d) { return pm_device(d,1); }
int linuxdrv_pci_pm_complete_all(void)
{
    struct linuxdrv_pci_dev **items,*d;unsigned i,count,prepared;int error=0;
    if(!pm_sleepable())return -11;
    lock();if(!power_session.owner) { unlock();return 0; }
    if(!pm_owned()) { unlock();return -16; }
    items=power_session.devices;count=power_session.count;prepared=power_session.prepared;
    for(i=0;i<count;i++)if(items[i]->pm_suspended) { unlock();return -16; }
    power_session.finishing=1;power_session.callback=1;unlock();
    for(i=prepared;i>0;i--) {
        d=items[i-1];
        if(d->driver->pm[1])(void)linuxdrv_call1(d->driver->pm[1],(uintptr_t)d->object+A(PCI_DEV_DEVICE));
    }
    lock();
    for(i=0;i<count;i++) {
        d=items[i];REQUIRE(d->operations);d->operations--;d->pm_prepared=0;
        if(!error)error=d->pm_error;wake(d);
    }
    memset(&power_session,0,sizeof(power_session));REQUIRE(transactions);transactions--;unlock();
    ldrv_free(items);linuxdrv_device_power_end();return error;
}
static int unregister_driver(void *object)
{
    struct pci_registration *r = NULL;
    struct linuxdrv_callback_ref *probe_lease, *remove_lease,*pm_leases[4];
    uint64_t sequence;
    unsigned i;
    lock();if(power_session.owner) { unlock();return -16; }
    for (i = 0; i < MAX_DRIVERS; i++) if (drivers[i].object == object) { r = &drivers[i]; break; }
    if (!r) { unlock(); return 0; }
    sequence = r->sequence;
    r->closing = 1;
    while (r->unregistering && r->unregistering != thread_token()) {
        wait_change(r);
        if (r->object != object || r->sequence != sequence) { unlock(); return 0; }
    }
    if (r->unregistering) { unlock(); return -16; }
    r->unregistering = thread_token();
    while (r->registering || r->probes) wait_change(r);
    for (;;) {
        struct linuxdrv_pci_dev *d;
        void *foreign, *native;
        int error;
        for (d = devices; d; d = d->next) if (d->driver == r) break;
        if (!d) break;
        if (d->remove_owner) { wait_change(d); continue; }
        foreign = d->object; native = d->spec.native_device;
        d->remove_owner = thread_token();
        unlock();
        error = backend && backend->detach ? backend->detach(native) : linuxdrv_pci_remove_device(foreign);
        lock();
        d = find_device(foreign);
        if (d) { d->remove_owner = 0; wake(d); }
        if (error || d) {
            r->unregistering = 0; wake(r); unlock(); return error ? error : -16;
        }
    }
    probe_lease = r->probe_lease; remove_lease = r->remove_lease;
    memcpy(pm_leases,r->pm_leases,sizeof(pm_leases));
    memset(r, 0, sizeof(*r)); wake(r);
    transactions++;
    unlock();
    linuxdrv_callback_release(remove_lease); linuxdrv_callback_release(probe_lease);
    for(i=0;i<4;i++)linuxdrv_callback_release(pm_leases[i]);
    lock(); transactions--; unlock();
    return 0;
}
int linuxdrv_pci_register_driver(struct linuxdrv_pci_driver *object)
{
    struct pci_registration registration, *r = NULL;
    const struct linuxdrv_pci_backend *b;
    unsigned i; int error;void *pm;
    if (!object) return -22;
    memset(&registration, 0, sizeof(registration));
    registration.object = object;
    registration.ids = ldrv_ptr(object, A(PCI_DRIVER_IDS));
    registration.probe = ldrv_ptr(object, A(PCI_DRIVER_PROBE));
    registration.remove = ldrv_ptr(object, A(PCI_DRIVER_REMOVE));
    if (!registration.ids || !registration.probe) return -22;
    if(ldrv_ptr(object,A(PCI_DRIVER_LEGACY_SUSPEND)) || ldrv_ptr(object,A(PCI_DRIVER_LEGACY_RESUME)))return -95;
    pm=ldrv_ptr(object,A(PCI_DRIVER_PM));
    if(pm) {
        /* Runtime, hibernation, late and noirq callbacks require their own
         * native phases. Never silently ignore a nonempty unsupported slot. */
        for(i=4;i<A(DEV_PM_OPS_SIZE)/sizeof(void *);i++)if(ldrv_ptr(pm,i*sizeof(void *)))return -95;
        for(i=0;i<4;i++)registration.pm[i]=ldrv_ptr(pm,i*sizeof(void *));
    }
    error = linuxdrv_callback_acquire(registration.probe, &registration.probe_lease);
    if (error) return error;
    if (registration.remove && (error = linuxdrv_callback_acquire(registration.remove, &registration.remove_lease))) {
        linuxdrv_callback_release(registration.probe_lease); return error;
    }
    for(i=0;i<4;i++)if(registration.pm[i] &&
        (error=linuxdrv_callback_acquire(registration.pm[i],&registration.pm_leases[i])))goto release;
    lock();
    if (closing(registration.probe) || closing(registration.remove) || closing_descriptor(object)) error = -16;
    if(power_session.owner)error=-16;
    for(i=0;i<4;i++)if(closing(registration.pm[i]))error=-16;
    if (registration_sequence == UINT64_MAX) error = -16;
    for (i = 0; i < MAX_DRIVERS; i++) if (drivers[i].object == object) error = -17;
    if (!error) for (i = 0; i < MAX_DRIVERS; i++) if (!drivers[i].object) { r = &drivers[i]; break; }
    if (!error && !r) error = -12;
    if (!error) {
        ldrv_wp((uint8_t *)object+A(PCI_DRIVER_DRIVER),A(DRIVER_NAME),ldrv_ptr(object,A(PCI_DRIVER_NAME)));
        *r = registration; r->sequence = ++registration_sequence;
        r->registering = 1; b = backend; transactions++;
    } else b = NULL;
    unlock();
    if (error) {
release:
        for(i=0;i<4;i++)linuxdrv_callback_release(registration.pm_leases[i]);
        linuxdrv_callback_release(registration.remove_lease); linuxdrv_callback_release(registration.probe_lease);
        return error;
    }
    error = b && b->rescan ? b->rescan() : 0;
    lock(); r->registering = 0; transactions--; wake(r); unlock();
    if (error) (void)unregister_driver(object);
    return error;
}
int linuxdrv_pci_probe_device(const struct linuxdrv_pci_dev_spec *s, struct linuxdrv_pci_dev **out)
{
    struct linuxdrv_pci_dev *candidate, *d;
    struct pci_registration *r = NULL;
    struct pci_bus *unused = NULL;
    const struct linuxdrv_pci_id *id = NULL;
    const struct linuxdrv_pci_backend *b;
    void *object;
    unsigned i; int error, held = 0;
    if (!s || !out || s->slot > 31 || s->function > 7) return -22;
    *out = NULL;
    if (s->already_owned) return -16;
    candidate = allocate_device(s);
    if (!candidate) return -12;
    lock();
    b = backend;
    if(power_session.owner) { unlock();discard_device(candidate);return -16; }
    if (!b) { unlock(); discard_device(candidate); return -38; }
    for (i = 0; i < MAX_DRIVERS; i++) if ((id = match(&drivers[i], s))) { r = &drivers[i]; break; }
    if (!r) { unlock(); discard_device(candidate); return -19; }
    d = find_bdf(s->domain, s->bus, (s->slot << 3) | s->function);
    if (d && (d->driver || d->probe_owner || d->remove_owner)) {
        unlock(); discard_device(candidate); return -17;
    }
    if (!d) { d = candidate; candidate = NULL; unused = commit_device(d); }
    d->probe_owner = thread_token();
    while (d->operations) wait_change(d);
    held = d->native_hold; d->native_hold = 0;
    d->spec = *s; d->backend = b; d->driver = r; d->failed = d->probe_failed = 0;
    __atomic_store_n((uintptr_t *)((uint8_t *)d->object+A(PCI_DEV_DEVICE)+A(DEVICE_DRIVER)),
        (uintptr_t)r->object+A(PCI_DRIVER_DRIVER),__ATOMIC_RELEASE);
    r->probes++; object = d->object;
    unlock();
    discard_device(candidate); free_bus(unused);
    if (held) b->put(s->native_device);
    error = (int)linuxdrv_call2(r->probe, (uintptr_t)object, (uintptr_t)id);
    if (error) {
        lock(); d->failed = d->probe_failed = 1; unlock();
        (void)linuxdrv_pci_remove_device(object);
    }
    lock();
    d = find_device(object);
    if (d) {
        d->probe_owner = 0;
        if (!error) d->probed = 1;
        *out = d->object; /* failed cleanup must retain its native binding */
        wake(d);
    }
    REQUIRE(r->probes); r->probes--; wake(r);
    unlock(); return error;
}
void *linuxdrv_pci_native_device(const void *object)
{
    struct linuxdrv_pci_dev *d; void *native;
    lock(); d = find_device(object); native = admitted(d) ? d->spec.native_device : NULL; unlock(); return native;
}
/* Configuration callbacks are non-sleeping. Gate ownership serializes command
 * read/modify/write with reference and removal transitions, including IRQ use. */
static int enable_device(struct linuxdrv_pci_dev *object, int mode)
{
    struct linuxdrv_pci_dev *d; uint32_t command = 0; int error;
    lock(); d = find_device(object);
    if (!admitted(d)) error = -19;
    else if (!d->backend->enable || !d->backend->config_read) error = -38;
    else if (d->enabled == UINT32_MAX) error = -16;
    else {
        error = d->enabled ? 0 : d->backend->config_read(d->spec.native_device, 4, 2, &command);
        if (!error && !d->enabled) d->original_decode = (uint16_t)command;
        if (!error) error = d->backend->enable(d->spec.native_device, mode, d->original_decode);
        if (!error) { d->enabled++; ldrv_w32(d->object, A(PCI_DEV_ENABLE_COUNT), d->enabled); }
    }
    unlock(); return error;
}
int linuxdrv_pci_enable_device(struct linuxdrv_pci_dev *d) { return enable_device(d, 1); }
int linuxdrv_pci_enable_device_mem(struct linuxdrv_pci_dev *d) { return enable_device(d, 2); }
void linuxdrv_pci_disable_device(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d, *retired = NULL;
    lock(); d = find_device(object);
    if (admitted(d) && d->enabled) {
        if (d->enabled > 1) d->enabled--;
        else if (!d->backend->enable(d->spec.native_device, 0, d->original_decode)) d->enabled = 0;
        ldrv_w32(d->object, A(PCI_DEV_ENABLE_COUNT), d->enabled);
        retired = retire_lookup(d);
    }
    unlock(); dispose_device(retired);
}
void linuxdrv_pci_set_master(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d;
    lock(); d = find_device(object);
    if (admitted(d) && d->backend->master) (void)d->backend->master(d->spec.native_device, 1);
    unlock();
}
static int begin_bar(struct linuxdrv_pci_dev *d, unsigned mask)
{
    if (!managed(d)) return -19;
    d->operations++;
    while ((d->bar_busy & mask) || d->regions_busy) wait_change(d);
    d->bar_busy |= mask;
    return 0;
}
static void *iomap(struct linuxdrv_pci_dev *object, int bar, unsigned long maxlen,int wc)
{
    struct linuxdrv_pci_dev *d; void *address = NULL; uint64_t size = 0, minimum; int error, mapped = 0;
    if (bar < 0 || bar >= 6) return NULL;
    lock(); d = find_device(object);
    if (!managed(d) || !d->spec.bars[bar].size || !d->backend->unmap ||
        (wc ? (!(d->spec.bars[bar].flags&0x200) || !d->backend->map_wc) : !d->backend->map) ||
        (d->failed && !d->remove_owner)) { unlock(); return NULL; }
    (void)begin_bar(d, 1U << bar);
    if (d->mapped_mask&(1U<<bar)) {
        /* A canonical live BAR mapping cannot change cache mode or publish a
         * conflicting alias. Unmap it before selecting the other mode. */
        address = !!(d->wc_mask&(1U<<bar))==wc ? d->maps[bar] : NULL;
        if(address)d->deferred_unmap&=~(1U<<bar);
        d->bar_busy &= ~(1U << bar); wake(d); unlock(); operation_put(d); return address;
    }
    minimum = maxlen && maxlen < d->spec.bars[bar].size ? maxlen : d->spec.bars[bar].size;
    unlock();
    error = (wc ? d->backend->map_wc : d->backend->map)(d->spec.native_device, (unsigned)bar, &address, &size);
    if (!error) mapped = 1;
    if (!error && (!address || size < minimum)) {
        if (!d->backend->unmap(d->spec.native_device, (unsigned)bar, address)) mapped = 0;
        error = -5;
    }
    lock();
    if (mapped) { d->maps[bar] = address;d->map_sizes[bar]=size; d->mapped_mask |= 1U << bar;if(wc)d->wc_mask|=1U<<bar; }
    if (error && mapped) d->failed = 1;
    d->bar_busy &= ~(1U << bar); wake(d); unlock();
    operation_put(d); return error ? NULL : address;
}
void *linuxdrv_pci_iomap(struct linuxdrv_pci_dev *object,int bar,unsigned long maxlen)
{ return iomap(object,bar,maxlen,0); }
void *linuxdrv_pci_iomap_wc(struct linuxdrv_pci_dev *object,int bar,unsigned long maxlen)
{ return iomap(object,bar,maxlen,1); }
static int unmap_index(struct linuxdrv_pci_dev *object, unsigned i, void *address, int match_address)
{
    struct linuxdrv_pci_dev *d; int error;
    lock(); d = find_device(object);
    if (!managed(d)) { unlock(); return -19; }
    (void)begin_bar(d, 1U << i);
    if (!(d->mapped_mask & (1U << i)) || (match_address==1 && d->maps[i] != address) ||
        (match_address==2 && !(d->deferred_unmap&(1U<<i)))) {
        d->bar_busy &= ~(1U << i); wake(d); unlock(); operation_put(d); return 0;
    }
    if(d->bar_users[i]) {
        d->deferred_unmap|=1U<<i;d->bar_busy&=~(1U<<i);wake(d);
        unlock();operation_put(d);return 0;
    }
    address = d->maps[i];
    unlock();
    error = d->backend->unmap ? d->backend->unmap(d->spec.native_device, i, address) : -38;
    lock(); if (!error) { d->maps[i] = NULL;d->map_sizes[i]=0;d->deferred_unmap&=~(1U<<i); d->mapped_mask &= ~(1U << i);d->wc_mask&=~(1U<<i); }
    else d->failed=1; /* Native cleanup may already have removed its mapping. */
    d->bar_busy &= ~(1U << i); wake(d); unlock();
    operation_put(d); return error;
}
void linuxdrv_pci_iounmap(struct linuxdrv_pci_dev *object, void *address)
{
    struct linuxdrv_pci_dev *d; unsigned i;
    if (!address) return;
    lock(); d = find_device(object);
    if (!managed(d)) { unlock(); return; }
    for (i = 0; i < 6; i++) if ((d->mapped_mask & (1U << i)) && d->maps[i] == address) break;
    if (i == 6) { unlock(); return; }
    d->operations++; unlock();
    (void)unmap_index(object, i, address, 1);
    operation_put(d);
}
int linuxdrv_pci_request_regions(struct linuxdrv_pci_dev *object, const char *name)
{
    struct linuxdrv_pci_dev *d; unsigned i, acquired = 0; int error = 0;
    if (!name) return -22;
    lock(); d = find_device(object);
    if (!managed(d) || d->failed) { unlock(); return -19; }
    if (!d->backend->reserve || !d->backend->release) { unlock(); return -38; }
    d->operations++;
    while (d->regions_busy || d->bar_busy) wait_change(d);
    if (d->region_mask) { unlock(); operation_put(d); return -16; }
    d->regions_busy = 1; unlock();
    for (i = 0; i < 6; i++) if (d->spec.bars[i].size && (d->spec.bars[i].flags & 0x300)) {
        error = d->backend->reserve(d->spec.native_device, i);
        if (error) break;
        acquired |= 1U << i;
    }
    if (error) for (i = 6; i-- > 0;) if (acquired & (1U << i))
        if (!d->backend->release(d->spec.native_device, i)) acquired &= ~(1U << i);
    lock(); d->region_mask = acquired; d->regions_busy = 0; wake(d); unlock();
    operation_put(d); return error;
}
static int release_regions(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d; unsigned i, mask; int result = 0;
    lock(); d = find_device(object);
    if (!managed(d)) { unlock(); return -19; }
    d->operations++;
    while (d->regions_busy || d->bar_busy) wait_change(d);
    d->regions_busy = 1; mask = d->region_mask; unlock();
    for (i = 6; i-- > 0;) if (mask & (1U << i)) {
        int error = d->backend->release ? d->backend->release(d->spec.native_device, i) : -38;
        if (!error) mask &= ~(1U << i); else if (!result) result = error;
    }
    lock(); d->region_mask = mask; d->regions_busy = 0; wake(d); unlock();
    operation_put(d); return result;
}
void linuxdrv_pci_release_regions(struct linuxdrv_pci_dev *d) { (void)release_regions(d); }
static struct linuxdrv_pci_dev *lookup(uint32_t domain, unsigned bus, unsigned devfn)
{
    struct linuxdrv_pci_dev_spec s;
    struct linuxdrv_pci_dev *candidate = NULL, *d;
    struct pci_bus *unused = NULL;
    const struct linuxdrv_pci_backend *b;
    void *object = NULL; int error, held;
    if (bus > 255 || devfn > 255) return NULL;
    lock(); b = backend;
    if (!b || !b->lookup || !b->put) { unlock(); return NULL; }
    d = find_bdf(domain, bus, devfn);
    if (admitted(d)) {
        if (d->references != UINT32_MAX) { d->references++; object = d->object; }
        unlock(); return object;
    }
    if (d) { unlock(); return NULL; }
    transactions++; unlock();
    memset(&s, 0, sizeof(s));
    error = b->lookup(domain, (uint8_t)bus, (uint8_t)(devfn >> 3), (uint8_t)(devfn & 7), &s);
    held = error == 0;
    if (!error && (!s.native_device || s.domain != domain || s.bus != bus ||
        s.slot != (devfn >> 3) || s.function != (devfn & 7))) error = -5;
    if (!error) candidate = allocate_device(&s);
    if (!error && !candidate) error = -12;
    if (!error) {
        candidate->backend = b; candidate->native_hold = 1; candidate->references = 1;
        lock(); d = find_bdf(domain, bus, devfn);
        if (!d) {
            d = candidate; candidate = NULL; unused = commit_device(d); object = d->object;
        } else if (admitted(d) && d->references != UINT32_MAX) { d->references++; object = d->object; }
        unlock();
    }
    /* A successful backend lookup owns exactly one native hold even if object
     * allocation or canonical insertion fails. A mismatching result also puts. */
    if (held && s.native_device && (candidate || error)) b->put(s.native_device);
    discard_device(candidate); free_bus(unused);
    lock(); transactions--; unlock(); return object;
}
struct linuxdrv_pci_dev *linuxdrv_pci_get_domain_bus_and_slot(int domain, unsigned bus, unsigned devfn)
{ return domain < 0 ? NULL : lookup((uint32_t)domain, bus, devfn); }
struct linuxdrv_pci_dev *linuxdrv_pci_get_slot(void *object, unsigned devfn)
{
    struct pci_bus *b; uint32_t domain = 0; unsigned number = 0; int found = 0;
    lock();
    for (b = buses; b; b = b->next) if (b->object == object) { domain = b->domain; number = b->number; found = 1; break; }
    /* Only numeric identity is used after unlock; the caller owns its pci_dev. */
    unlock(); return found ? lookup(domain, number, devfn) : NULL;
}
struct linuxdrv_pci_dev *linuxdrv_pci_dev_get(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d; void *result = NULL;
    if (!object) return NULL;
    lock(); d = find_device(object);
    if (admitted(d) && d->references != UINT32_MAX) { d->references++; result = d->object; }
    unlock(); return result;
}
void linuxdrv_pci_dev_put(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d, *retired = NULL;
    if (!object) return;
    lock(); d = find_device(object);
    if (d && d->references) { d->references--; wake(d); retired = retire_lookup(d); }
    unlock(); dispose_reference(retired);
}
static void *device_get(const void *image)
{
    struct linuxdrv_pci_dev *d;void *result=NULL;
    lock();d=find_device(image);
    if(admitted(d) && !d->failed && (const uint8_t *)d->object+A(PCI_DEV_DEVICE)==image && d->references!=UINT32_MAX) {
        d->references++;result=(uint8_t *)d->object+A(PCI_DEV_DEVICE);
    }
    unlock();return result;
}
static int device_put(const void *image)
{
    struct linuxdrv_pci_dev *d,*retired=NULL;int error=-2;
    lock();d=find_device(image);
    if(d && (const uint8_t *)d->object+A(PCI_DEV_DEVICE)==image && d->references) {
        d->references--;wake(d);retired=retire_lookup(d);error=0;
    }
    unlock();dispose_reference(retired);return error;
}
struct pci_dependency { const struct linuxdrv_pci_backend *backend;void *handle; };
static int device_link_add(const void *consumer,const void *supplier,unsigned flags,void **out)
{
    struct linuxdrv_pci_dev *c,*s;struct pci_dependency *link;int error=0;
    if(!out)return -22;*out=NULL;
    link=ldrv_zalloc(sizeof(*link));if(!link)return -12;
    lock();c=find_device(consumer);s=find_device(supplier);
    if(!c || !s || c==s || (const uint8_t *)c->object+A(PCI_DEV_DEVICE)!=consumer ||
        (const uint8_t *)s->object+A(PCI_DEV_DEVICE)!=supplier || !c->driver ||
        c->failed || s->failed || c->remove_owner || s->remove_owner || c->driver->closing ||
        (s->driver && s->driver->closing) || power_session.owner)error=-16;
    else if(!c->backend->dependency_add || !c->backend->dependency_del || c->backend!=s->backend)error=-95;
    else if(c->operations==UINT32_MAX || s->operations==UINT32_MAX)error=-16;
    if(error) { unlock();ldrv_free(link);return error; }
    link->backend=c->backend;c->operations++;s->operations++;transactions++;unlock();
    error=link->backend->dependency_add(c->spec.native_device,s->spec.native_device,(flags&1U) ? 0U : 1U,&link->handle);
    lock();c->operations--;s->operations--;transactions--;wake(c);wake(s);unlock();
    if(error) { REQUIRE(!link->handle);ldrv_free(link);return error; }
    REQUIRE(link->handle);*out=link;return 0;
}
static int device_link_del(void *cookie)
{
    struct pci_dependency *link=cookie;
    if(!link)return -22;
    lock();if(power_session.owner) { unlock();return -16; }transactions++;unlock();
    link->backend->dependency_del(link->handle);
    lock();transactions--;unlock();ldrv_free(link);return 0;
}
static const struct linuxdrv_device_external_ops device_ops={2,sizeof(device_ops),device_get,device_put,device_link_add,device_link_del};
const struct linuxdrv_device_external_ops *linuxdrv_pci_device_ops(void)
{ return &device_ops; }
static void set_irq_type(struct linuxdrv_pci_dev *d,unsigned type)
{
    uint8_t *b=(uint8_t *)d->object+A(PCI_DEV_MSI_FLAGS);
    *b=(*b&~(A(PCI_DEV_MSI_ENABLED)|A(PCI_DEV_MSIX_ENABLED)))|
        (type==2 ? A(PCI_DEV_MSI_ENABLED) : type==4 ? A(PCI_DEV_MSIX_ENABLED) : 0);
    d->irq_type=type;
}
int linuxdrv_pci_irq_vector(struct linuxdrv_pci_dev *object,unsigned vector)
{
    struct linuxdrv_pci_dev *d;int number;
    lock();d=find_device(object);
    /* Native teardown drains callbacks before removing this registry entry.
     * IRQ readers remain valid while another thread executes remove. */
    number=!d || (d->failed && !d->irq_type) ? -19 :
        !d->vector_count ? (vector ? -22 : d->spec.irq>INT32_MAX ? -34 : (int)d->spec.irq) :
        vector>=d->vector_count ? -22 : d->irq_numbers[vector];
    unlock();return number;
}
int linuxdrv_pci_alloc_irq_vectors(struct linuxdrv_pci_dev *object, unsigned min, unsigned max, unsigned flags)
{
    struct linuxdrv_pci_dev *d;int result,rollback=0,*numbers;unsigned count=0,i,type,selected_type=0;
    if (!min || max < min || max > 2048 || !(flags & 7U) || (flags & ~15U)) return -22;
    lock(); d = find_device(object);
    if (!managed(d) || d->failed) { unlock(); return -19; }
    if (d->vector_count || d->irq_busy) { unlock(); return -22; }
    if (!d->backend->irq_alloc || !d->backend->irq_free || !d->backend->irq_vector) { unlock(); return -38; }
    d->irq_busy = 1; d->operations++; unlock();
    numbers=ldrv_zalloc(max*sizeof(*numbers));
    if(!numbers)result=-12;
    else {
        for(i=0;i<max;i++)numbers[i]=-19;
        result=d->backend->irq_alloc(d->spec.native_device,min,max,flags);
        if(result>=0) {
            if((unsigned)result<min)result=-28;
            else if((unsigned)result>max)result=-5;
            else {
                count=(unsigned)result;
                for(i=0;i<count;i++) {
                    type=0;numbers[i]=d->backend->irq_vector(d->spec.native_device,i,&type);
                    if(numbers[i]<0) { result=numbers[i];break; }
                    if((type!=1 && type!=2 && type!=4) || !(flags&type) ||
                        (type==1 && count!=1) || (i && type!=selected_type)) { result=-5;break; }
                    selected_type=type;
                }
            }
            if(result<0) {
                rollback=d->backend->irq_free(d->spec.native_device);
                /* Retain failed rollback as a device-owned resource, so
                 * remove/unload must retry rather than discard live state. */
                if(rollback && !count)count=1;
            }
        }
    }
    lock();
    if(result>=0 || rollback) {
        d->vector_count=count;d->irq_numbers=numbers;numbers=NULL;
        if(result>=0) {
            if(selected_type==1)d->spec.irq=(unsigned)d->irq_numbers[0];
            /* Linux MSI overrides dev->irq; MSI-X keeps the legacy identity. */
            if(selected_type!=4)ldrv_w32(d->object,A(PCI_DEV_IRQ),(unsigned)d->irq_numbers[0]);
            set_irq_type(d,selected_type);
        }
        if(rollback)d->failed=1;
    }
    d->irq_busy=0;wake(d);unlock();ldrv_free(numbers);
    operation_put(d);return result;
}
static int free_irq_vectors(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d; int error = 0,*numbers=NULL;
    lock(); d = find_device(object);
    if (!managed(d)) { unlock(); return -19; }
    d->operations++;
    while (d->irq_busy) wait_change(d);
    d->irq_busy = 1; unlock();
    if (d->vector_count) error = d->backend->irq_free ? d->backend->irq_free(d->spec.native_device) : -38;
    lock(); if (!error) { d->vector_count=0;numbers=d->irq_numbers;d->irq_numbers=NULL;set_irq_type(d,0);ldrv_w32(d->object,A(PCI_DEV_IRQ),d->spec.irq); }
    d->irq_busy=0;wake(d);unlock();ldrv_free(numbers);
    operation_put(d); return error;
}
void linuxdrv_pci_free_irq_vectors(struct linuxdrv_pci_dev *d) { (void)free_irq_vectors(d); }
static int pci_config_read(void *object, unsigned off, uint32_t *value)
{
    struct linuxdrv_pci_dev *d; int error;
    if (!value || off > 4092 || off % 4) return -22;
    *value = UINT32_MAX;
    lock(); d = find_device(object);
    error = !admitted(d) ? -19 : d->backend->config_read ? d->backend->config_read(d->spec.native_device, off, 4, value) : -38;
    unlock(); return error;
}
static int pci_config_write(void *object, unsigned off, uint32_t value)
{
    struct linuxdrv_pci_dev *d; int error;
    if (off > 4092 || off % 4) return -22;
    lock(); d = find_device(object);
    error = !admitted(d) ? -19 : d->backend->config_write ? d->backend->config_write(d->spec.native_device, off, 4, value) : -38;
    unlock(); return error;
}
static int pci_request_irq(void *object, unsigned vector, void *handler, void *thread, void *cookie, const char *name, ...)
{
    struct linuxdrv_pci_dev *d; int error;
    (void)name;
    lock(); d = find_device(object);
    if (!managed(d) || d->failed || vector >= d->vector_count || (!handler && !thread)) { unlock(); return -22; }
    if (!d->backend->irq_setup || !d->backend->irq_teardown) { unlock(); return -38; }
    d->operations++;
    while (d->irq_busy) wait_change(d);
    if (vector >= d->vector_count) { unlock(); operation_put(d); return -22; }
    d->irq_busy = 1; unlock();
    error = d->backend->irq_setup(d->spec.native_device, vector, handler, thread, cookie);
    lock(); d->irq_busy = 0; wake(d); unlock(); operation_put(d); return error;
}
static void pci_free_irq(void *object, unsigned vector, void *cookie)
{
    struct linuxdrv_pci_dev *d;int error;
    lock(); d = find_device(object);
    if (!managed(d) || vector >= d->vector_count) { unlock(); return; }
    d->operations++;
    while (d->irq_busy) wait_change(d);
    if (vector >= d->vector_count) { unlock(); operation_put(d); return; }
    d->irq_busy = 1; unlock();
    error=d->backend->irq_teardown ? d->backend->irq_teardown(d->spec.native_device,vector,cookie) : -38;
    /* Linux free_irq cannot return failure. Returning with a live handler
     * would let foreign remove free its callback cookie underneath it. */
    if(error) {
#ifdef _KERNEL
        panic("linuxdrv: pci_free_irq teardown failed: %d",error);
#else
        abort();
#endif
    }
    lock(); d->irq_busy = 0; wake(d); unlock(); operation_put(d);
}
int linuxdrv_pci_prepare_remove_device(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d;int error=0;
    lock();if(power_session.owner) { unlock();return -16; } d = find_device(object);
    if (!managed(d) || (d->probe_owner && d->probe_owner != thread_token())) { unlock(); return -19; }
    if (d->remove_owner && d->remove_owner != thread_token()) { unlock(); return -16; }
    if(d->user_maps) { unlock();return -16; }
    d->remove_owner = thread_token();
    while (d->operations) wait_change(d);
    unlock();
    if(d->backend->dependency_unbind)error=d->backend->dependency_unbind(d->spec.native_device);
    if(!error)error=prepare_clients(d);
    lock();
    if(error) { d->remove_owner=0;wake(d);unlock();return error; }
    unlock();return 0;
}
int linuxdrv_pci_remove_device(struct linuxdrv_pci_dev *object)
{
    struct linuxdrv_pci_dev *d;unsigned i;int error;
    error=linuxdrv_pci_prepare_remove_device(object);if(error)return error;
    lock();d=find_device(object);REQUIRE(managed(d) && d->remove_owner==thread_token());
    if (d->probed) {
        void *remove = d->driver->remove;
        d->probed = 0;
        unlock(); if (remove) (void)linuxdrv_call1(remove, (uintptr_t)d->object); lock();
    }
    unlock();error=linuxdrv_device_links_purge((uint8_t *)d->object+A(PCI_DEV_DEVICE));lock();
    if (!error && d->references) error = -16;
    unlock();
    if (!error) error = free_irq_vectors(object);
    for (i = 0; !error && i < 6; i++) error = unmap_index(object, i, NULL, 0);
    if (!error) error = release_regions(object);
    if (!error) {
        lock();
        if (d->backend->master) error = d->backend->master(d->spec.native_device, 0);
        if (!error && d->enabled) error = d->backend->enable(d->spec.native_device, 0, d->original_decode);
        if (!error) { d->enabled = 0; unlink_device(d); }
        unlock();
    }
    if (error) {
        lock(); d->remove_owner = 0; d->failed = 1; wake(d); unlock(); return error;
    }
    dispose_device(d); return 0;
}
void linuxdrv_pci_unregister_driver(struct linuxdrv_pci_driver *d) { (void)unregister_driver(d); }
int linuxdrv_pci_reset_runtime(void) { return linuxdrv_pci_set_backend(NULL); }
unsigned linuxdrv_pci_device_count(void)
{ struct linuxdrv_pci_dev *d; unsigned n = 0; lock(); for (d = devices; d; d = d->next) n++; unlock(); return n; }
unsigned linuxdrv_pci_driver_count(void)
{ unsigned i, n = 0; lock(); for (i = 0; i < MAX_DRIVERS; i++) if (drivers[i].object) n++; unlock(); return n; }
unsigned linuxdrv_pci_failed_probe_count(void)
{ struct linuxdrv_pci_dev *d; unsigned n = 0; lock(); for (d = devices; d; d = d->next) if (d->probe_failed) n++; unlock(); return n; }
static int register_driver(void *drv, void *owner, const char *name)
{ (void)owner; (void)name; return linuxdrv_pci_register_driver(drv); }
static int registration_owned(struct pci_registration *r,const struct linuxdrv_loaded_module *m)
{
    unsigned i;
    if(in_range((uintptr_t)r->object,(uintptr_t)m->arena_base,m->arena_size) ||
        in_range((uintptr_t)r->probe,(uintptr_t)m->exec_base,m->exec_size) ||
        in_range((uintptr_t)r->remove,(uintptr_t)m->exec_base,m->exec_size))return 1;
    for(i=0;i<4;i++)if(in_range((uintptr_t)r->pm[i],(uintptr_t)m->exec_base,m->exec_size))return 1;
    return 0;
}
static int prepare_unload(const struct linuxdrv_loaded_module *m)
{
    unsigned i; int error;
    error = close_registration_admission(m);
    if (error) return error;
    for (;;) {
        void *object = NULL;
        uint64_t sequence = 0;
        lock();
        for (i = 0; i < MAX_DRIVERS; i++) if (drivers[i].object && registration_owned(&drivers[i],m) &&
             drivers[i].sequence > sequence) { object = drivers[i].object; sequence = drivers[i].sequence; }
        unlock();
        if (!object) return 0;
        error = unregister_driver(object);
        if (error) return error;
    }
}
#define PCI_FN(n,f) {#n,(uintptr_t)(const void *)&f,LDRV_ABI_CRC_##n,1,0,0, LINUXDRV_EM_X86_64 }
#define PCI_GPL_FN(n,f) {#n,(uintptr_t)(const void *)&f,LDRV_ABI_CRC_##n,1,1,0, LINUXDRV_EM_X86_64 }
static const struct linuxdrv_symbol symbols[] = {
    PCI_FN(__pci_register_driver,register_driver),
    PCI_FN(pci_unregister_driver,linuxdrv_pci_unregister_driver),
    PCI_FN(pci_enable_device,linuxdrv_pci_enable_device),
    PCI_FN(pci_enable_device_mem,linuxdrv_pci_enable_device_mem),
    PCI_FN(pci_disable_device,linuxdrv_pci_disable_device),
    PCI_FN(pci_set_master,linuxdrv_pci_set_master),
    PCI_FN(pci_iomap,linuxdrv_pci_iomap),
    PCI_GPL_FN(pci_iomap_wc,linuxdrv_pci_iomap_wc),
    PCI_FN(pci_iounmap,linuxdrv_pci_iounmap),
    PCI_FN(pci_request_regions,linuxdrv_pci_request_regions),
    PCI_FN(pci_release_regions,linuxdrv_pci_release_regions),
    PCI_FN(pci_get_slot,linuxdrv_pci_get_slot),
    PCI_FN(pci_get_domain_bus_and_slot,linuxdrv_pci_get_domain_bus_and_slot),
    PCI_FN(pci_dev_get,linuxdrv_pci_dev_get),
    PCI_FN(pci_dev_put,linuxdrv_pci_dev_put),
    PCI_FN(pci_alloc_irq_vectors,linuxdrv_pci_alloc_irq_vectors),
    PCI_FN(pci_free_irq_vectors,linuxdrv_pci_free_irq_vectors),
    PCI_FN(pci_irq_vector,linuxdrv_pci_irq_vector),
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
