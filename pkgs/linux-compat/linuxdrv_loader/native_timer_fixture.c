/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target fixture; no hardware access or Linux source.
 */
static const char name[] __attribute__((used, section(".modinfo"))) = "name=linuxdrv_timer_probe";
static const char license[] __attribute__((used, section(".modinfo"))) = "license=Dual BSD/GPL";
struct version { unsigned long crc; char name[56]; };
#define VERSION(n) { LDRV_ABI_CRC_##n, #n }
static const struct version versions[] __attribute__((used, section("__versions"))) = {
    VERSION(init_timer_key), VERSION(mod_timer), VERSION(timer_delete),
    VERSION(timer_delete_sync), VERSION(timer_shutdown_sync), VERSION(jiffies),
    VERSION(__init_swait_queue_head), VERSION(complete), VERSION(wait_for_completion_timeout),
    VERSION(hrtimer_init),VERSION(hrtimer_start_range_ns),VERSION(hrtimer_cancel),
    {0x6b790002,"fixture_hrtime_ns"},{0x6b790003,"fixture_publish_timers"}
};
extern volatile unsigned long jiffies;
extern void init_timer_key(void *, void *, unsigned, const char *, void *);
extern int mod_timer(void *, unsigned long);
extern int timer_delete(void *);
extern int timer_delete_sync(void *);
extern int timer_shutdown_sync(void *);
extern void __init_swait_queue_head(void *, const char *, void *);
extern void complete(void *);
extern unsigned long wait_for_completion_timeout(void *, unsigned long);
extern void hrtimer_init(void *,int,int);
extern void hrtimer_start_range_ns(void *,long long,unsigned long long,int);
extern int hrtimer_cancel(void *);
extern long long fixture_hrtime_ns(void);
extern int fixture_publish_timers(void *,void *,unsigned long long,unsigned long long);
static _Alignas(8) unsigned char hr_object[LDRV_ABI_HRTIMER_SIZE];
static unsigned hr_calls,hr_mode,hr_failed;
static long long hr_armed;
static unsigned long long hr_min=~0ULL,hr_max;
static _Alignas(8) unsigned char timer_object[LDRV_ABI_TIMER_SIZE] __attribute__((used));
static _Alignas(8) unsigned char completion_object[LDRV_ABI_COMPLETION_SIZE];
static unsigned calls, clock_failed;
static void callback(void *object)
{
    if (++calls == 1) {
        unsigned long before = jiffies;
        /* The hardclock-backed clock must advance while this soft callback is
         * executing. Run in the disposable guest before physical qualification. */
        unsigned limit = 10000000;
        while (jiffies == before && --limit) __asm__ volatile("pause");
        if (!limit) { clock_failed = 1; complete(completion_object); return; }
    }
    if (calls < 3) (void)mod_timer(object, jiffies + 1);
    else complete(completion_object);
}
static int hr_callback(void *object)
{
    unsigned long flags;
    long long now=fixture_hrtime_ns();
    unsigned long long delay=(unsigned long long)(now-hr_armed);
    __asm__ volatile("pushfq; popq %0" : "=r"(flags));
    if((flags&0x200) || delay<1000000)hr_failed=1;
    if(delay<hr_min)hr_min=delay;
    if(delay>hr_max)hr_max=delay;
    if(++hr_calls<16 && !hr_failed) {
        hr_armed=fixture_hrtime_ns();
        if(!hr_mode) { hrtimer_start_range_ns(object,1000000,200000000,1);return 0; }
        *(long long *)((char *)object+LDRV_ABI_HRTIMER_SOFT)=hr_armed+1000000;
        *(long long *)((char *)object+LDRV_ABI_HRTIMER_EXPIRES)=hr_armed+1000000;
        return 1;
    }
    complete(completion_object);return 0;
}
static int test_hrtimer(void)
{
    unsigned phase;
    hrtimer_init(hr_object,1,1);
    *(void **)(hr_object+LDRV_ABI_HRTIMER_FN)=(void *)hr_callback;
    for(phase=0;phase<2;phase++) {
        hr_calls=0;hr_mode=phase;
        hr_armed=fixture_hrtime_ns();
        hrtimer_start_range_ns(hr_object,1000000,200000000,1);
        if(!wait_for_completion_timeout(completion_object,250))hr_failed=1;
        (void)hrtimer_cancel(hr_object);
        if(hr_calls!=16 || hr_failed)return -22;
    }
    /* A separate high-resolution-only lease must also refuse early unload. */
    hrtimer_start_range_ns(hr_object,10000000000LL,0,1);
    return 0;
}
static void *timer_address(void)
{
    void *p;
    __asm__ volatile("movq $timer_object, %0" : "=r"(p));
    return p;
}
int init_module(void)
{
    void *object = timer_address();
    unsigned long before;
    int error = 0;
    __init_swait_queue_head(completion_object + LDRV_ABI_COMPLETION_WAIT, "timer fixture", (void *)0);
    init_timer_key(object, callback, 0, "timer fixture", (void *)0);
    before = jiffies;
    if (mod_timer(object, before + 2) != 0) error = -22;
    if (!error && !wait_for_completion_timeout(completion_object, 250)) error = -110;
    (void)timer_delete_sync(object);
    if (clock_failed || calls != 3 || (long)(jiffies - before) < 4) error = -22;
    if (!error && mod_timer(object, jiffies + 2500) != 0) error = -22;
    if (!error && mod_timer(object, jiffies + 2500) != 1) error = -22;
    if (!error && timer_delete(object) != 1) error = -22;
    if (!error && mod_timer(object, jiffies + 2500) != 0) error = -22;
    if (!error && timer_shutdown_sync(object) != 1) error = -22;
    if (!error && mod_timer(object, jiffies + 2500) != 0) error = -22;
    if (error) { (void)timer_delete_sync(object); return error; }
    init_timer_key(object, callback, 0, "pending at exit", (void *)0);
    /* Both timer classes pin code; the native probe cancels one at a time
     * to prove independent unload refusal before invoking normal exit. */
    if(mod_timer(object,jiffies+2500)!=0)return -22;
    error=test_hrtimer();
    if(error) { (void)timer_delete_sync(object);(void)hrtimer_cancel(hr_object);return error; }
    return fixture_publish_timers(object,hr_object,hr_min,hr_max);
}
void cleanup_module(void) { (void)timer_delete_sync(timer_address());(void)hrtimer_cancel(hr_object); }
