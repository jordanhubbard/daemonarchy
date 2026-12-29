/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target namespace/lifetime fixture; no hardware access.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_namespace_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc;char name[56]; };
#define VERSION(n) {LDRV_ABI_CRC_##n,#n}
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(alloc_chrdev_region),VERSION(unregister_chrdev_region),VERSION(class_create),VERSION(class_destroy),
    {0x6b7c0001,"fixture_namespace_mode"},{0x6b7c0002,"fixture_namespace_view"},{0x6b7c0003,"fixture_namespace_exit"}
};
extern int alloc_chrdev_region(unsigned *,unsigned,unsigned,const char *);
extern void unregister_chrdev_region(unsigned,unsigned),class_destroy(const void *);
extern void *class_create(const char *);
extern int fixture_namespace_mode(void),fixture_namespace_view(void *);
extern void fixture_namespace_exit(void);
struct state { unsigned before,number,after;void *image; };
static struct state state={0x11223344,0,0x55667788,0};
static int is_error(const void *p) { return (unsigned long)p>=(unsigned long)-4095; }
int init_module(void)
{
    void *duplicate;int error;
    error=alloc_chrdev_region(&state.number,0,1,"linuxdrv_namespace_fixture");
    if(error)return error;
    if(state.number!=(254U<<20) || state.before!=0x11223344 || state.after!=0x55667788)return -5;
    state.image=class_create("linuxdrv_namespace_fixture");
    if(!state.image || is_error(state.image))return -5;
    duplicate=class_create("linuxdrv_namespace_fixture");
    if((long)duplicate!=-17)return -5;
    error=fixture_namespace_view(&state);
    if(error)return error;
    return fixture_namespace_mode()==2 ? -5 : 0;
}
void cleanup_module(void)
{
    if(!fixture_namespace_mode()) {
        class_destroy(state.image);unregister_chrdev_region(state.number,1);
    }
    /* Cleanup must use retained native metadata, not these poisoned globals. */
    state.image=(void *)0xdead;state.number=0xdeadbeef;
    fixture_namespace_exit();
}
