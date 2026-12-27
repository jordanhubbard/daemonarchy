/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target ELF: integer/list/string/MMIO and scalar parameter ABI.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_utility_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=BSD";
struct version { unsigned long crc;char name[56]; };
#define VERSION(s) { LDRV_ABI_CRC_##s, #s }
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(__msecs_to_jiffies),VERSION(kstrtoint),VERSION(strnlen),VERSION(memset_io),
    VERSION(__list_add_valid_or_report),VERSION(__list_del_entry_valid_or_report),
    VERSION(param_ops_bool),VERSION(param_ops_int),VERSION(param_ops_ushort),
    VERSION(BUG_func),VERSION(__fortify_panic),VERSION(dump_stack),VERSION(__warn_printk),
    VERSION(_dev_err),VERSION(_dev_warn),VERSION(_dev_notice),VERSION(_dev_info),
    {0x6b790007,"fixture_utility_mode"}
};
struct link { struct link *next,*previous; };
extern unsigned long __msecs_to_jiffies(unsigned);
extern void BUG_func(void) __attribute__((noreturn));
extern void __fortify_panic(unsigned char,unsigned long,unsigned long) __attribute__((noreturn));
extern void dump_stack(void),__warn_printk(const char *,...);
extern void _dev_err(const void *,const char *,...),_dev_warn(const void *,const char *,...);
extern void _dev_notice(const void *,const char *,...),_dev_info(const void *,const char *,...);
extern int kstrtoint(const char *,unsigned,int *),fixture_utility_mode(void);
extern unsigned long strnlen(const char *,unsigned long);
extern void memset_io(volatile void *,int,unsigned long);
extern _Bool __list_add_valid_or_report(struct link *,struct link *,struct link *);
extern _Bool __list_del_entry_valid_or_report(struct link *);
struct parameter;
struct parameter_ops {
    unsigned flags;
    int (*set)(const char *,const struct parameter *);
    int (*get)(char *,const struct parameter *);
    void (*release)(void *);
};
struct parameter {
    const char *name;
    void *module;
    const struct parameter_ops *ops;
    unsigned short permissions;
    signed char level;
    unsigned char flags;
    void *argument;
};
extern const struct parameter_ops param_ops_bool,param_ops_int,param_ops_ushort;
_Static_assert(sizeof(struct parameter_ops)==LDRV_ABI_PARAM_OPS_SIZE,"foreign parameter table");
_Static_assert(sizeof(struct parameter)==LDRV_ABI_PARAM_SIZE,"foreign parameter descriptor");
static int scalar_parameters(void)
{
    struct parameter p={.name="vhci_port_mask",.permissions=0444,.level=-1};
    struct {unsigned short before,value,after;} mask={0xa55a,0,0x5aa5};
    struct {unsigned char before,value,after;} boolean={0xa5,0,0x5a};
    char buffer[32];int index=9;
    p.argument=&mask.value;
    if(param_ops_ushort.flags || param_ops_ushort.release)return -22;
    if(param_ops_ushort.set("0xffff\n",&p) || mask.value!=65535)return -22;
    if(param_ops_ushort.set("65536",&p)!=-34 || mask.value!=65535)return -22;
    if(param_ops_ushort.set("-0",&p)!=-22 || mask.value!=65535)return -22;
    if(param_ops_ushort.get(buffer,&p)!=6 || buffer[0]!='6' || buffer[4]!='5' || buffer[5]!='\n' || buffer[6])return -22;
    if(mask.before!=0xa55a || mask.after!=0x5aa5)return -22;
    p.argument=&index;
    if(param_ops_int.set("-0x80000000",&p) || index!=(-2147483647-1))return -22;
    if(param_ops_int.set("2147483648!",&p)!=-22 || index!=(-2147483647-1))return -22;
    if(param_ops_int.get(buffer,&p)!=12 || buffer[0]!='-' || buffer[10]!='8' || buffer[11]!='\n' || buffer[12])return -22;
    p.argument=&boolean.value;
    if(param_ops_bool.flags!=1 || param_ops_bool.release)return -22;
    if(param_ops_bool.set((void *)0,&p) || boolean.value!=1)return -22;
    if(param_ops_bool.get(buffer,&p)!=2 || buffer[0]!='Y' || buffer[1]!='\n' || buffer[2])return -22;
    if(param_ops_bool.set("off",&p) || boolean.value)return -22;
    if(param_ops_bool.set("enabled",&p)!=-22 || boolean.value)return -22;
    if(boolean.before!=0xa5 || boolean.after!=0x5a)return -22;
    return 0;
}
/* Each call enters a separate, previously unexecuted page while IRQs are
 * masked. Wired allocation alone must not defer executable PTE permissions. */
static __attribute__((noinline,aligned(4096))) int cold0(int x)
{ __asm__ __volatile__("" : "+r"(x) :: "memory");return x+1; }
static __attribute__((noinline,aligned(4096))) int cold1(int x)
{ __asm__ __volatile__("" : "+r"(x) :: "memory");return x+1; }
static __attribute__((noinline,aligned(4096))) int cold2(int x)
{ __asm__ __volatile__("" : "+r"(x) :: "memory");return x+1; }
int init_module(void)
{
    struct link head={&head,&head},node={&head,&head};
    volatile unsigned char bytes[9];int value=19,mode=fixture_utility_mode();unsigned i;
    if(mode==3)BUG_func();
    if(mode==4)__fortify_panic(255,0x100000001UL,0x200000003UL);
    __warn_printk("foreign warning %u\n",7U);
    _dev_err((void *)0,"foreign error %d\n",-5);
    _dev_warn((void *)0,"foreign warning\n");
    _dev_notice((void *)0,"foreign notice\n");
    _dev_info((void *)0,"foreign info %lld\n",-19LL);
    dump_stack();
    if(cold2(cold1(cold0(7)))!=10)return -22;
    if(scalar_parameters())return -22;
    if(mode==1)head.previous=0;
    if(!__list_add_valid_or_report(&node,&head,&head))return -22;
    if(head.next!=&head || head.previous!=&head)return -22;
    head.next=head.previous=&node;
    if(mode==2)node.next=(void *)0xdead000000000100UL;
    if(!__list_del_entry_valid_or_report(&node))return -22;
    if(node.next!=&head || node.previous!=&head)return -22;
    if(__msecs_to_jiffies(5)!=2 || __msecs_to_jiffies(0x80000000U)!=0x3ffffffffffffffeUL)return -22;
    if(kstrtoint("-0x80000000\n",0,&value) || value!=(-2147483647-1))return -22;
    if(kstrtoint("2147483648",10,&value)!=-34 || value!=(-2147483647-1))return -22;
    if(kstrtoint("2147483648!",10,&value)!=-22 || value!=(-2147483647-1))return -22;
    if(strnlen("abcdef",3)!=3 || strnlen("abc\0z",5)!=3)return -22;
    memset_io(bytes,0x1a5,sizeof(bytes));
    for(i=0;i<sizeof(bytes);i++)if(bytes[i]!=0xa5)return -22;
    return 0;
}
void cleanup_module(void) {}
