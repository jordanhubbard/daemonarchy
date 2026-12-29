/*- SPDX-License-Identifier: BSD-2-Clause
 * Portable HCD/URB model. This exercises real runtime operations and relocated
 * executable callback leases; it does not claim a native USB bus or hardware.
 */
#define _POSIX_C_SOURCE 200809L
#include "../include/linuxdrv_usb.h"
#include "../loader/linuxdrv_test_fixture.h"
#include "linuxdrv_binary_access.h"
#include "linuxdrv_usb_abi_6_12_6_x86_64.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define U(n) LDRV_USB_##n
static unsigned starts,stops,publications,withdrawals,notifications,free_calls;
static int start_error,publish_error,withdraw_error,enqueue_mode,free_error;
static void *last_urb,*last_hcd,*device;
static unsigned last_gfp;
static pthread_mutex_t notify_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t notify_changed=PTHREAD_COND_INITIALIZER;
static int block_notification,notification_entered,release_notification;
static int hc_start(void *h) { assert(h);starts++;return start_error; }
static void hc_stop(void *h) { assert(h);stops++; }
static int hc_status(void *h,char *bits) { assert(h);bits[0]=2;return 1; }
static int hc_control(void *h,unsigned request,unsigned value,unsigned index,void *buffer,unsigned length)
{
    assert(h && request==0xabcd && value==0x1234 && index==0x9876 && length==8);
    memset(buffer,0x5a,length);return 0;
}
static void finish(void *h,void *urb,unsigned actual,int status)
{
    ldrv_w32(urb,U(URB_ACTUAL_LENGTH),actual);
    linuxdrv_usb_hcd_unlink_urb(h,urb);linuxdrv_usb_hcd_giveback(h,urb,status);
}
static int hc_enqueue(void *h,void *urb,unsigned gfp)
{
    last_urb=urb;last_hcd=h;last_gfp=gfp;
    assert(!linuxdrv_usb_hcd_link_urb(h,urb));
    assert(linuxdrv_usb_hcd_link_urb(h,urb)==-1);
    if(enqueue_mode==1)return 0;
    memcpy(ldrv_ptr(urb,U(URB_TRANSFER_BUFFER)),"T2!!",4);
    finish(h,urb,4,0);return 0;
}
static int hc_dequeue(void *h,void *urb,int status)
{
    assert(!linuxdrv_usb_hcd_check_unlink(h,urb,status));
    assert(linuxdrv_usb_hcd_check_unlink(h,urb,status)==-16);
    finish(h,urb,0,0);return 0;
}
static int publish(void *h,void **cookie)
{ publications++;if(publish_error)return publish_error;*cookie=h;return 0; }
static int withdraw(void *cookie)
{
    assert(cookie);withdrawals++;
    if(withdraw_error)return withdraw_error;
    if(device) { int e=linuxdrv_usb_device_remove(device);if(e)return e;device=NULL; }
    return 0;
}
static void completed(void *cookie,struct linuxdrv_usb_request *r)
{
    assert(cookie && r);assert(linuxdrv_usb_request_release(r)==-16);
    assert(!pthread_mutex_lock(&notify_lock));notifications++;
    if(block_notification) {
        notification_entered=1;pthread_cond_broadcast(&notify_changed);
        while(!release_notification)assert(!pthread_cond_wait(&notify_changed,&notify_lock));
    }
    assert(!pthread_mutex_unlock(&notify_lock));
}
static const struct linuxdrv_usb_backend native={1,sizeof(native),publish,withdraw,completed};
static void driver(unsigned char *ops,int dma)
{
    memset(ops,0,U(HC_DRIVER_SIZE));ldrv_w32(ops,U(HC_DRIVER_FLAGS),U(HCD_USB2)|(dma ? U(HCD_DMA) : 0));
    ldrv_w64(ops,U(HC_DRIVER_HCD_PRIV_SIZE),8);
    ldrv_wp(ops,U(HC_DRIVER_START),(const void *)hc_start);ldrv_wp(ops,U(HC_DRIVER_STOP),(const void *)hc_stop);
    ldrv_wp(ops,U(HC_DRIVER_URB_ENQUEUE),(const void *)hc_enqueue);ldrv_wp(ops,U(HC_DRIVER_URB_DEQUEUE),(const void *)hc_dequeue);
    ldrv_wp(ops,U(HC_DRIVER_HUB_STATUS_DATA),(const void *)hc_status);ldrv_wp(ops,U(HC_DRIVER_HUB_CONTROL),(const void *)hc_control);
}
static void *make_hcd(unsigned char *ops)
{
    static char controller;
    void *h=linuxdrv_usb_create_hcd_for(NULL,ops,&controller,"native HCD model");assert(h);return h;
}
static void attach_device(void *h)
{
    struct linuxdrv_usb_device_spec s={2,1,1,U(USB_SPEED_HIGH),64};
    const unsigned char in[7]={7,5,0x81,2,0,2,0},out[7]={7,5,2,2,0,2,0};
    assert(!linuxdrv_usb_device_add(h,&s,&device));
    assert(!((uintptr_t)device&7));assert(!linuxdrv_usb_device_address(device,2));
    assert(!linuxdrv_usb_endpoint_set(device,in));assert(!linuxdrv_usb_endpoint_set(device,out));
}
static void clear_hcd(void *h)
{
    assert(!linuxdrv_usb_remove_hcd_checked(h));assert(!linuxdrv_usb_remove_hcd_checked(h));
    assert(!linuxdrv_usb_put_hcd_checked(h));assert(!linuxdrv_usb_controller_count());
}
static void test_admission(void)
{
    unsigned char ops[U(HC_DRIVER_SIZE)],bits[16];void *h;unsigned old;
    driver(ops,0);assert(!linuxdrv_usb_set_backend(NULL));h=make_hcd(ops);
    assert(linuxdrv_usb_add_hcd(h,0,0)==-38);assert(!linuxdrv_usb_put_hcd_checked(h));
    assert(!linuxdrv_usb_set_backend(&native));
    ldrv_w32(ops,U(HC_DRIVER_FLAGS),U(HCD_USB2)|U(HCD_BH));assert(!linuxdrv_usb_create_hcd_for(NULL,ops,ops,"bad flags"));
    driver(ops,0);ldrv_w64(ops,U(HC_DRIVER_HCD_PRIV_SIZE),65537);assert(!linuxdrv_usb_create_hcd_for(NULL,ops,ops,"large"));
    driver(ops,0);h=make_hcd(ops);assert(linuxdrv_usb_set_backend(NULL)==-16);
    assert(linuxdrv_usb_add_hcd(h,1,0)==-95 && linuxdrv_usb_add_hcd(h,0,1)==-95);
    old=starts;start_error=-5;assert(linuxdrv_usb_add_hcd(h,0,0)==-5 && starts==old+1);
    start_error=0;publish_error=-12;old=stops;assert(linuxdrv_usb_add_hcd(h,0,0)==-12 && stops==old+1);
    publish_error=0;memset(ops,0,sizeof(ops)); /* Native ops are snapshotted. */
    assert(!linuxdrv_usb_add_hcd(h,0,0));assert(linuxdrv_usb_add_hcd(h,0,0)==-16);
    memset(bits,0,sizeof(bits));assert(!linuxdrv_usb_root_control(h,0xabcd,0x1234,0x9876,bits,8));
    for(unsigned i=0;i<8;i++)assert(bits[i]==0x5a);
    assert(linuxdrv_usb_root_status(h,bits,15)==-22);assert(linuxdrv_usb_root_status(h,bits,16)==1 && bits[0]==2);
    assert(linuxdrv_usb_put_hcd_checked(h)==-16);withdraw_error=-16;old=stops;
    assert(linuxdrv_usb_remove_hcd_checked(h)==-16 && stops==old);withdraw_error=0;clear_hcd(h);
}
static void *giveback_thread(void *argument)
{ (void)argument;finish(last_hcd,last_urb,4,0);return NULL; }
static void test_requests(void)
{
    unsigned char ops[U(HC_DRIVER_SIZE)],setup[8]={0x80,6,0,1,0,0,4,0};
    char data[32];void *h;struct linuxdrv_usb_request *r,*again,*slots[LINUXDRV_USB_MAX_REQUESTS];
    size_t actual,capacity;int status;unsigned before;pthread_t worker;
    driver(ops,0);h=make_hcd(ops);assert(!linuxdrv_usb_add_hcd(h,0,0));attach_device(h);
    r=linuxdrv_usb_request_get(device,0x81,16,(void *)(uintptr_t)7);assert(r);
    assert(linuxdrv_usb_request_cookie(r)==(void *)(uintptr_t)7);
    assert(linuxdrv_usb_request_buffer(r,&capacity) && capacity==16);
    enqueue_mode=0;before=notifications;
    assert(!linuxdrv_usb_request_submit(r,NULL,NULL,4,0,0) && last_gfp==0xcc0);
    assert(!linuxdrv_usb_request_result(r,data,sizeof(data),&actual,&status));
    assert(actual==4 && !status && !memcmp(data,"T2!!",4) && notifications==before+1);
    assert(linuxdrv_usb_device_remove(device)==-16); /* Consumer has not released its result. */
    /* The remove closes device admission. Start a fresh enumeration. */
    assert(!linuxdrv_usb_request_release(r));assert(!linuxdrv_usb_device_remove(device));device=NULL;
    attach_device(h);r=linuxdrv_usb_request_get(device,0x81,16,NULL);assert(r);
    enqueue_mode=1;assert(!linuxdrv_usb_request_submit(r,NULL,NULL,16,U(URB_SHORT_NOT_OK),0));
    assert(linuxdrv_usb_request_release(r)==-16 && linuxdrv_usb_pending_count()==1);
    before=linuxdrv_usb_rejections();linuxdrv_usb_hcd_giveback(h,last_urb,0);
    assert(linuxdrv_usb_rejections()==before+1 && linuxdrv_usb_pending_count()==1);
    finish(h,last_urb,4,0);assert(!linuxdrv_usb_request_result(r,data,sizeof(data),&actual,&status));assert(status==-121 && actual==4);
    before=notifications;linuxdrv_usb_hcd_giveback(h,last_urb,0);assert(notifications==before);
    assert(!linuxdrv_usb_request_release(r));again=linuxdrv_usb_request_get(device,0x81,8,NULL);assert(again==r);
    assert(!linuxdrv_usb_request_submit(r,NULL,NULL,8,0,0));assert(!linuxdrv_usb_request_cancel(r,-104));
    assert(!linuxdrv_usb_request_result(r,NULL,0,&actual,&status) && status==-104 && actual==0);
    assert(!linuxdrv_usb_request_cancel(r,-104));assert(!linuxdrv_usb_request_release(r));
    r=linuxdrv_usb_request_get(device,0,8,NULL);assert(r);assert(!linuxdrv_usb_request_submit(r,setup,NULL,4,0,0));
    assert(ldrv_ptr(last_urb,U(URB_SETUP_PACKET)) && !memcmp(ldrv_ptr(last_urb,U(URB_SETUP_PACKET)),setup,8));
    assert((ldrv_u32(last_urb,U(URB_PIPE))>>30)==U(PIPE_CONTROL));
    finish(h,last_urb,100,0);assert(!linuxdrv_usb_request_result(r,data,sizeof(data),&actual,&status));
    assert(status==-75 && actual==4);assert(!linuxdrv_usb_request_release(r));
    r=linuxdrv_usb_request_get(device,2,8,NULL);assert(r);
    assert(!linuxdrv_usb_request_submit(r,NULL,"OUT!",4,U(URB_ZERO_PACKET),0));
    assert(!memcmp(ldrv_ptr(last_urb,U(URB_TRANSFER_BUFFER)),"OUT!",4));
    assert(!(ldrv_u32(last_urb,U(URB_PIPE))&0x80));finish(h,last_urb,4,0);assert(!linuxdrv_usb_request_release(r));
    r=linuxdrv_usb_request_get(device,0x81,8,NULL);assert(r);
    assert(!linuxdrv_usb_request_submit(r,NULL,NULL,4,0,0));
    assert(!pthread_mutex_lock(&notify_lock));block_notification=1;notification_entered=release_notification=0;
    assert(!pthread_create(&worker,NULL,giveback_thread,NULL));
    while(!notification_entered)assert(!pthread_cond_wait(&notify_changed,&notify_lock));
    assert(!pthread_mutex_unlock(&notify_lock));
    assert(linuxdrv_usb_request_result(r,data,sizeof(data),&actual,&status)==-16);
    assert(linuxdrv_usb_request_release(r)==-16);
    assert(!pthread_mutex_lock(&notify_lock));release_notification=1;pthread_cond_broadcast(&notify_changed);
    assert(!pthread_mutex_unlock(&notify_lock));assert(!pthread_join(worker,NULL));block_notification=0;
    assert(!linuxdrv_usb_request_result(r,data,sizeof(data),&actual,&status));assert(!linuxdrv_usb_request_release(r));
    for(unsigned i=0;i<LINUXDRV_USB_MAX_REQUESTS;i++) { slots[i]=linuxdrv_usb_request_get(device,0x81,8,NULL);assert(slots[i]); }
    assert(!linuxdrv_usb_request_get(device,0x81,8,NULL));
    for(unsigned i=0;i<LINUXDRV_USB_MAX_REQUESTS;i++)assert(!linuxdrv_usb_request_release(slots[i]));
    clear_hcd(h);assert(!linuxdrv_usb_pending_count());
}
static int dma_mask(void *d,uint64_t m,int c) { (void)d;(void)m;(void)c;return -95; }
static int dma_alloc(void *d,size_t n,unsigned gfp,void **out,uint64_t *dma,void **cookie)
{ assert(d && gfp==0xcc0);*out=calloc(1,n);*cookie=*out;*dma=0x40000000;return *out ? 0 : -12; }
static int dma_free(void *p) { free_calls++;if(free_error)return free_error;free(p);return 0; }
static int dma_map(void *d,void *p,size_t n,int dir,uint64_t *dma,void **cookie)
{ (void)d;(void)p;(void)n;(void)dir;(void)dma;(void)cookie;return -95; }
static int dma_sync(void *p,int cpu) { (void)p;(void)cpu;return -95; }
static int dma_classify(const void *p) { (void)p;return -22; }
static void test_dma_retention(void)
{
    const struct linuxdrv_dma_backend dma={.abi_version=LINUXDRV_DMA_BACKEND_ABI_VERSION,.struct_size=sizeof(dma),
        .set_mask=dma_mask,.alloc=dma_alloc,.free=dma_free,.map=dma_map,.unmap=dma_free,.sync=dma_sync,.classify=dma_classify};
    unsigned char ops[U(HC_DRIVER_SIZE)];void *h;struct linuxdrv_usb_request *r;unsigned before;
    assert(!linuxdrv_dma_set_backend(&dma));driver(ops,1);h=make_hcd(ops);assert(!linuxdrv_usb_add_hcd(h,0,0));attach_device(h);
    r=linuxdrv_usb_request_get(device,0x81,8,NULL);assert(r && linuxdrv_dma_allocation_count()==1);
    enqueue_mode=0;assert(!linuxdrv_usb_request_submit(r,NULL,NULL,4,0,0));
    assert(ldrv_u64(last_urb,U(URB_TRANSFER_DMA))==0x40000008 &&
        (ldrv_u32(last_urb,U(URB_TRANSFER_FLAGS))&U(URB_NO_TRANSFER_DMA_MAP)));
    assert(!linuxdrv_usb_request_release(r));free_error=-16;before=free_calls;
    assert(!linuxdrv_usb_request_get(device,0x81,32,NULL));assert(free_calls==before+1 && linuxdrv_dma_allocation_count()==1);
    assert(linuxdrv_usb_remove_hcd_checked(h)==-16 && linuxdrv_dma_allocation_count()==1);
    assert(linuxdrv_usb_put_hcd_checked(h)==-16);free_error=0;
    clear_hcd(h);assert(linuxdrv_dma_quiescent());assert(!linuxdrv_dma_set_backend(NULL));
}
/* Callback trampolines reside in a real loader-owned executable ELF arena.
 * They target native test methods, preserving arguments across either host
 * ISA. No init_module call or driver source is reconstructed. */
