/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target ELF with real relocated __param descriptors.
 */
static const char name[] __attribute__((used,section(".modinfo")))="name=linuxdrv_parameter_probe";
static const char license[] __attribute__((used,section(".modinfo")))="license=BSD";
static const char six_name[] __attribute__((used,section("__ksymtab_strings")))="parameter_six";
static const char six_namespace[] __attribute__((used,section("__ksymtab_strings")))="";
unsigned long parameter_six(unsigned long a,unsigned long b,unsigned long c,
    unsigned long d,unsigned long e,unsigned long f)
{ return a^(b*3)^(c*5)^(d*7)^(e*11)^(f*13); }
__asm__(".pushsection __ksymtab,\"a\"\n.balign 4\n"
    ".long parameter_six - .\n.long six_name - .\n.long six_namespace - .\n.popsection\n");
struct version { unsigned long crc;char name[56]; };
#define VERSION(s) {LDRV_ABI_CRC_##s,#s}
static const struct version versions[] __attribute__((used,section("__versions")))={
    VERSION(param_ops_bool),VERSION(param_ops_int),VERSION(param_ops_ushort),VERSION(param_ops_charp),
    {0x6b7d0011,"fixture_parameter_mode"},{0x6b7d0012,"fixture_parameter_event"}
};
struct parameter;
struct operations { unsigned flags;int (*set)(const char *,const struct parameter *);int (*get)(char *,const struct parameter *);void (*release)(void *); };
struct parameter { const char *name;void *module;const struct operations *ops;unsigned short perm;signed char level;unsigned char flags;void *argument; };
extern const struct operations param_ops_bool,param_ops_int,param_ops_ushort,param_ops_charp;
static unsigned char enabled;
static int index=-1;
static unsigned short mask=0xabcd;
static char *id="literal-default";
static const struct parameter parameters[] __attribute__((used,section("__param"),aligned(8)))={
    {"enabled",0,&param_ops_bool,0444,-1,0,&enabled},
    {"index",0,&param_ops_int,0444,-1,0,&index},
    {"vhci_port_mask",0,&param_ops_ushort,0444,-1,0,&mask},
    {"id",0,&param_ops_charp,0444,-1,0,&id}
};
_Static_assert(sizeof(struct parameter)==LDRV_ABI_PARAM_SIZE,"parameter descriptor");
extern int fixture_parameter_mode(void);
extern void fixture_parameter_event(unsigned,const char *);
static int equal(const char *a,const char *b)
{ while(*a && *a==*b) { a++;b++; }return *a==*b; }
int init_module(void)
{
    int mode=fixture_parameter_mode();
    fixture_parameter_event(1,id);
    if(mode==0) {
        if(enabled || index!=-1 || mask!=0xabcd || !equal(id,"literal-default"))return -22;
    } else {
        if(!enabled || index!=-17 || mask!=255 || !equal(id,mode==4 ? "literal-default" : "Apple T2"))return -22;
    }
    if(mode==3) { id=(void *)0xdeaddeadUL;return -5; }
    return 0;
}
void cleanup_module(void)
{
    fixture_parameter_event(2,0);
    id=(void *)0xdeaddeadUL;
}
