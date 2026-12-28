/*- SPDX-License-Identifier: BSD-2-Clause
 * Native newbus/resource/MSI backend for the binary PCI provider.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/eventhandler.h>
#include <sys/power.h>
#include <sys/device_dependency.h>
#include <sys/irq_barrier.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/lock.h>
#include <sys/sx.h>
#include <dev/pci/pcivar.h>
#include <dev/pci/pcireg.h>
#include <machine/resource.h>
#include <machine/bus.h>
#include <vm/vm.h>
#include <vm/pmap.h>
#include <vm/vm_page.h>
#include <vm/vm_phys.h>
#include <machine/cpufunc.h>
#include "../include/linuxdrv_pci.h"
#include "bus_if.h"
#include "device_if.h"

#define NATIVE_MAX_IRQS 32
struct binary_irq {
    struct resource *resource;
    void *interrupt_cookie, *driver_cookie;
    struct linuxdrv_irq_callback *callbacks;
    int rid, threaded,control_ready;
    struct sx control_lock;
    device_t device;
    unsigned vector,disable_depth;
    int mask_register;
};
struct binary_pci_softc {
    device_t dev;
    struct linuxdrv_pci_dev *linux_dev;
    struct {
        struct resource *resource;
        struct resource_map mapping;
        int type, reserved, mapped, map_live;
    } bars[6];
    struct binary_irq irqs[NATIVE_MAX_IRQS];
    int vector_count, msi;
};
static void fill_spec(device_t dev, struct linuxdrv_pci_dev_spec *s)
{
    int i;
    memset(s,0,sizeof(*s));
    s->domain=pci_get_domain(dev); s->bus=pci_get_bus(dev);
    s->slot=pci_get_slot(dev); s->function=pci_get_function(dev);
    s->vendor=pci_get_vendor(dev); s->device=pci_get_device(dev);
    s->subvendor=pci_get_subvendor(dev); s->subdevice=pci_get_subdevice(dev);
    s->class_code=(pci_get_class(dev)<<16)|(pci_get_subclass(dev)<<8)|pci_get_progif(dev);
    s->revision=pci_get_revid(dev);
    s->irq=pci_get_irq(dev)==PCI_INVALID_IRQ ? 0 : pci_get_irq(dev);
    s->already_owned=device_is_attached(dev);
    s->native_device=dev;
    for(i=0;i<6;i++) {
        rman_res_t base,size;
        int rid=PCIR_BAR(i);
        if(bus_get_resource(dev,SYS_RES_MEMORY,rid,&base,&size)==0) {
            uint32_t descriptor=pci_read_config(dev,rid,4);
            s->bars[i].address=base; s->bars[i].size=size; s->bars[i].flags=0x200;
            if(descriptor&PCIM_BAR_MEM_PREFETCH)s->bars[i].flags|=0x2000;
            if((descriptor&PCIM_BAR_MEM_TYPE)==PCIM_BAR_MEM_64)s->bars[i].flags|=0x100000;
        } else if(bus_get_resource(dev,SYS_RES_IOPORT,rid,&base,&size)==0) {
            s->bars[i].address=base; s->bars[i].size=size; s->bars[i].flags=0x100;
        }
    }
}
static int binary_probe(device_t dev)
{
    struct linuxdrv_pci_dev_spec s;
    fill_spec(dev,&s);
    if(!linuxdrv_pci_driver_matches(&s)) return ENXIO;
    device_set_desc(dev,"Linux binary PCI driver");
    return BUS_PROBE_LOW_PRIORITY;
}
static int binary_attach(device_t dev)
{
    struct binary_pci_softc *sc=device_get_softc(dev);
    struct linuxdrv_pci_dev_spec s;
    int error;
    sc->dev=dev;
    fill_spec(dev,&s);
    error=linuxdrv_pci_probe_device(&s,&sc->linux_dev);
    if(error && sc->linux_dev) {
        /* Keep the softc and interrupt arguments mapped until cleanup can
         * finish. The failed foreign probe is explicitly not a usable device. */
        device_set_desc(dev,"Linux binary PCI driver (failed probe; cleanup pending)");
        device_printf(dev,"foreign probe failed (%d); retaining binding for cleanup\n",error);
        return 0;
    }
    if(error)device_printf(dev,"foreign probe failed (%d)\n",error);
    return error<0 ? -error : error;
}
static int binary_detach(device_t dev)
{
    struct binary_pci_softc *sc=device_get_softc(dev);
    int error;
    error=bus_generic_detach(dev);
    if(error) return error;
    error=linuxdrv_pci_remove_device(sc->linux_dev);
    if(!error) sc->linux_dev=NULL;
    return error<0 ? -error : error;
}
static int native_pm_error;
static eventhandler_tag suspend_tag,complete_tag;
static void native_pm_prepare(void *argument,enum power_stype stype)
{
    (void)argument;
    if(stype!=POWER_STYPE_STANDBY && stype!=POWER_STYPE_FW_SUSPEND && stype!=POWER_STYPE_SUSPEND_TO_IDLE)
        __atomic_store_n(&native_pm_error,-95,__ATOMIC_RELEASE);
    else __atomic_store_n(&native_pm_error,linuxdrv_pci_pm_prepare_all(),__ATOMIC_RELEASE);
    if(__atomic_load_n(&native_pm_error,__ATOMIC_ACQUIRE))printf("linuxdrv_pci: prepare failed: %d\n",__atomic_load_n(&native_pm_error,__ATOMIC_ACQUIRE));
}
static void native_pm_complete(void *argument,enum power_stype stype)
{
    int error;(void)argument;(void)stype;
    error=linuxdrv_pci_pm_complete_all();
    if(error)printf("linuxdrv_pci: power completion failed: %d\n",error);
    __atomic_store_n(&native_pm_error,0,__ATOMIC_RELEASE);
}
static int binary_suspend(device_t dev)
{
    struct binary_pci_softc *sc=device_get_softc(dev);int error;
    error=__atomic_load_n(&native_pm_error,__ATOMIC_ACQUIRE);if(error)return -error;
    /* Require the earlier all-device prepare event, including aborted cycles. */
    if(!linuxdrv_pci_pm_active())return EOPNOTSUPP;
    error=bus_generic_suspend(dev);if(error)return error;
    error=linuxdrv_pci_pm_suspend(sc->linux_dev);
    if(error)(void)bus_generic_resume(dev);
    return error<0 ? -error : error;
}
static int binary_resume(device_t dev)
{
    struct binary_pci_softc *sc=device_get_softc(dev);int error;
    error=linuxdrv_pci_pm_resume(sc->linux_dev);
    if(error) { device_printf(dev,"Linux resume failed: %d\n",error);return error<0 ? -error : error; }
    return bus_generic_resume(dev);
}
static int native_rescan(void)
{
    device_t *buses=NULL;
    int n=0,i;
    devclass_t dc=devclass_find("pci");
    if(!dc) return -19;
    if(devclass_get_devices(dc,&buses,&n)) return -12;
    bus_topo_lock();
    for(i=0;i<n;i++) {
        device_t *children=NULL;
        int count=0,j;
        if(device_get_children(buses[i],&children,&count)) continue;
        for(j=0;j<count;j++) {
            struct linuxdrv_pci_dev_spec s;
            if(device_is_attached(children[j])) continue;
            fill_spec(children[j],&s);
            if(linuxdrv_pci_driver_matches(&s)) (void)device_probe_and_attach(children[j]);
        }
        free(children,M_TEMP);
    }
    bus_topo_unlock();
    free(buses,M_TEMP);
    return 0;
}
static int native_enable(void *p,int on,uint16_t original)
{
    device_t dev=p;
    uint16_t command=pci_read_config(dev,PCIR_COMMAND,2);
    if(on==2) command|=PCIM_CMD_MEMEN;
    else if(on) command|=PCIM_CMD_MEMEN|PCIM_CMD_PORTEN;
    else command=(command & ~(PCIM_CMD_MEMEN|PCIM_CMD_PORTEN)) |
        (original & (PCIM_CMD_MEMEN|PCIM_CMD_PORTEN));
    pci_write_config(dev,PCIR_COMMAND,command,2);
    return 0;
}
static int native_master(void *p,int on)
{
    if(on) pci_enable_busmaster(p); else pci_disable_busmaster(p);
    return 0;
}
static int native_read(void *p,unsigned offset,unsigned width,uint32_t *out)
{ *out=pci_read_config(p,offset,width); return 0; }
static int native_write(void *p,unsigned offset,unsigned width,uint32_t value)
{ pci_write_config(p,offset,value,width); return 0; }
static int native_map_mode(void *p,unsigned bar,void **address,uint64_t *size,int wc)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    struct resource_map_request request;
    rman_res_t base,length;
    int error,rollback,rid=PCIR_BAR(bar);
    if(sc->bars[bar].mapped) return -16;
    /* WC must not change another resource's partial physical page. The
     * selected profile maps exclusively owned, complete memory BAR pages. */
    if(wc && (bus_get_resource(p,SYS_RES_MEMORY,rid,&base,&length) ||
        (base&PAGE_MASK) || !length || (length&PAGE_MASK) ||
        !pmap_is_valid_memattr(kernel_pmap,VM_MEMATTR_WRITE_COMBINING)))return -95;
    if(sc->bars[bar].resource) {
        if(sc->bars[bar].type!=SYS_RES_MEMORY) return -38;
        error=(rman_get_flags(sc->bars[bar].resource)&RF_ACTIVE) ? 0 :
            bus_activate_resource(p,SYS_RES_MEMORY,rid,sc->bars[bar].resource);
        if(error) return -error;
    } else {
        sc->bars[bar].resource=bus_alloc_resource_any(p,SYS_RES_MEMORY,&rid,RF_ACTIVE|RF_UNMAPPED);
        if(!sc->bars[bar].resource) return -12;
        sc->bars[bar].type=SYS_RES_MEMORY;
    }
    resource_init_map_request(&request);
    request.memattr=wc ? VM_MEMATTR_WRITE_COMBINING : VM_MEMATTR_UNCACHEABLE;
    error=bus_map_resource(p,sc->bars[bar].resource,&request,&sc->bars[bar].mapping);
    if(error) {
        /* Leave ownership recorded if rollback itself refuses. Removal can
         * retry release; never forget an active native resource. */
        if(sc->bars[bar].reserved)rollback=bus_deactivate_resource(p,sc->bars[bar].resource);
        else {
            rollback=bus_release_resource(p,sc->bars[bar].resource);
            if(!rollback)memset(&sc->bars[bar],0,sizeof(sc->bars[bar]));
        }
        if(rollback) {
            /* Adopt an invalid mapping so the common layer's existing
             * short/null-map rollback path retains and retries this resource. */
            sc->bars[bar].mapped=1;*address=NULL;*size=0;return 0;
        }
        return -error;
    }
    sc->bars[bar].mapped=sc->bars[bar].map_live=1;
    *address=sc->bars[bar].mapping.r_vaddr;
    *size=sc->bars[bar].mapping.r_size;
    return 0;
}
static int native_map(void *p,unsigned bar,void **address,uint64_t *size)
{ return native_map_mode(p,bar,address,size,0); }
static int native_map_wc(void *p,unsigned bar,void **address,uint64_t *size)
{ return native_map_mode(p,bar,address,size,1); }
static int native_unmap(void *p,unsigned bar,void *address)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    int error;
    (void)address;
    if(sc->bars[bar].resource && sc->bars[bar].mapped) {
        if(sc->bars[bar].map_live) {
            error=bus_unmap_resource(p,sc->bars[bar].resource,&sc->bars[bar].mapping);
            if(error)return -error;
            sc->bars[bar].map_live=0;
        }
        if(sc->bars[bar].reserved) {
            error=bus_deactivate_resource(p,sc->bars[bar].type,PCIR_BAR(bar),sc->bars[bar].resource);
            if(error) return -error;
            sc->bars[bar].mapped=0;
        } else {
            error=bus_release_resource(p,sc->bars[bar].type,PCIR_BAR(bar),sc->bars[bar].resource);
            if(error) return -error;
            memset(&sc->bars[bar],0,sizeof(sc->bars[bar]));
        }
    }
    return 0;
}
static int native_reserve(void *p,unsigned bar)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    rman_res_t base,size;
    int rid=PCIR_BAR(bar),type;
    if(sc->bars[bar].reserved) return -16;
    if(!sc->bars[bar].resource) {
        if(!bus_get_resource(p,SYS_RES_MEMORY,rid,&base,&size)) type=SYS_RES_MEMORY;
        else if(!bus_get_resource(p,SYS_RES_IOPORT,rid,&base,&size)) type=SYS_RES_IOPORT;
        else return -19;
        sc->bars[bar].resource=bus_alloc_resource_any(p,type,&rid,RF_UNMAPPED);
        if(!sc->bars[bar].resource) return -16;
        sc->bars[bar].type=type;
    }
    sc->bars[bar].reserved=1;
    return 0;
}
static int native_release(void *p,unsigned bar)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    int error;
    if(!sc->bars[bar].reserved) return 0;
    if(sc->bars[bar].mapped) { sc->bars[bar].reserved=0; return 0; }
    error=bus_release_resource(p,sc->bars[bar].type,PCIR_BAR(bar),sc->bars[bar].resource);
    if(error) return -error;
    memset(&sc->bars[bar],0,sizeof(sc->bars[bar]));
    return 0;
}
static int native_irq_alloc(void *p,unsigned min,unsigned max,unsigned flags)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    int count=(max>NATIVE_MAX_IRQS)?NATIVE_MAX_IRQS:(int)max,error=ENXIO;
    if(min>NATIVE_MAX_IRQS) return -28;
    if(flags&4) { error=pci_alloc_msix(p,&count); if(!error) sc->msi=2; }
    if(error && flags&2) { count=(int)max; if(count>NATIVE_MAX_IRQS) count=NATIVE_MAX_IRQS; error=pci_alloc_msi(p,&count); if(!error) sc->msi=1; }
    if(error && (flags&1) && min==1) {
        struct binary_irq *q=&sc->irqs[0];
        q->rid=0;
        q->resource=bus_alloc_resource_any(p,SYS_RES_IRQ,&q->rid,RF_ACTIVE|RF_SHAREABLE);
        if(q->resource) { count=1;error=0;sc->msi=0; }
    }
    if(error) return -error;
    /* Publish even an undersized native allocation to the common transaction.
     * Its rollback retains ownership if release fails, for a safe retry. */
    sc->vector_count=count;
    return count;
}
static int native_irq_vector(void *p,unsigned vector,unsigned *type)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    rman_res_t number,count;int error;
    if(!type || vector>=(unsigned)sc->vector_count)return -22;
    *type=sc->msi==2 ? 4 : sc->msi ? 2 : 1;
    error=bus_get_resource(p,SYS_RES_IRQ,sc->msi ? vector+1 : 0,&number,&count);
    if(error)return -error;
    if(count!=1 || number>INT_MAX)return -34;
    return (int)number;
}
static int irq_filter(void *arg)
{
    struct binary_irq *q=arg;
    register_t flags=intr_disable();
    unsigned result=linuxdrv_irq_callback_primary(q->callbacks,rman_get_start(q->resource));
    intr_restore(flags);
    if(result==0) return FILTER_STRAY;
    if(result==2 && q->threaded) return FILTER_SCHEDULE_THREAD;
    return FILTER_HANDLED;
}
static void irq_thread(void *arg)
{
    struct binary_irq *q=arg;
    (void)linuxdrv_irq_callback_thread(q->callbacks,rman_get_start(q->resource));
}
static int native_irq_barrier(void *arg)
{
    struct binary_irq *q=arg;int error=0;
    sx_xlock(&q->control_lock);
    if(q->interrupt_cookie)error=linuxdrv_irq_native_barrier(q->interrupt_cookie);
    sx_xunlock(&q->control_lock);return error;
}
/* Giant serializes the MSI capability RMW across vectors. The native MSI
 * source hook only acknowledges messages; devices without per-vector mask
 * bits use the Core gate and replay on the original hardware ithread. */