static size_t owner_fixture(unsigned char *elf,size_t capacity,const void *const *targets,size_t count)
{
    size_t used=build_synthetic_ko(elf,capacity,linuxdrv_host_elf_machine(),"usb-owner","GPL v2","6.12.6 SMP","usb_create_hcd",NULL);
    struct t_ehdr *eh=(void *)elf;struct t_shdr *sh=(void *)(elf+eh->e_shoff);size_t offset=(used+7)&~(size_t)7;
    struct t_rela *relocation=(void *)(elf+sh[2].sh_offset);
    assert(offset+count*16+8<capacity);memset(elf+offset,0,count*16+8);
    sh[1].sh_offset=offset;sh[1].sh_size=count*16+8;
    relocation->r_offset=count*16;relocation->r_addend=0;
    relocation->r_info=(4ULL<<32)|(linuxdrv_host_elf_machine()==LINUXDRV_EM_AARCH64 ? 257ULL : 1ULL);
    for(size_t i=0;i<count;i++) {
        unsigned char *code=elf+offset+16*i;uint64_t address=(uintptr_t)targets[i];
        if(linuxdrv_host_elf_machine()==LINUXDRV_EM_AARCH64) {
            uint32_t a=0x58000050,b=0xd61f0200;memcpy(code,&a,4);memcpy(code+4,&b,4);memcpy(code+8,&address,8);
        } else { code[0]=0x48;code[1]=0xb8;memcpy(code+2,&address,8);code[10]=0xff;code[11]=0xe0; }
    }
    /* Nothing executes the fixture's init/exit; its import only establishes a
     * genuine provider dependency for the failed-init cleanup path. */
    {
        struct t_shdr sections[11];struct t_ehdr header=*eh;
        uint64_t crc=U(CRC_usb_create_hcd);
        size_t names=offset+count*16+8,record,table;
        memset(sections,0,sizeof(sections));memcpy(sections,sh,10*sizeof(*sh));
        memcpy(elf+names,elf+sections[9].sh_offset,sections[9].sh_size);
        memcpy(elf+names+sections[9].sh_size,"__versions",11);
        sections[10].sh_name=(uint32_t)sections[9].sh_size;
        sections[9].sh_offset=names;sections[9].sh_size+=11;
        record=(names+sections[9].sh_size+7)&~(size_t)7;table=record+64;
        assert(table+sizeof(sections)<capacity);memset(elf+record,0,64);
        memcpy(elf+record,&crc,8);memcpy(elf+record+8,"usb_create_hcd",15);
        sections[10].sh_type=1;sections[10].sh_offset=record;sections[10].sh_size=64;sections[10].sh_addralign=8;
        memcpy(elf+table,sections,sizeof(sections));header.e_shoff=table;header.e_shnum=11;memcpy(elf,&header,sizeof(header));
        return table+sizeof(sections);
    }
}
static void test_owner_cleanup(unsigned already_removed)
{
    const void *const callbacks[]={hc_start,hc_stop,hc_enqueue,hc_dequeue,hc_status,hc_control};
    const unsigned offsets[]={U(HC_DRIVER_START),U(HC_DRIVER_STOP),U(HC_DRIVER_URB_ENQUEUE),U(HC_DRIVER_URB_DEQUEUE),U(HC_DRIVER_HUB_STATUS_DATA),U(HC_DRIVER_HUB_CONTROL)};
    unsigned char elf[4096],ops[U(HC_DRIVER_SIZE)];char digest[65];size_t length;void *klass,*controller,*h;
    struct linuxdrv_loader_ctx *ctx=linuxdrv_loader_ctx_create(12);struct linuxdrv_loaded_module *module=NULL;
    struct linuxdrv_kbi_provider model=*linuxdrv_usb_provider_get();
    struct linuxdrv_symbol create=model.syms[0];
    /* The model's executable thunks use the controller host ISA. The actual
     * public provider remains amd64-only, even on an arm64 test controller. */
    create.required_machine=linuxdrv_host_elf_machine();model.syms=&create;model.sym_count=1;
    model.required_machine=linuxdrv_host_elf_machine();model.active_modules=0;
    assert(ctx);assert(!linuxdrv_loader_register_provider(ctx,&model));length=owner_fixture(elf,sizeof(elf),callbacks,6);
    linuxdrv_sha256_hex(elf,length,digest);assert(!linuxdrv_loader_allow_sha256(ctx,digest));
    assert(!linuxdrv_elf_load_buffer(ctx,elf,length,"",0,&module));assert(module);
    klass=linuxdrv_namespace_class_for(module->exec_base,"usb-owner");assert(klass && (uintptr_t)klass<(uintptr_t)-4095);
    controller=linuxdrv_device_create_for(module->exec_base,klass,NULL,0,NULL,"usb-owner-controller");
    assert(controller && (uintptr_t)controller<(uintptr_t)-4095);
    driver(ops,0);for(unsigned i=0;i<6;i++)ldrv_wp(ops,offsets[i],module->exec_base+16*i);
    h=linuxdrv_usb_create_hcd_for(module->exec_base,ops,controller,"foreign callback owner");assert(h);
    assert(!linuxdrv_usb_add_hcd(h,0,0));attach_device(h);
    /* T2's no-state wake removes and re-adds the same HCD. The controller,
     * canonical callbacks and their code leases must survive the gap. */
    for(unsigned i=0;i<3;i++) {
        unsigned before_starts=starts,before_stops=stops;
        assert(!linuxdrv_usb_remove_hcd_checked(h));
        assert(stops==before_stops+1 && !device);
        assert(!linuxdrv_usb_remove_hcd_checked(h) && stops==before_stops+1);
        assert(!linuxdrv_usb_add_hcd(h,0,0) && starts==before_starts+1);
        attach_device(h);
    }
    if(already_removed)assert(!linuxdrv_usb_remove_hcd_checked(h));
    /* Original descriptor and published fields may be overwritten by exit;
     * canonical ops and the canonical parent reference still own cleanup. */
    memset(ops,0,sizeof(ops));ldrv_wp(h,U(HCD_DRIVER),(void *)(uintptr_t)1);ldrv_wp(h,U(USB_BUS_CONTROLLER),(void *)(uintptr_t)1);
    assert(!linuxdrv_module_unload(module));assert(!linuxdrv_loader_ctx_destroy(ctx));
    assert(!linuxdrv_usb_controller_count());assert(!linuxdrv_device_count());
    assert(linuxdrv_namespace_quiescent() && linuxdrv_device_quiescent());
}
static int class_publish(const struct linuxdrv_class_info *info,void **cookie)
{ *cookie=(void *)info->image;return 0; }
static int device_publish(const struct linuxdrv_device_info *info,void **cookie)
{ *cookie=(void *)info->image;return 0; }
static int metadata_withdraw(void *cookie) { assert(cookie);return 0; }
int main(void)
{
    const struct linuxdrv_namespace_backend classes={1,sizeof(classes),class_publish,metadata_withdraw};
    const struct linuxdrv_device_backend devices={1,sizeof(devices),device_publish,metadata_withdraw};
    assert(!linuxdrv_sync_runtime_init());assert(!linuxdrv_namespace_init());assert(!linuxdrv_device_init());
    assert(!linuxdrv_namespace_set_backend(&classes));assert(!linuxdrv_device_set_backend(&devices));
    test_admission();test_requests();test_dma_retention();test_owner_cleanup(0);test_owner_cleanup(1);
    assert(!linuxdrv_usb_set_backend(NULL));assert(linuxdrv_usb_quiescent());
    assert(!linuxdrv_device_fini());assert(!linuxdrv_namespace_fini());
    puts("USB_HCD_OWNERSHIP_SIX_ARGUMENT_ROOT_URB_CANCEL_NOTIFICATION_CACHE_DMA_RETRY_AND_FAILED_INIT_CLEANUP_MODEL_PASS");
    return 0;
}
