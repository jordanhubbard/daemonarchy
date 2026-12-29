/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux ELF. Sources cover tracked heap, module RO/RW and a
 * live foreign stack frame; no Linux implementation is embedded.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_usercopy_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=BSD";
struct version { unsigned long crc;char name[56]; };
#define VERSION(n) {LDRV_ABI_CRC_##n,#n}
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(__kmalloc_noprof),VERSION(kfree),VERSION(__check_object_size),VERSION(_copy_to_user)
};
extern void *__kmalloc_noprof(unsigned long,unsigned);
extern void kfree(const void *);
extern void __check_object_size(const void *,unsigned long,_Bool);
extern unsigned long _copy_to_user(void *,const void *,unsigned long);
static unsigned char *heap;
static unsigned char data[8193];
static const unsigned char readonly[8193]={[0]=0x52,[8192]=0xa7};
unsigned long fixture_copy_user(void *destination,unsigned long length,unsigned kind)
{
    unsigned char stack[128];const void *source;unsigned i;
    if(kind==0)source=heap;
    else if(kind==1)source=data;
    else if(kind==2)source=readonly;
    else if(kind==3) {
        if(length>sizeof(stack))return length;
        for(i=0;i<sizeof(stack);i++)stack[i]=(unsigned char)(i*3U+0x33U);
        source=stack;
    }else return length;
    __check_object_size(source,length,1);
    return _copy_to_user(destination,source,length);
}
void fixture_bad_span(unsigned kind)
{
    if(kind==1)__check_object_size(heap+8192,2,1);
    else if(kind==2)__check_object_size(readonly,1,0);
    else if(kind==3)__check_object_size((const void *)&fixture_copy_user,1,1);
}
int init_module(void)
{
    unsigned i;
    heap=__kmalloc_noprof(8193,0xcc0U);if(!heap)return -12;
    for(i=0;i<8193;i++) { heap[i]=(unsigned char)(i*17U+11U);data[i]=(unsigned char)(i*29U+7U); }
    return 0;
}
void cleanup_module(void) { kfree(heap);heap=0; }
static const char copy_name[] __attribute__((used,section("__ksymtab_strings")))="fixture_copy_user";
static const char bad_name[] __attribute__((used,section("__ksymtab_strings")))="fixture_bad_span";
static const char empty_namespace[] __attribute__((used,section("__ksymtab_strings")))="";
__asm__(".pushsection __ksymtab,\"a\"\n.balign 4\n"
    ".long fixture_copy_user - .\n.long copy_name - .\n.long empty_namespace - .\n"
    ".long fixture_bad_span - .\n.long bad_name - .\n.long empty_namespace - .\n.popsection\n");