static void native_irq_mask(struct binary_irq *q,int masked)
{
    uint32_t bits,bit;
    mtx_assert(&Giant,MA_OWNED);
    if(!q->mask_register)return;
    bit=1U<<q->vector;
    bits=pci_read_config(q->device,q->mask_register,4);
    pci_write_config(q->device,q->mask_register,masked ? bits|bit : bits&~bit,4);
    (void)pci_read_config(q->device,q->mask_register,4);
}
static int native_irq_control(void *arg,int command)
{
    struct binary_irq *q=arg;
    int error=0,pending;
    mtx_lock(&Giant);sx_xlock(&q->control_lock);
    /* Teardown has already drained the source; the Core cookie borrow keeps
     * q and its lock alive until this operation returns. */
    if(!q->interrupt_cookie)goto out;
    if(command==LINUXDRV_IRQ_DISABLE) {
        if(q->disable_depth==UINT_MAX) { error=-75;goto out; }
        if(q->disable_depth++==0) {
            (void)linuxdrv_irq_callback_set_mask(q->callbacks,1);
            native_irq_mask(q,1);
        }
        error=linuxdrv_irq_native_barrier(q->interrupt_cookie);
    } else if(command==LINUXDRV_IRQ_ENABLE) {
        if(!q->disable_depth) { error=-22;goto out; }
        if(--q->disable_depth==0) {
            pending=linuxdrv_irq_callback_set_mask(q->callbacks,0);
            native_irq_mask(q,0);
            if(pending)error=linuxdrv_irq_native_replay(q->interrupt_cookie);
        }
    } else error=-22;
out:
    sx_xunlock(&q->control_lock);mtx_unlock(&Giant);return error;
}
static int native_irq_setup(void *p,unsigned vector,void *handler,void *thread,void *cookie)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    struct binary_irq *q=&sc->irqs[vector];
    int error;
    if(q->interrupt_cookie || q->callbacks) return -16;
    /* FreeBSD permits sleeping ithreads only on exclusive sources. */
    if(thread && !sc->msi)return -95;
    error=linuxdrv_irq_callback_create(handler,thread,cookie,&q->callbacks);
    if(error) return error;
    q->rid=sc->msi ? vector+1 : 0;
    if(!q->resource)q->resource=bus_alloc_resource_any(p,SYS_RES_IRQ,&q->rid,RF_ACTIVE | (sc->msi?0:RF_SHAREABLE));
    if(!q->resource) {
        linuxdrv_irq_callback_destroy(q->callbacks); memset(q,0,sizeof(*q)); return -12;
    }
    q->driver_cookie=cookie; q->threaded=thread!=NULL;
    q->device=p;q->vector=vector;
    if(sc->msi==1 && !handler && thread) {
        int cap;
        if(pci_find_cap(p,PCIY_MSI,&cap)==0) {
            unsigned control=pci_read_config(p,cap+PCIR_MSI_CTRL,2);
            if(control&PCIM_MSICTRL_VECTOR)
                q->mask_register=cap+PCIR_MSI_MASK-((control&PCIM_MSICTRL_64BIT)?0:4);
        }
    }
    sx_init(&q->control_lock,"linuxdrv irq control");q->control_ready=1;
    error=bus_setup_intr(p,q->resource,INTR_TYPE_MISC|INTR_MPSAFE|
        (sc->msi ? INTR_EXCL : 0)|(thread ? INTR_SLEEPABLE : 0),
        handler ? irq_filter : NULL,thread ? irq_thread : NULL,q,&q->interrupt_cookie);
    if(!error) {
        int bound=linuxdrv_irq_callback_bind_control(q->callbacks,rman_get_start(q->resource),native_irq_barrier,
            sc->msi==1 && !handler && thread ? native_irq_control : NULL,q);
        if(bound) {
            int teardown=bus_teardown_intr(p,q->resource,q->interrupt_cookie);
            if(teardown)panic("linuxdrv: failed IRQ setup rollback: %d",teardown);
            q->interrupt_cookie=NULL;error=-bound;
        }
    }
    if(error) {
        bus_release_resource(p,SYS_RES_IRQ,q->rid,q->resource);
        linuxdrv_irq_callback_destroy(q->callbacks);sx_destroy(&q->control_lock);memset(q,0,sizeof(*q));
    }
    return -error;
}
static int native_irq_teardown(void *p,unsigned vector,void *cookie)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    struct binary_irq *q=&sc->irqs[vector];
    int error;
    if(q->resource && q->driver_cookie==cookie) {
        mtx_lock(&Giant);
        if(q->control_ready)sx_xlock(&q->control_lock);
        if(q->interrupt_cookie) {
            if(q->disable_depth)native_irq_mask(q,0);
            error=bus_teardown_intr(p,q->resource,q->interrupt_cookie);
            if(error) { sx_xunlock(&q->control_lock);mtx_unlock(&Giant);return -error; }
            q->interrupt_cookie=NULL;
        }
        if(q->control_ready)sx_xunlock(&q->control_lock);
        mtx_unlock(&Giant);
        if(q->callbacks)linuxdrv_irq_callback_unbind(q->callbacks);
        error=bus_release_resource(p,SYS_RES_IRQ,q->rid,q->resource);
        if(error) return -error;
        linuxdrv_irq_callback_destroy(q->callbacks);
        if(q->control_ready)sx_destroy(&q->control_lock);
        memset(q,0,sizeof(*q));
    }
    return 0;
}
static int native_irq_free(void *p)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    int i,error;
    for(i=0;i<sc->vector_count;i++) {
        error=native_irq_teardown(p,i,sc->irqs[i].driver_cookie);
        if(error) return error;
    }
    if(sc->msi) { error=pci_release_msi(p);if(error)return -error; }
    sc->vector_count=0; sc->msi=0;
    return 0;
}
static int native_detach(void *dev)
{
    struct binary_pci_softc *sc;int error;
    bus_topo_lock();sc=device_get_softc(dev);
    /* Registered children can keep their PCI parent busy, so device_detach
     * cannot reach binary_detach until those clients have quiesced. Preserve
     * ordinary open-DSP/mapping refusals through the common admission path. */
    error=linuxdrv_pci_prepare_remove_device(sc->linux_dev);
    if(!error)error=-device_detach(dev);
    bus_topo_unlock();return error;
}
static int native_lookup(uint32_t domain,uint8_t bus,uint8_t slot,uint8_t function,
    struct linuxdrv_pci_dev_spec *spec)
{
    device_t dev;
    bus_topo_lock();
    dev=pci_find_dbsf(domain,bus,slot,function);
    if(dev) { device_busy(dev); fill_spec(dev,spec); }
    bus_topo_unlock();
    return dev ? 0 : -19;
}
static void native_put(void *dev)
{ bus_topo_lock(); device_unbusy(dev); bus_topo_unlock(); }
/* One-segment coherent mappings inherit the owning bus's DMA tag. The Linux
 * coherent contract requires direct visibility: bus_dmamem_alloc supplies
 * memory satisfying this tag, so this path does not map arbitrary buffers. */
