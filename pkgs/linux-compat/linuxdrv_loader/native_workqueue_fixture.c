/*- SPDX-License-Identifier: BSD-2-Clause
 * Self-authored Linux-target fixture. Helpers below are a private BSD test ABI,
 * not upstream Linux exports. All core imports use the measured Linux CRCs.
 */
static const char name[] __attribute__((used, section(".modinfo"))) = "name=linuxdrv_workqueue_probe";
static const char license[] __attribute__((used, section(".modinfo"))) = "license=Dual BSD/GPL";
struct version { unsigned long crc; char name[56]; };
#define VERSION(n) { LDRV_ABI_CRC_##n, #n }
static const struct version versions[] __attribute__((used, section("__versions"))) = {
    VERSION(alloc_workqueue), VERSION(queue_work_on), VERSION(cancel_work),
    VERSION(cancel_work_sync), VERSION(__flush_workqueue), VERSION(drain_workqueue),
    VERSION(current_work), VERSION(work_busy), VERSION(system_wq),
    VERSION(__init_swait_queue_head), VERSION(complete), VERSION(wait_for_completion_timeout),
    VERSION(ioread32), VERSION(iowrite32), VERSION(memcpy_fromio), VERSION(memcpy_toio),
    { 0x6b770001, "fixture_work_alloc" }, { 0x6b770002, "fixture_work_free" },
    { 0x6b770003, "fixture_work_fail" }, { 0x6b770004, "fixture_init_fail" },
    { 0x6b770005, "fixture_exit_called" },
    { 0x6b770006, "fixture_irq_register" }, { 0x6b770007, "fixture_irq_context" }
};
struct work {
    unsigned long data;
    void *next, *previous;
    void (*function)(struct work *);
    unsigned id;
};
extern void *alloc_workqueue(const char *, unsigned, int, ...);
extern int queue_work_on(int, void *, void *);
extern int cancel_work(void *);
extern int cancel_work_sync(void *);
extern void __flush_workqueue(void *);
extern void drain_workqueue(void *);
extern void *current_work(void);
extern unsigned work_busy(void *);
extern void *system_wq;
extern void __init_swait_queue_head(void *, const char *, void *);
extern void complete(void *);
extern unsigned long wait_for_completion_timeout(void *, unsigned long);
extern void *fixture_work_alloc(void);
extern void fixture_work_free(void *);
extern void fixture_work_fail(void);
extern int fixture_init_fail(void);
extern void fixture_exit_called(void);
extern int fixture_irq_register(void *, void *, void *);
extern int fixture_irq_context(int);
extern unsigned ioread32(const volatile void *);
extern void iowrite32(unsigned, volatile void *);
extern void memcpy_fromio(void *, const volatile void *, unsigned long);
extern void memcpy_toio(volatile void *, const void *, unsigned long);
static _Alignas(8) volatile unsigned char registers[40];
static int irq_primary(unsigned irq, void *cookie)
{
    if (irq != 79 || cookie != (void *)registers || !fixture_irq_context(0) ||
        ioread32(registers + 4) != 0x12345678) fixture_work_fail();
    return 2;
}
static int irq_thread(unsigned irq, void *cookie)
{
    unsigned char bytes[8];
    if (irq != 79 || cookie != (void *)registers || !fixture_irq_context(1)) fixture_work_fail();
    memcpy_fromio(bytes, registers + 4, 4);
    if (bytes[0] != 0x78 || bytes[3] != 0x12) fixture_work_fail();
    bytes[0] = 0xab; bytes[1] = 0xcd; bytes[2] = 0xef;
    memcpy_toio(registers + 17, bytes, 3);
    return 1;
}
static void *queue;
static struct work blocker, items[3], self, waiter;
static unsigned calls, recorded;
static _Alignas(8) unsigned char started[LDRV_ABI_COMPLETION_SIZE];
static _Alignas(8) unsigned char release_blocker[LDRV_ABI_COMPLETION_SIZE];
static _Alignas(8) unsigned char waiting[LDRV_ABI_COMPLETION_SIZE];
static _Alignas(8) unsigned char stop[LDRV_ABI_COMPLETION_SIZE];
static void completion_init(unsigned char *object)
{
    *(unsigned *)object = 0;
    __init_swait_queue_head(object + LDRV_ABI_COMPLETION_WAIT, "work fixture", (void *)0);
}
static void work_init(struct work *w, void (*fn)(struct work *))
{
    w->data = LDRV_ABI_WORK_INITIAL_DATA;
    w->next = w->previous = &w->next;
    w->function = fn;
}
static int submit(struct work *w, void *q) { return queue_work_on(LDRV_ABI_WORK_CPU_UNBOUND, q, w); }
static void block_callback(struct work *w)
{
    if (current_work() != w) fixture_work_fail();
    complete(started);
    if (!wait_for_completion_timeout(release_blocker, 2500)) fixture_work_fail();
}
static void record_callback(struct work *w) { if (w->id != recorded++) fixture_work_fail(); }
static void self_callback(struct work *w)
{
    if (current_work() != w) fixture_work_fail();
    if (++calls < 3 && !submit(w, queue)) fixture_work_fail();
}
static void free_callback(struct work *w) { fixture_work_free(w); }
static void waiting_callback(struct work *w)
{
    if (current_work() != w) fixture_work_fail();
    complete(waiting);
    if (!wait_for_completion_timeout(stop, 2500)) fixture_work_fail();
}
int init_module(void)
{
    struct work *heap;
    unsigned i;
    queue = alloc_workqueue("foreign-%u", LDRV_ABI_WQ_UNBOUND | LDRV_ABI_WQ_ORDERED | LDRV_ABI_WQ_MEM_RECLAIM, 1, 42);
    if (!queue) return -12;
    /* Leave the allocated queue to the loader after failed initialization. */
    if (fixture_init_fail()) return -5;
    completion_init(started); completion_init(release_blocker);
    completion_init(waiting); completion_init(stop);
    for (i = 0; i < sizeof(registers); i++) registers[i] = 0xa5;
    iowrite32(0x12345678, registers + 4);
    iowrite32(0x89abcdef, registers + 9);
    if (ioread32(registers + 9) != 0x89abcdef || registers[8] != 0xa5 ||
        registers[13] != 0xa5) goto fail;
    if (fixture_irq_register(irq_primary, irq_thread, (void *)registers) ||
        registers[16] != 0xa5 || registers[17] != 0xab || registers[19] != 0xef ||
        registers[20] != 0xa5) goto fail;
    work_init(&blocker, block_callback);
    if (!submit(&blocker, queue) || !wait_for_completion_timeout(started, 250)) goto fail;
    if (work_busy(&blocker) != 2) goto fail;
    for (i = 0; i < 3; i++) {
        work_init(&items[i], record_callback); items[i].id = i;
        if (!submit(&items[i], queue)) goto fail;
    }
    if (submit(&items[0], queue) || work_busy(&items[0]) != 1) goto fail;
    if (!cancel_work(&items[2]) || !cancel_work_sync(&items[1])) goto fail;
    complete(release_blocker); drain_workqueue(queue);
    if (recorded != 1 || work_busy(&blocker)) goto fail;
    work_init(&self, self_callback);
    if (!submit(&self, queue)) goto fail;
    drain_workqueue(queue);
    if (calls != 3) goto fail;
    heap = fixture_work_alloc();
    if (!heap) goto fail;
    work_init(heap, free_callback);
    if (!submit(heap, system_wq)) { fixture_work_free(heap); goto fail; }
    __flush_workqueue(system_wq);
    work_init(&waiter, waiting_callback);
    if (!submit(&waiter, queue) || !wait_for_completion_timeout(waiting, 250)) goto fail;
    return 0;
fail:
    complete(release_blocker); complete(stop);
    drain_workqueue(queue);
    return -22;
}
void cleanup_module(void)
{
    complete(stop);
    (void)cancel_work_sync(&waiter);
    __flush_workqueue(queue);
    /* The module-owned cleanup must destroy this deliberately retained queue. */
    fixture_exit_called();
}
