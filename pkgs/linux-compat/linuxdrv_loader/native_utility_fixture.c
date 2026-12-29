/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target ELF: integer/list/string/MMIO and scalar parameter ABI.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_utility_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=Dual BSD/GPL";
struct version { unsigned long crc;char name[56]; };
#define VERSION(s) { LDRV_ABI_CRC_##s, #s }
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(__msecs_to_jiffies),VERSION(kstrtoint),VERSION(strnlen),VERSION(memset_io),
    VERSION(__list_add_valid_or_report),VERSION(__list_del_entry_valid_or_report),
    VERSION(param_ops_bool),VERSION(param_ops_int),VERSION(param_ops_ushort),
    VERSION(BUG_func),VERSION(__fortify_panic),VERSION(dump_stack),VERSION(__warn_printk),
    VERSION(_dev_err),VERSION(_dev_warn),VERSION(_dev_notice),VERSION(_dev_info),
    VERSION(___ratelimit),VERSION(jiffies),VERSION(dev_driver_string),
    VERSION(memcpy),VERSION(memset),VERSION(strcmp),VERSION(strncpy),VERSION(snprintf),VERSION(ktime_get),VERSION(usleep_range_state),
    VERSION(boot_cpu_data),{0x6b790009,"fixture_cpu_family_witness"},
    VERSION(pv_ops),{0x6b790008,"fixture_pv_witness"},
    VERSION(cachemode2protval),VERSION(pgprot_writecombine),
    VERSION(__dynamic_pr_debug),VERSION(__dynamic_dev_dbg),
    {0x6b790007,"fixture_utility_mode"}
};
extern void *memcpy(void *,const void *,unsigned long),*memset(void *,int,unsigned long);
extern int strcmp(const char *,const char *),snprintf(char *,unsigned long,const char *,...);
extern char *strncpy(char *,const char *,unsigned long);
extern long long ktime_get(void);
extern void usleep_range_state(unsigned long,unsigned long,unsigned int);
/* Deliberately use the foreign one-member struct return/argument ABI. */
struct protection { unsigned long pgprot; };
extern unsigned long cachemode2protval(unsigned);
extern struct protection pgprot_writecombine(struct protection);
static int cache_protections(void)
{
    const unsigned long modes[6]={0,8,16,24,152,136};
    for(unsigned i=0;i<6;i++)if(cachemode2protval(i)!=modes[i])return -22;
    for(unsigned i=0;i<8;i++) {
        struct protection p={0x8000123400000007UL|((unsigned long)(i&3)<<3)|((unsigned long)(i&4)<<5)};
        struct protection wc=pgprot_writecombine(p);
        if(wc.pgprot!=(p.pgprot|8UL) || pgprot_writecombine(wc).pgprot!=wc.pgprot)return -22;
    }
    return 0;
}
extern int fixture_pv_witness(unsigned);
static unsigned long pv_saved_flags(void)
{
    return ((unsigned long (*)(void))pv_ops[30])();
}
int fixture_pv_irq(void)
{
    unsigned long outer,inner;int error;
    if(fixture_pv_witness(0))return -22;
    outer=pv_saved_flags();
    if(!(outer&0x200) || linuxdrv_pv_check_registers(30))return -22;
    if(linuxdrv_pv_check_registers(31))return -22;
    error=fixture_pv_witness(1);
    inner=pv_saved_flags();
    if(inner&0x200 || linuxdrv_pv_check_registers(30) || linuxdrv_pv_check_registers(31) || fixture_pv_witness(2))error=-22;
    /* Restore only the flag that save_fl defines, as Linux does. */
    if(inner&0x200)((void (*)(void))pv_ops[32])();
    if(linuxdrv_pv_check_registers(32))error=-22;
    if(fixture_pv_witness(3) || linuxdrv_pv_check_registers(32))error=-22;
    return error;
}
static const char pv_name[] __attribute__((used,section("__ksymtab_strings")))="fixture_pv_irq";
static const char pv_namespace[] __attribute__((used,section("__ksymtab_strings")))="";
__asm__(".pushsection __ksymtab,\"a\"\n.balign 4\n"
    ".long fixture_pv_irq - .\n.long pv_name - .\n.long pv_namespace - .\n.popsection\n");