struct native_coherent {
    void *owner, *address;
    bus_dma_tag_t tag;
    bus_dmamap_t map;
    bus_addr_t dma;
    size_t size;
    int loaded, callback_error;
};
static void coherent_loaded(void *arg,bus_dma_segment_t *segments,int count,int error)
{
    struct native_coherent *a=arg;
    a->callback_error=error;
    if(!error) {
        a->loaded=1;
        if(count!=1 || segments[0].ds_len<a->size) a->callback_error=EFBIG;
        else a->dma=segments[0].ds_addr;
    }
}
static int native_coherent_free(void *cookie)
{
    struct native_coherent *a=cookie;
    int error;
    if(a->loaded) { bus_dmamap_unload(a->tag,a->map); a->loaded=0; }
    if(a->address) { bus_dmamem_free(a->tag,a->address,a->map); a->address=NULL; }
    error=bus_dma_tag_destroy(a->tag);
    if(error) return -error;
    linuxdrv_pci_dma_release(a->owner);
    free(a,M_DEVBUF); return 0;
}
static int native_coherent_alloc(void *device,size_t size,unsigned gfp,void **address,uint64_t *dma,void **cookie)
{
    struct native_coherent *a;
    void *native;
    uint64_t mask;
    int error;
    (void)gfp;
    a=malloc(sizeof(*a),M_DEVBUF,M_NOWAIT|M_ZERO);
    if(!a) return -12;
    error=linuxdrv_pci_dma_acquire(device,&a->owner,&native,&mask);
    if(error) { free(a,M_DEVBUF); return error; }
    a->size=size;
    error=bus_dma_tag_create(bus_get_dma_tag(native),PAGE_SIZE,0,mask,BUS_SPACE_MAXADDR,
        NULL,NULL,size,1,size,0,NULL,NULL,&a->tag);
    if(error) goto fail;
    error=bus_dmamem_alloc(a->tag,&a->address,BUS_DMA_NOWAIT|BUS_DMA_ZERO|BUS_DMA_COHERENT,&a->map);
    if(error) goto fail;
    a->callback_error=EIO;
    error=bus_dmamap_load(a->tag,a->map,a->address,size,coherent_loaded,a,BUS_DMA_NOWAIT);
    if(!error) error=a->callback_error;
    /* Validate the full device address range, not a CPU physical address.
     * Streaming mappings and non-amd64 cache coherency need separate support. */
    if(!error && (a->dma>mask || size-1>mask-a->dma || (a->dma & PAGE_MASK))) error=EFBIG;
    if(error) goto fail;
    *address=a->address; *dma=a->dma; *cookie=a; return 0;
fail:
    if(a->loaded) bus_dmamap_unload(a->tag,a->map);
    if(a->address) bus_dmamem_free(a->tag,a->address,a->map);
    if(a->tag) (void)bus_dma_tag_destroy(a->tag);
    linuxdrv_pci_dma_release(a->owner); free(a,M_DEVBUF);
    return -error;
}
/* The caller owns wired kernel memory through unmap, as with native bus_dma.
 * Validate every covered page without treating its CPU physical address as a
 * DMA address. bus_dmamap_load supplies translations and bounce buffers. */
