/*- SPDX-License-Identifier: BSD-2-Clause
 * Freestanding Linux ELF fixture. It accesses no hardware and imports nothing.
 */
static const char name[] __attribute__((used, section(".modinfo"))) =
#ifdef LINUXDRV_SYNC_FIXTURE
    "name=linuxdrv_sync_probe";
#else
    "name=linuxdrv_allocator_probe";
#endif
static const char license[] __attribute__((used, section(".modinfo"))) =
    "license=BSD";
const char linuxdrv_fixture_marker[] = "T2 allocator probe";
static volatile unsigned long state;

#ifdef LINUXDRV_SYNC_FIXTURE
#ifndef LINUXDRV_ABI_6_12_6_X86_64_H
#include "linuxdrv_abi_6_12_6_x86_64.h"
#endif
extern void __mutex_init(void *, const char *, void *);
extern void mutex_lock(void *);
extern void mutex_unlock(void *);
extern int mutex_trylock(void *);
extern void __init_swait_queue_head(void *, const char *, void *);
extern void complete(void *);
extern void complete_all(void *);
extern void wait_for_completion(void *);
extern unsigned long wait_for_completion_timeout(void *, unsigned long);
extern int try_wait_for_completion(void *);
extern void _raw_spin_lock(void *);
extern void _raw_spin_unlock(void *);
extern unsigned long _raw_spin_lock_irqsave(void *);
extern void _raw_spin_unlock_irqrestore(void *, unsigned long);
extern void __init_waitqueue_head(void *,const char *,void *);
extern void init_wait_entry(void *,int);
extern long prepare_to_wait_event(void *,void *,int);
extern void finish_wait(void *,void *);
extern int __wake_up(void *,unsigned,int,void *);
extern long schedule_timeout(long);
extern void schedule(void);
extern int fixture_wait_arm(void *,void *);
extern int init_srcu_struct(void *),__srcu_read_lock(void *);
extern void __srcu_read_unlock(void *,int),synchronize_srcu(void *),cleanup_srcu_struct(void *);
extern int ida_alloc_range(void *,unsigned,unsigned,unsigned);
extern void ida_free(void *,unsigned),ida_destroy(void *);
struct version { unsigned long crc; char name[56]; };
#define VERSION(n) { LDRV_ABI_CRC_##n, #n }
static const struct version versions[] __attribute__((used, section("__versions"))) = {
    VERSION(__mutex_init), VERSION(mutex_lock), VERSION(mutex_unlock), VERSION(mutex_trylock),
    VERSION(__init_swait_queue_head), VERSION(complete), VERSION(complete_all),
    VERSION(wait_for_completion), VERSION(wait_for_completion_timeout), VERSION(try_wait_for_completion),
    VERSION(_raw_spin_lock), VERSION(_raw_spin_unlock), VERSION(_raw_spin_lock_irqsave),
    VERSION(_raw_spin_unlock_irqrestore),
    VERSION(__init_waitqueue_head),VERSION(init_wait_entry),VERSION(prepare_to_wait_event),
    VERSION(finish_wait),VERSION(__wake_up),VERSION(schedule),VERSION(schedule_timeout),
    {0x6b790001,"fixture_wait_arm"},
    VERSION(ida_alloc_range),VERSION(ida_free),VERSION(ida_destroy),
    VERSION(init_srcu_struct),VERSION(__srcu_read_lock),VERSION(__srcu_read_unlock),
    VERSION(synchronize_srcu),VERSION(cleanup_srcu_struct)
};
static _Alignas(8) unsigned char mutex_object[LDRV_ABI_MUTEX_SIZE];
static _Alignas(8) unsigned char completion_object[LDRV_ABI_COMPLETION_SIZE];
static unsigned spin_word;
static _Alignas(8) unsigned char ida_object[LDRV_ABI_IDA_SIZE],ida_orphan[LDRV_ABI_IDA_SIZE];
static _Alignas(8) unsigned char srcu_object[LDRV_ABI_SRCU_SIZE],srcu_orphan[LDRV_ABI_SRCU_SIZE];
static int test_srcu(void)
{
    unsigned long flags;int a,b;
    if(init_srcu_struct(srcu_object))return -22;
    flags=_raw_spin_lock_irqsave(&spin_word);
    a=__srcu_read_lock(srcu_object);b=__srcu_read_lock(srcu_object);
    __srcu_read_unlock(srcu_object,a);__srcu_read_unlock(srcu_object,b);
    _raw_spin_unlock_irqrestore(&spin_word,flags);
    if(a!=0 || b!=0)return -22;
    synchronize_srcu(srcu_object);cleanup_srcu_struct(srcu_object);
    /* Leave idle native metadata for the foreign owner's post-exit GC. */
    return init_srcu_struct(srcu_orphan);
}
static int test_ida(void)
{
    unsigned long flags;int a,b,error=0;
    *(unsigned *)(ida_object+LDRV_ABI_IDA_FLAGS)=LDRV_ABI_IDA_INIT_FLAGS;
    /* First use, including cleanup-owner registration, occurs under IRQ
     * masking. Neither ID metadata nor its allocator may sleep/allocate. */
    flags=_raw_spin_lock_irqsave(&spin_word);
    a=ida_alloc_range(ida_object,1,2,0x820);b=ida_alloc_range(ida_object,1,2,0x820);
    if(a!=1 || b!=2 || ida_alloc_range(ida_object,1,2,0x820)!=-28)error=-22;
    ida_free(ida_object,1);
    if(ida_alloc_range(ida_object,1,1,0x820)!=1)error=-22;
    ida_destroy(ida_object);
    if(*(unsigned long *)(ida_object+LDRV_ABI_IDA_HEAD))error=-22;
    _raw_spin_unlock_irqrestore(&spin_word,flags);
    if(error)return error;
    if(ida_alloc_range(ida_object,0x7fffffffU,~0U,0xcc0)!=0x7fffffff)return -22;
    ida_free(ida_object,0x7fffffffU);
    if(*(unsigned long *)(ida_object+LDRV_ABI_IDA_HEAD))return -22;
    *(unsigned *)(ida_orphan+LDRV_ABI_IDA_FLAGS)=LDRV_ABI_IDA_INIT_FLAGS;
    /* Leave a pure software namespace for post-exit fallback cleanup. */
    return ida_alloc_range(ida_orphan,3,3,0xcc0)==3 ? 0 : -22;
}
static _Alignas(8) unsigned char wait_head[LDRV_ABI_WAIT_HEAD_SIZE];
static unsigned wait_condition;
static int test_wait(void)
{
    _Alignas(8) unsigned char entry[LDRV_ABI_WAIT_ENTRY_SIZE];
    unsigned long flags;long timeout=250;int error=0;
    __init_waitqueue_head(wait_head,"foreign wait",(void *)0);init_wait_entry(entry,0);
    if(prepare_to_wait_event(wait_head,entry,2))return -22;
    if(*(void **)(wait_head+LDRV_ABI_WAIT_HEAD_LIST)==wait_head+LDRV_ABI_WAIT_HEAD_LIST)error=-22;
    flags=_raw_spin_lock_irqsave(&spin_word);
    if(__wake_up(wait_head,3,1,(void *)0))error=-22;
    if(schedule_timeout(1)!=0)error=-22; /* Must reject sleep with IF masked. */
    _raw_spin_unlock_irqrestore(&spin_word,flags);
    schedule(); /* Wake-before-sleep must not be lost. */
    finish_wait(wait_head,entry);
    if(error)return error;
    if(*(void **)(wait_head+LDRV_ABI_WAIT_HEAD_LIST)!=wait_head+LDRV_ABI_WAIT_HEAD_LIST)return -22;
    if(prepare_to_wait_event(wait_head,entry,2))return -22;
    if(schedule_timeout(1)!=0)error=-22;
    finish_wait(wait_head,entry);if(error)return error;
    if(prepare_to_wait_event(wait_head,entry,2))return -22;
    if(fixture_wait_arm(wait_head,&wait_condition))error=-22;
    while(!error) {
        if(prepare_to_wait_event(wait_head,entry,2)) { error=-22;break; }
        if(__atomic_load_n(&wait_condition,__ATOMIC_ACQUIRE))break;
        timeout=schedule_timeout(timeout);if(!timeout)error=-110;
    }
    finish_wait(wait_head,entry);if(error)return error;
    __atomic_store_n(&wait_condition,0,__ATOMIC_RELEASE);
    if(prepare_to_wait_event(wait_head,entry,2))return -22;
    if(fixture_wait_arm(wait_head,&wait_condition))error=-22;
    while(!error) {
        if(prepare_to_wait_event(wait_head,entry,2)) { error=-22;break; }
        if(__atomic_load_n(&wait_condition,__ATOMIC_ACQUIRE))break;
        schedule();
    }
    finish_wait(wait_head,entry);return error;
}
static int test_sync(void)
{
    unsigned long flags;
    if(test_ida() || test_srcu())return -22;
    __mutex_init(mutex_object, "foreign fixture", (void *)0);
    mutex_lock(mutex_object);
    if (mutex_trylock(mutex_object)) return -22;
    mutex_unlock(mutex_object);
    if (!mutex_trylock(mutex_object)) return -22;
    mutex_unlock(mutex_object);
    *(unsigned *)completion_object = 0;
    __init_swait_queue_head(completion_object + LDRV_ABI_COMPLETION_WAIT, "foreign", (void *)0);
    complete(completion_object);
    if (wait_for_completion_timeout(completion_object, 0) != 1) return -22;
    if (try_wait_for_completion(completion_object)) return -22;
    complete_all(completion_object);
    if (!try_wait_for_completion(completion_object) || !try_wait_for_completion(completion_object)) return -22;
    *(unsigned *)completion_object = 0;
    if (wait_for_completion_timeout(completion_object, 1) != 0) return -22;
    complete(completion_object); wait_for_completion(completion_object);
    _raw_spin_lock(&spin_word); _raw_spin_unlock(&spin_word);
    flags = _raw_spin_lock_irqsave(&spin_word);
    _raw_spin_unlock_irqrestore(&spin_word, flags);
    return spin_word ? -22 : test_wait();
}
#endif

static __attribute__((noinline)) const char *
marker_address(void)
{
    const char *address;
    /* Deliberately require the signed absolute relocation used by real Linux
     * kernel-model objects, rather than only position-independent references. */
    __asm__ volatile("movq $linuxdrv_fixture_marker, %0" : "=r"(address));
    return address;
}

int
init_module(void)
{
    if (marker_address()[0] != 'T' || state != 0)
        return -22;
#ifdef LINUXDRV_SYNC_FIXTURE
    if (test_sync() != 0) return -22;
#endif
    state = 42;
    return 0;
}

void
cleanup_module(void)
{
    state = 0;
}
