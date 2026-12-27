/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target ELF: selected integer/list/string/MMIO call ABI.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_utility_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=BSD";
struct version { unsigned long crc;char name[56]; };
#define VERSION(s) { LDRV_ABI_CRC_##s, #s }
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(__msecs_to_jiffies),VERSION(kstrtoint),VERSION(strnlen),VERSION(memset_io),
    VERSION(__list_add_valid_or_report),VERSION(__list_del_entry_valid_or_report),
    {0x6b790007,"fixture_utility_mode"}
};
struct link { struct link *next,*previous; };
extern unsigned long __msecs_to_jiffies(unsigned);
extern int kstrtoint(const char *,unsigned,int *),fixture_utility_mode(void);
extern unsigned long strnlen(const char *,unsigned long);
extern void memset_io(volatile void *,int,unsigned long);
extern _Bool __list_add_valid_or_report(struct link *,struct link *,struct link *);
extern _Bool __list_del_entry_valid_or_report(struct link *);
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
    if(cold2(cold1(cold0(7)))!=10)return -22;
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