static int native_memory_valid(const void *address,size_t size)
{
    uintptr_t start=(uintptr_t)address,end,at;
    if(!size || size>64U*1024U*1024U || start>UINTPTR_MAX-(size-1) ||
        (!VIRT_IN_DMAP(start) && (start<VM_MIN_KERNEL_ADDRESS || start>=VM_MAX_KERNEL_ADDRESS))) return 0;
    end=start+size-1;
    if(!VIRT_IN_DMAP(end) && (end<VM_MIN_KERNEL_ADDRESS || end>=VM_MAX_KERNEL_ADDRESS)) return 0;
    for(at=start&~(uintptr_t)PAGE_MASK;;at+=PAGE_SIZE) {
        vm_paddr_t physical=pmap_kextract(at);
        vm_page_t page=vm_phys_paddr_to_vm_page(physical);
        if(!physical || !page || !vm_page_wired(page)) return 0;
        if((end&~(uintptr_t)PAGE_MASK)==at) break;
    }
    return 1;
}
static int native_classify(const void *address)
{
    if(!native_memory_valid(address,1)) return -22;
    return VIRT_IN_DMAP((uintptr_t)address) ? 0 : 1;
}
struct native_stream {
    void *owner;
    bus_dma_tag_t tag;
    bus_dmamap_t map;
    bus_addr_t dma;
    size_t size;
    int loaded,created,callback_error,direction;
};
static void stream_loaded(void *cookie,bus_dma_segment_t *segments,int count,int error)
{
    struct native_stream *s=cookie;
    s->callback_error=error;
    if(!error) {
        s->loaded=1;
        if(count!=1 || segments[0].ds_len<s->size) s->callback_error=EFBIG;
        else s->dma=segments[0].ds_addr;
    }
}
static int native_stream_sync(void *cookie,int for_cpu)
{
    struct native_stream *s=cookie;
    int flags=0;
    if(!s->loaded) return -22;
    if(s->direction!=1) flags|=for_cpu ? BUS_DMASYNC_POSTREAD : BUS_DMASYNC_PREREAD;
    if(s->direction!=2) flags|=for_cpu ? BUS_DMASYNC_POSTWRITE : BUS_DMASYNC_PREWRITE;
    bus_dmamap_sync(s->tag,s->map,flags); return 0;
}
static int native_stream_unmap(void *cookie)
{
    struct native_stream *s=cookie;
    int error;
    if(s->loaded) { (void)native_stream_sync(s,1); bus_dmamap_unload(s->tag,s->map); s->loaded=0; }
    if(s->created) {
        error=bus_dmamap_destroy(s->tag,s->map); if(error) return -error;
        s->created=0;
    }
    error=bus_dma_tag_destroy(s->tag); if(error) return -error;
    linuxdrv_pci_dma_release(s->owner); free(s,M_DEVBUF); return 0;
}
static int native_stream_map(void *device,void *cpu,size_t size,int direction,uint64_t *dma,void **cookie)
{
    struct native_stream *s;
    uint64_t mask;
    void *native;
    int error;
    if(direction<0 || direction>2 || !native_memory_valid(cpu,size)) return -22;
    s=malloc(sizeof(*s),M_DEVBUF,M_NOWAIT|M_ZERO); if(!s) return -12;
    s->direction=direction; s->size=size;
    error=linuxdrv_pci_dma_acquire_for(device,0,&s->owner,&native,&mask);
    if(error) { free(s,M_DEVBUF); return error; }
    error=bus_dma_tag_create(bus_get_dma_tag(native),1,0,mask,BUS_SPACE_MAXADDR,
        NULL,NULL,size,1,size,0,NULL,NULL,&s->tag);
    if(error) goto fail;
    error=bus_dmamap_create(s->tag,BUS_DMA_NOWAIT,&s->map);
    if(error) goto fail;
    s->created=1; s->callback_error=EIO;
    error=bus_dmamap_load(s->tag,s->map,cpu,size,stream_loaded,s,BUS_DMA_NOWAIT);
    if(!error) error=s->callback_error;
    if(!error && (s->dma>mask || size-1>mask-s->dma)) error=EFBIG;
    if(error) goto fail;
    (void)native_stream_sync(s,0);
    *dma=s->dma; *cookie=s; return 0;
fail:
    if(s->loaded) bus_dmamap_unload(s->tag,s->map);
    if(s->created) (void)bus_dmamap_destroy(s->tag,s->map);
    if(s->tag) (void)bus_dma_tag_destroy(s->tag);
    linuxdrv_pci_dma_release(s->owner); free(s,M_DEVBUF); return -error;
}
static const struct linuxdrv_dma_backend native_dma_backend={
    .abi_version=LINUXDRV_DMA_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_dma_backend),
    .set_mask=linuxdrv_pci_dma_set_mask,.alloc=native_coherent_alloc,.free=native_coherent_free,
    .map=native_stream_map,.unmap=native_stream_unmap,.sync=native_stream_sync,.classify=native_classify,
};
static int native_dependency_add(void *consumer,void *supplier,unsigned flags,void **result)
{
    struct device_dependency *edge=NULL;int error;
    bus_topo_lock();error=device_dependency_add(consumer,supplier,flags,&edge);bus_topo_unlock();
    *result=edge;return -error;
}
static void native_dependency_del(void *edge)
{ bus_topo_lock();device_dependency_del(edge);bus_topo_unlock(); }
static int native_dependency_unbind(void *supplier)
{ int error;bus_topo_lock();error=device_dependency_unbind(supplier);bus_topo_unlock();return -error; }
static const struct linuxdrv_pci_backend native_backend={
    .abi_version=LINUXDRV_PCI_BACKEND_ABI_VERSION,.struct_size=sizeof(struct linuxdrv_pci_backend),
    .rescan=native_rescan,.enable=native_enable,.master=native_master,
    .config_read=native_read,.config_write=native_write,.map=native_map,.unmap=native_unmap,.map_wc=native_map_wc,
    .irq_alloc=native_irq_alloc,.irq_free=native_irq_free,.irq_vector=native_irq_vector,.irq_setup=native_irq_setup,
    .irq_teardown=native_irq_teardown,.detach=native_detach,.reserve=native_reserve,
    .release=native_release,.lookup=native_lookup,.put=native_put,
    .dependency_add=native_dependency_add,.dependency_del=native_dependency_del,.dependency_unbind=native_dependency_unbind,
};
int linuxdrv_pci_freebsd_init(void)
{
    int error;
    if(power_device_resume_phase_version!=1 || device_dependency_version!=1 ||
        intr_replay_ops.magic!=INTR_REPLAY_MAGIC || intr_replay_ops.version!=INTR_REPLAY_VERSION ||
        intr_replay_ops.size!=sizeof(intr_replay_ops) ||
        intr_replay_ops.flags!=INTR_REPLAY_EXCLUSIVE_THREADED || !intr_replay_ops.schedule ||
        !linuxdrv_irq_native_replay_available())return -95;
    error=linuxdrv_pci_set_backend(&native_backend);
    if(!error) {
        error=linuxdrv_dma_set_backend(&native_dma_backend);
        if(error) (void)linuxdrv_pci_set_backend(NULL);
    }
    if(!error && !suspend_tag) {
        suspend_tag=EVENTHANDLER_REGISTER(power_suspend,native_pm_prepare,NULL,EVENTHANDLER_PRI_ANY);
        complete_tag=EVENTHANDLER_REGISTER(power_device_resume,native_pm_complete,NULL,EVENTHANDLER_PRI_ANY);
        if(!suspend_tag || !complete_tag) {
            if(suspend_tag)EVENTHANDLER_DEREGISTER(power_suspend,suspend_tag);
            if(complete_tag)EVENTHANDLER_DEREGISTER(power_device_resume,complete_tag);
            suspend_tag=complete_tag=NULL;
            (void)linuxdrv_dma_set_backend(NULL);(void)linuxdrv_pci_set_backend(NULL);error=-12;
        }
    }
    return error;
}
int linuxdrv_pci_freebsd_fini(void)
{
    int error=linuxdrv_dma_set_backend(NULL);
    if(error) return error;
    error=linuxdrv_pci_set_backend(NULL);
    if(error) (void)linuxdrv_dma_set_backend(&native_dma_backend);
    else {
        if(suspend_tag)EVENTHANDLER_DEREGISTER(power_suspend,suspend_tag);
        if(complete_tag)EVENTHANDLER_DEREGISTER(power_device_resume,complete_tag);
        suspend_tag=complete_tag=NULL;__atomic_store_n(&native_pm_error,0,__ATOMIC_RELEASE);
    }
    return error;
}
static device_method_t binary_methods[]={
    DEVMETHOD(device_probe,binary_probe), DEVMETHOD(device_attach,binary_attach),
    DEVMETHOD(device_detach,binary_detach),
    DEVMETHOD(device_suspend,binary_suspend), DEVMETHOD(device_resume,binary_resume), DEVMETHOD_END
};
static driver_t binary_driver={"linuxdrv_pci",binary_methods,sizeof(struct binary_pci_softc)};
DRIVER_MODULE(linuxdrv_pci,pci,binary_driver,0,0);