extern int fixture_cpu_family_witness(unsigned);
extern unsigned fixture_cpu_family_class(void);
__asm__(".text\n.globl fixture_cpu_family_class\n.type fixture_cpu_family_class,@function\n"
    "fixture_cpu_family_class:\n endbr64\n cmpb $3,boot_cpu_data+1(%rip)\n seta %al\n movzbl %al,%eax\n ret\n int3\n"
    ".size fixture_cpu_family_class,.-fixture_cpu_family_class\n");
int fixture_sleep(void)
{
    long long before=ktime_get();
    usleep_range_state(5000,10000,2);
    if(ktime_get()-before<5000000)return -22;
    usleep_range_state(0,0,2);
    return 0;
}
static const char sleep_name[] __attribute__((used,section("__ksymtab_strings")))="fixture_sleep";
static const char sleep_namespace[] __attribute__((used,section("__ksymtab_strings")))="";
__asm__(".pushsection __ksymtab,\"a\"\n.balign 4\n"
    ".long fixture_sleep - .\n.long sleep_name - .\n.long sleep_namespace - .\n.popsection\n");
static int scalar_helpers(void)
{
    char bytes[20],text[32],high[]={(char)0x80,0},low[]={0x7f,0};unsigned i;
    long long before=ktime_get();
    if(before<0 || ktime_get()<before)return -22;
    if(memset(bytes,0x1a5,sizeof(bytes))!=bytes)return -22;
    for(i=0;i<sizeof(bytes);i++)if((unsigned char)bytes[i]!=0xa5)return -22;
    if(memcpy(bytes+1,"abcdefghijklmnopq",17)!=bytes+1)return -22;
    if((unsigned char)bytes[0]!=0xa5 || (unsigned char)bytes[18]!=0xa5)return -22;
    for(i=0;i<17;i++)if(bytes[i+1]!=(char)('a'+i))return -22;
    if(strncpy(bytes+1,"xy",17)!=bytes+1 || bytes[1]!='x' || bytes[2]!='y')return -22;
    for(i=3;i<18;i++)if(bytes[i])return -22;
    if(strncpy(bytes+1,"abcdefghijklmnopqr",17)!=bytes+1 || bytes[17]!='q')return -22;
    bytes[17]=0;
    if(strcmp(bytes+1,"abcdefghijklmnop") || strcmp(high,low)<=0 || strcmp(low,high)>=0)return -22;
    if(memcpy(bytes+20,bytes+20,0)!=bytes+20 || memset(bytes+20,0,0)!=bytes+20 ||
        strncpy(bytes+20,bytes+20,0)!=bytes+20)return -22;
    if(snprintf((void *)0,0,"VHC1-%i-%02x",-1,0x81)!=10)return -22;
    if(snprintf(text,5,"123456789")!=9 || strcmp(text,"1234"))return -22;
    if(snprintf(text,sizeof(text),"AppleT2x%d",2)!=9 || strcmp(text,"AppleT2x2"))return -22;
    if(snprintf(text,sizeof(text),"a%cb",0)!=3 || text[0]!='a' || text[1] || text[2]!='b' || text[3])return -22;
    { int target=1234;
      if(snprintf(text,sizeof(text),"%n",&target)!=-22 || target!=1234 || text[0])return -22;
    }
    return 0;
}
struct link { struct link *next,*previous; };
extern unsigned long __msecs_to_jiffies(unsigned);
extern void BUG_func(void) __attribute__((noreturn));
extern void __fortify_panic(unsigned char,unsigned long,unsigned long) __attribute__((noreturn));
extern void dump_stack(void),__warn_printk(const char *,...);
extern void _dev_err(const void *,const char *,...),_dev_warn(const void *,const char *,...);
extern void _dev_notice(const void *,const char *,...),_dev_info(const void *,const char *,...);
extern int ___ratelimit(void *,const char *);
extern unsigned long jiffies;
extern const char *dev_driver_string(const void *);
extern void __dynamic_pr_debug(void *,const char *,...),__dynamic_dev_dbg(void *,const void *,const char *,...);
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
static _Alignas(8) unsigned char rate_state[LDRV_ABI_RATELIMIT_SIZE];
static _Alignas(8) unsigned char debug_descriptor[LDRV_ABI_DDEBUG_SIZE],debug_device[LDRV_ABI_DEVICE_SIZE];
static void put_pointer(void *image,unsigned offset,const void *value)
{ *(const void **)((char *)image+offset)=value; }
static int *rate_field(unsigned offset) { return (int *)(rate_state+offset); }
static void age_rate_window(void)
{
    unsigned long start=jiffies-15001UL;
    if(!start)--start;
    *(unsigned long *)(rate_state+LDRV_ABI_RATELIMIT_BEGIN)=start;
}
static int diagnostics(void)
{
    *rate_field(0)=1;
    if(!___ratelimit(rate_state,"disabled"))return -22;
    *rate_field(LDRV_ABI_RATELIMIT_INTERVAL)=15000;
    *rate_field(LDRV_ABI_RATELIMIT_BURST)=2;
    if(___ratelimit(rate_state,"busy") || *rate_field(0)!=1)return -22;
    *rate_field(0)=0;
    if(!___ratelimit(rate_state,"burst") || !___ratelimit(rate_state,"burst") || ___ratelimit(rate_state,"burst"))return -22;
    if(*rate_field(LDRV_ABI_RATELIMIT_PRINTED)!=2 || *rate_field(LDRV_ABI_RATELIMIT_MISSED)!=1)return -22;
    age_rate_window();*rate_field(LDRV_ABI_RATELIMIT_FLAGS)=1;
    if(!___ratelimit(rate_state,"release") || *rate_field(LDRV_ABI_RATELIMIT_PRINTED)!=1 || *rate_field(LDRV_ABI_RATELIMIT_MISSED)!=1)return -22;
    age_rate_window();*rate_field(LDRV_ABI_RATELIMIT_FLAGS)=0;
    if(!___ratelimit(rate_state,"foreign window") || *rate_field(LDRV_ABI_RATELIMIT_MISSED))return -22;
    *rate_field(LDRV_ABI_RATELIMIT_BURST)=0;
    if(___ratelimit(rate_state,"zero") || *rate_field(LDRV_ABI_RATELIMIT_MISSED)!=1)return -22;
    *rate_field(LDRV_ABI_RATELIMIT_MISSED)=2147483647;
    if(___ratelimit(rate_state,"saturated") || *rate_field(LDRV_ABI_RATELIMIT_MISSED)!=2147483647)return -22;
    if(dev_driver_string(debug_device)[0])return -22;
    put_pointer(debug_descriptor,LDRV_ABI_DDEBUG_MODNAME,"foreign module");
    put_pointer(debug_descriptor,LDRV_ABI_DDEBUG_FUNCTION,"foreign function");
    put_pointer(debug_descriptor,LDRV_ABI_DDEBUG_FILENAME,"foreign%n.c");
    *(unsigned *)(debug_descriptor+LDRV_ABI_DDEBUG_LINE_WORD)=0xffffffU;
    debug_descriptor[LDRV_ABI_DDEBUG_FLAGS]=47;
    put_pointer(debug_device,LDRV_ABI_DEVICE_KOBJECT_NAME,"foreign debug device");
    __dynamic_pr_debug(debug_descriptor,"value %u\n",17U);
    __dynamic_dev_dbg(debug_descriptor,debug_device,"value %d\n",-19);
    return 0;
}
int init_module(void)
{
    struct link head={&head,&head},node={&head,&head};
    volatile unsigned char bytes[9];int value=19,mode=fixture_utility_mode();unsigned i;
    if(mode==7)((void (*)(void))pv_ops[32])();
    if(mode==8)((void (*)(void))pv_ops[0])();
    if(mode==6)(void)cachemode2protval(6);
    if(mode==5)usleep_range_state(5000,10000,2);
    if(mode==3)BUG_func();
    if(mode==4)__fortify_panic(255,0x100000001UL,0x200000003UL);
    if(fixture_cpu_family_witness(fixture_cpu_family_class()))return -22;
    if((pv_saved_flags()&0x200) || linuxdrv_pv_check_registers(30) || linuxdrv_pv_check_registers(31) || fixture_pv_witness(4))return -22;
    if(cache_protections() || scalar_helpers() || diagnostics())return -22;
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
