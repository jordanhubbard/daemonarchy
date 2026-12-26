/*- SPDX-License-Identifier: BSD-2-Clause
 * Sparse ID namespaces for the measured binary ABI. Linux xarray/IDA memory
 * never becomes a native LinuxKPI IDA. Fixed native chunks and spin locking
 * keep allocation, release and first-owner bookkeeping usable in IRQs.
 */
#include "../include/linuxdrv_core.h"
#include "linuxdrv_abi_6_12_6_x86_64.h"
#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/bitstring.h>
typedef bitstr_t word_t;
static struct mtx gate;
MTX_SYSINIT(linuxdrv_ida_gate,&gate,"linuxdrv IDA",MTX_SPIN);
static void lock(void) { mtx_lock_spin(&gate); }
static void unlock(void) { mtx_unlock_spin(&gate); }
#define REQUIRE(x) KASSERT((x),("linuxdrv IDA invariant: " #x))
#else
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
typedef uint64_t word_t;
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
#define REQUIRE(x) do { if(!(x))abort(); } while(0)
static void lock(void) { REQUIRE(!pthread_mutex_lock(&gate)); }
static void unlock(void) { REQUIRE(!pthread_mutex_unlock(&gate)); }
#endif
_Static_assert(sizeof(word_t)==8,"native bitmap word");
#define A(n) LDRV_ABI_##n
#define NS_LIMIT 128U
#define OWNER_LIMIT 128U
#define CHUNK_LIMIT 4096U
#define CHUNK_BITS 256U
#define GFP_ALLOWED (0xce0U|0x100U|0x2000U|0x10000U|0x4000U)
#define NONEMPTY ((uintptr_t)3)
struct ida_owner {
    struct linuxdrv_callback_ref *identity;
    struct linuxdrv_cleanup *cleanup;
    unsigned used,constructing;
};
struct ida_chunk {
    word_t bits[4];
    unsigned base,used;
    struct ida_chunk *next;
};
struct ida_namespace {
    uintptr_t key;
    struct ida_owner *owner;
    struct ida_chunk *chunks;
    unsigned ids;
};
static struct ida_owner owners[OWNER_LIMIT];
static struct ida_namespace spaces[NS_LIMIT];
static struct ida_chunk chunks[CHUNK_LIMIT],*free_chunks;
static unsigned ready,space_count,owner_count,id_count,operations,rejections;
static unsigned flags(void *object)
{ return __atomic_load_n((unsigned *)((char *)object+A(IDA_FLAGS)),__ATOMIC_ACQUIRE); }
static uintptr_t root(void *object)
{ return __atomic_load_n((uintptr_t *)((char *)object+A(IDA_HEAD)),__ATOMIC_ACQUIRE); }
static void set_root(void *object,uintptr_t value)
{ __atomic_store_n((uintptr_t *)((char *)object+A(IDA_HEAD)),value,__ATOMIC_RELEASE); }
static int object_valid(void *object)
{ return object && !((uintptr_t)object&7) && flags(object)==A(IDA_INIT_FLAGS); }
static struct ida_namespace *find(void *object)
{ unsigned i;for(i=0;i<NS_LIMIT;i++)if(spaces[i].key==(uintptr_t)object)return &spaces[i];return NULL; }
static int first_free(word_t *bits,unsigned start)
{
#ifdef _KERNEL
    int n;bit_ffc_at(bits,start,CHUNK_BITS,&n);return n;
#else
    unsigned i;
    for(i=start/64;i<4;i++) {
        uint64_t available=~bits[i];
        if(i==start/64)available&=UINT64_MAX<<(start%64);
        if(available)return (int)(i*64+__builtin_ctzll(available));
    }
    return -1;
#endif
}
static void bit_set_id(word_t *bits,unsigned n)
{
#ifdef _KERNEL
    bit_set(bits,n);
#else
    bits[n/64]|=1ULL<<(n%64);
#endif
}
static void bit_clear_id(word_t *bits,unsigned n)
{
#ifdef _KERNEL
    bit_clear(bits,n);
#else
    bits[n/64]&=~(1ULL<<(n%64));
#endif
}
static int bit_has_id(word_t *bits,unsigned n)
{
#ifdef _KERNEL
    return bit_test(bits,n)!=0;
#else
    return (bits[n/64]>>(n%64))&1;
#endif
}
static void drop_space(struct ida_namespace *s,int publish)
{
    struct ida_chunk *c;
    if(publish)set_root((void *)s->key,0);
    while((c=s->chunks)!=NULL) { s->chunks=c->next;c->next=free_chunks;free_chunks=c; }
    REQUIRE(id_count>=s->ids && space_count);
    id_count-=s->ids;space_count--;memset(s,0,sizeof(*s));
}
static void cleanup_owner(void *argument)
{
    struct ida_owner *o=argument;
    struct linuxdrv_cleanup *cleanup;
    unsigned i;
    lock();REQUIRE(o->used && !o->constructing);operations++;
    /* The allocation site can be in a library module while the IDA lives in
     * its consumer's heap. That heap may already be gone: never touch foreign
     * storage during fallback GC. Explicit free/destroy publishes emptiness. */
    for(i=0;i<NS_LIMIT;i++)if(spaces[i].key && spaces[i].owner==o)drop_space(&spaces[i],0);
    cleanup=o->cleanup;memset(o,0,sizeof(*o));owner_count--;unlock();
    linuxdrv_cleanup_put(cleanup);
    lock();operations--;unlock();
}
static int get_owner(struct linuxdrv_callback_ref *lease,struct ida_owner **result)
{
    struct ida_owner *o=NULL;
    unsigned i;
    int error;
    *result=NULL;if(!lease)return 0;
    lock();
    for(i=0;i<OWNER_LIMIT;i++)if(owners[i].used && owners[i].identity==lease) {
        *result=&owners[i];error=owners[i].constructing ? -12 : 0;unlock();return error;
    }
    for(i=0;i<OWNER_LIMIT;i++)if(!owners[i].used) { o=&owners[i];break; }
    if(!o) { unlock();return -12; }
    o->used=o->constructing=1;o->identity=lease;owner_count++;unlock();
    error=linuxdrv_callback_add_cleanup(lease,cleanup_owner,o,&o->cleanup);
    lock();
    if(error) { memset(o,0,sizeof(*o));owner_count--; }
    else { o->constructing=0;*result=o; }
    unlock();return error;
}
int linuxdrv_ida_runtime_init(void)
{
    unsigned i;
    lock();
    if(!ready) {
        REQUIRE(!space_count && !owner_count && !operations && !id_count);
        free_chunks=NULL;
        for(i=0;i<CHUNK_LIMIT;i++) { chunks[i].next=free_chunks;free_chunks=&chunks[i]; }
        ready=1;
    }
    unlock();return 0;
}
int linuxdrv_ida_runtime_fini(void)
{
    int error=0;
    lock();if(space_count || owner_count || operations || id_count)error=-16;else ready=0;unlock();return error;
}
int linuxdrv_ida_quiescent(void)
{ int q;lock();q=!space_count && !owner_count && !operations && !id_count;unlock();return q; }
unsigned linuxdrv_ida_count(void) { unsigned n;lock();n=space_count;unlock();return n; }
unsigned linuxdrv_ida_id_count(void) { unsigned n;lock();n=id_count;unlock();return n; }
unsigned linuxdrv_ida_rejections(void) { unsigned n;lock();n=rejections;unlock();return n; }
static int allocate_id(struct ida_namespace *s,unsigned min,unsigned max)
{
    struct ida_chunk **link=&s->chunks,*c;
    unsigned candidate=min,base;
    int bit;
    while(candidate<=max) {
        base=candidate&~(CHUNK_BITS-1);
        while(*link && (*link)->base<base)link=&(*link)->next;
        c=*link;
        if(!c || c->base!=base) {
            c=free_chunks;if(!c)return -12;
            free_chunks=c->next;memset(c,0,sizeof(*c));
            c->base=base;c->next=*link;*link=c;
        }
        bit=first_free(c->bits,candidate-base);
        if(bit>=0 && base+(unsigned)bit<=max) {
            bit_set_id(c->bits,(unsigned)bit);c->used++;s->ids++;id_count++;
            set_root((void *)s->key,NONEMPTY);return (int)(base+(unsigned)bit);
        }
        candidate=base+CHUNK_BITS;link=&c->next;
    }
    return -28;
}
int linuxdrv_ida_alloc_for(const void *site,void *object,unsigned min,unsigned max,unsigned gfp)
{
    struct linuxdrv_callback_ref *lease=NULL;
    struct ida_owner *owner=NULL;
    struct ida_namespace *s=NULL;
    unsigned i;
    int error;
    lock();
    if(!ready || !object_valid(object) || (gfp&~GFP_ALLOWED)) { rejections++;unlock();return -22; }
    if(max>INT_MAX)max=INT_MAX;
    if(min>max) { unlock();return -28; }
    operations++;unlock();
    error=linuxdrv_callback_acquire(site,&lease);
    if(error==LINUXDRV_ERR_NOENT)error=0;
    if(!error)error=get_owner(lease,&owner);
    lock();
    if(!error) {
        s=find(object);
        if(!object_valid(object) || (s ? root(object)!=NONEMPTY : root(object)!=0))error=-22;
        if(!error && !s) {
            for(i=0;i<NS_LIMIT && spaces[i].key;i++){}
            if(i==NS_LIMIT)error=-12;
            else { s=&spaces[i];s->key=(uintptr_t)object;s->owner=owner;space_count++; }
        }
        if(!error)error=allocate_id(s,min,max);
        if(s && !s->ids)drop_space(s,1);
    }
    if(error<0 && error!=-28)rejections++;
    unlock();linuxdrv_callback_release(lease);lock();operations--;unlock();return error;
}
__attribute__((noinline)) int linuxdrv_ida_alloc(void *object,unsigned min,unsigned max,unsigned gfp)
{ return linuxdrv_ida_alloc_for(__builtin_return_address(0),object,min,max,gfp); }
void linuxdrv_ida_free(void *object,unsigned id)
{
    struct ida_namespace *s;
    struct ida_chunk **link,*c;
    unsigned base=id&~(CHUNK_BITS-1),bit=id&(CHUNK_BITS-1);
    lock();s=object ? find(object) : NULL;
    if(!ready || !s || id>INT_MAX || !object_valid(object) || root(object)!=NONEMPTY) {
        rejections++;unlock();return;
    }
    for(link=&s->chunks;(c=*link)!=NULL && c->base<base;link=&c->next){}
    if(!c || c->base!=base || !bit_has_id(c->bits,bit)) { rejections++;unlock();return; }
    bit_clear_id(c->bits,bit);c->used--;s->ids--;id_count--;
    if(!c->used) { *link=c->next;c->next=free_chunks;free_chunks=c; }
    if(!s->ids)drop_space(s,1);
    unlock();
}
void linuxdrv_ida_destroy(void *object)
{
    struct ida_namespace *s;
    lock();
    if(!ready || !object_valid(object) || (root(object)!=0 && root(object)!=NONEMPTY)) {
        rejections++;unlock();return;
    }
    s=find(object);if(s)drop_space(s,1);else set_root(object,0);unlock();
}
