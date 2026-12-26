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
    VERSION(__init_swait_queue_head), VERSION(complete), VERSION(wait_for_completion_timeout)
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
    /* A real pending timer pins our code after init has returned. */
    return mod_timer(object, jiffies + 2500) == 0 ? 0 : -22;
}
void cleanup_module(void) { (void)timer_delete_sync(timer_address()); }
