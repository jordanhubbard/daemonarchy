/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target device ABI fixture. No hardware operations.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_device_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc;char name[56]; };
#define VERSION(n) {LDRV_ABI_CRC_##n,#n}
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(alloc_chrdev_region),VERSION(unregister_chrdev_region),VERSION(class_create),VERSION(class_destroy),
    VERSION(device_create),VERSION(device_destroy),VERSION(get_device),VERSION(put_device),
    {0x7b7c0001,"fixture_device_mode"},{0x7b7c0002,"fixture_device_view"},
    {0x7b7c0003,"fixture_device_exit"},{0x7b7c0004,"fixture_device_parent"}
};
extern int alloc_chrdev_region(unsigned *,unsigned,unsigned,const char *);
extern void unregister_chrdev_region(unsigned,unsigned),class_destroy(const void *);
extern void *class_create(const char *),*device_create(const void *,void *,unsigned,void *,const char *,...);
extern void device_destroy(const void *,unsigned),put_device(void *);
extern void *get_device(void *);
extern int fixture_device_mode(void),fixture_device_view(void *);
extern void fixture_device_exit(void);
extern void *fixture_device_parent(void);
struct state { void *class_image,*root,*child;unsigned number,guard; };
static struct state state={0,0,0,0,0x55667788};
static int bad(const void *p) { return !p || (unsigned long)p>=(unsigned long)-4095; }
int init_module(void)
{
    int error=alloc_chrdev_region(&state.number,0,2,"linuxdrv_device_fixture");
    if(error)return error;
    state.class_image=class_create("linuxdrv_device_fixture");if(bad(state.class_image))return -5;
    state.root=device_create(state.class_image,fixture_device_parent(),state.number,&state,"linuxdrv_fixture_%s","root");
    if(bad(state.root))return -5;
    state.child=device_create(state.class_image,state.root,state.number+1,0,"linuxdrv_fixture_child");
    if(bad(state.child) || state.guard!=0x55667788)return -5;
    if(get_device(state.root)!=state.root)return -5;put_device(state.root);
    error=fixture_device_view(&state);if(error)return error;
    return fixture_device_mode()==2 ? -5 : 0;
}
void cleanup_module(void)
{
    if(!fixture_device_mode()) {
        device_destroy(state.class_image,state.number+1);device_destroy(state.class_image,state.number);
        class_destroy(state.class_image);unregister_chrdev_region(state.number,2);
    }
    state.root=(void *)0xdead;state.child=(void *)0xbeef;state.class_image=0;state.number=0xdeadbeef;
    fixture_device_exit();
}
