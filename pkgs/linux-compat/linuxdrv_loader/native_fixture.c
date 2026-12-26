/*- SPDX-License-Identifier: BSD-2-Clause
 * Freestanding Linux ELF fixture. It accesses no hardware and imports nothing.
 */
static const char name[] __attribute__((used, section(".modinfo"))) =
    "name=linuxdrv_allocator_probe";
static const char license[] __attribute__((used, section(".modinfo"))) =
    "license=BSD";
const char linuxdrv_fixture_marker[] = "T2 allocator probe";
static volatile unsigned long state;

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
    state = 42;
    return 0;
}

void
cleanup_module(void)
{
    state = 0;
}
