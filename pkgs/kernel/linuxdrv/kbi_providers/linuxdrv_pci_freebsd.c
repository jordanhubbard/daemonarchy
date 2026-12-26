/*- SPDX-License-Identifier: BSD-2-Clause
 * Native newbus/resource/MSI backend for the binary PCI provider.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/rman.h>
#include <dev/pci/pcivar.h>
#include <dev/pci/pcireg.h>
#include <machine/resource.h>
#include <machine/cpufunc.h>
#include "../include/linuxdrv_pci.h"
#include "bus_if.h"
#include "device_if.h"

#define NATIVE_MAX_IRQS 32
struct binary_irq {
    struct resource *resource;
    void *interrupt_cookie, *driver_cookie;
    struct linuxdrv_irq_callback *callbacks;
    int rid, threaded;
};
struct binary_pci_softc {
    device_t dev;
    struct linuxdrv_pci_dev *linux_dev;
    struct resource *bars[6];
    struct binary_irq irqs[NATIVE_MAX_IRQS];
    int vector_count, msi;
    uint16_t original_command;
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
    s->already_owned=device_is_attached(dev);
    s->native_device=dev;
    for(i=0;i<6;i++) {
        rman_res_t base,size;
        int rid=PCIR_BAR(i);
        if(bus_get_resource(dev,SYS_RES_MEMORY,rid,&base,&size)==0) {
            s->bars[i].address=base; s->bars[i].size=size; s->bars[i].flags=0x200;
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
    sc->dev=dev; sc->original_command=pci_read_config(dev,PCIR_COMMAND,2);
    fill_spec(dev,&s);
    error=linuxdrv_pci_probe_device(&s,&sc->linux_dev);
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
static int native_enable(void *p,int on)
{
    device_t dev=p;
    struct binary_pci_softc *sc=device_get_softc(dev);
    uint16_t command=pci_read_config(dev,PCIR_COMMAND,2);
    if(on) command|=PCIM_CMD_MEMEN|PCIM_CMD_PORTEN;
    else command=(command & ~(PCIM_CMD_MEMEN|PCIM_CMD_PORTEN)) |
        (sc->original_command & (PCIM_CMD_MEMEN|PCIM_CMD_PORTEN));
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
static int native_map(void *p,unsigned bar,void **address,uint64_t *size)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    int rid=PCIR_BAR(bar);
    if(sc->bars[bar]) return -16;
    sc->bars[bar]=bus_alloc_resource_any(p,SYS_RES_MEMORY,&rid,RF_ACTIVE);
    if(!sc->bars[bar]) return -12;
    *address=rman_get_virtual(sc->bars[bar]);
    *size=rman_get_size(sc->bars[bar]);
    return 0;
}
static void native_unmap(void *p,unsigned bar,void *address)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    (void)address;
    if(sc->bars[bar]) {
        bus_release_resource(p,SYS_RES_MEMORY,PCIR_BAR(bar),sc->bars[bar]);
        sc->bars[bar]=NULL;
    }
}
static int native_irq_alloc(void *p,unsigned min,unsigned max,unsigned flags)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    int count=(max>NATIVE_MAX_IRQS)?NATIVE_MAX_IRQS:(int)max,error=ENXIO;
    if(min>NATIVE_MAX_IRQS) return -28;
    if(flags&4) { error=pci_alloc_msix(p,&count); if(!error) sc->msi=1; }
    if(error && flags&2) { count=(int)max; if(count>NATIVE_MAX_IRQS) count=NATIVE_MAX_IRQS; error=pci_alloc_msi(p,&count); if(!error) sc->msi=1; }
    if(error && (flags&1) && min==1) { count=1; error=0; sc->msi=0; }
    if(error) return -error;
    if(count<(int)min) { if(sc->msi) pci_release_msi(p); sc->msi=0; return -28; }
    sc->vector_count=count;
    return count;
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
static int native_irq_setup(void *p,unsigned vector,void *handler,void *thread,void *cookie)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    struct binary_irq *q=&sc->irqs[vector];
    int error;
    if(q->resource) return -16;
    error=linuxdrv_irq_callback_create(handler,thread,cookie,&q->callbacks);
    if(error) return error;
    q->rid=sc->msi ? vector+1 : 0;
    q->resource=bus_alloc_resource_any(p,SYS_RES_IRQ,&q->rid,RF_ACTIVE | (sc->msi?0:RF_SHAREABLE));
    if(!q->resource) {
        linuxdrv_irq_callback_destroy(q->callbacks); memset(q,0,sizeof(*q)); return -12;
    }
    q->driver_cookie=cookie; q->threaded=thread!=NULL;
    error=bus_setup_intr(p,q->resource,INTR_TYPE_MISC|INTR_MPSAFE,
        handler ? irq_filter : NULL,thread ? irq_thread : NULL,q,&q->interrupt_cookie);
    if(error) {
        bus_release_resource(p,SYS_RES_IRQ,q->rid,q->resource);
        linuxdrv_irq_callback_destroy(q->callbacks); memset(q,0,sizeof(*q));
    }
    return -error;
}
static int native_irq_teardown(void *p,unsigned vector,void *cookie)
{
    struct binary_pci_softc *sc=device_get_softc(p);
    struct binary_irq *q=&sc->irqs[vector];
    int error;
    if(q->resource && q->driver_cookie==cookie) {
        if(q->interrupt_cookie) {
            error=bus_teardown_intr(p,q->resource,q->interrupt_cookie);
            if(error) return -error;
            q->interrupt_cookie=NULL;
        }
        error=bus_release_resource(p,SYS_RES_IRQ,q->rid,q->resource);
        if(error) return -error;
        linuxdrv_irq_callback_destroy(q->callbacks);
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
    if(sc->msi) pci_release_msi(p);
    sc->vector_count=0; sc->msi=0;
    return 0;
}
static int native_detach(void *dev) { return -device_detach(dev); }
static const struct linuxdrv_pci_backend native_backend={
    native_rescan,native_enable,native_master,native_read,native_write,native_map,
    native_unmap,native_irq_alloc,native_irq_free,native_irq_setup,native_irq_teardown,native_detach,
};
int linuxdrv_pci_freebsd_init(void) { return linuxdrv_pci_set_backend(&native_backend); }
int linuxdrv_pci_freebsd_fini(void) { return linuxdrv_pci_set_backend(NULL); }
static device_method_t binary_methods[]={
    DEVMETHOD(device_probe,binary_probe), DEVMETHOD(device_attach,binary_attach),
    DEVMETHOD(device_detach,binary_detach), DEVMETHOD_END
};
static driver_t binary_driver={"linuxdrv_pci",binary_methods,sizeof(struct binary_pci_softc)};
DRIVER_MODULE(linuxdrv_pci,pci,binary_driver,0,0);
