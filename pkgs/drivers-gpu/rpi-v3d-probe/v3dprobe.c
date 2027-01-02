/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Reachability probe for the Raspberry Pi 5 V3D under UEFI/ACPI, where the
 * block has no device node and no driver.  Loading the module touches no
 * hardware; each sysctl below does one step, so that a caller can log the
 * step before taking it.
 *
 *   hw.v3dprobe.firmware  firmware mailbox: revision and the V3D clock
 *   hw.v3dprobe.pm        the power manager's graphics register
 *   hw.v3dprobe.read_v3d  write 1: read the V3D identification registers
 *   hw.v3dprobe.v3d       what that read returned
 *
 * Reading V3D registers while the block is unpowered or unclocked can hang
 * the bus.  The read is refused unless the firmware reports the clock on.
 *
 * Addresses are those of bcm2712-rpi-5-b.dtb of Raspberry Pi Linux 6.12.96.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include <vm/vm.h>
#include <vm/pmap.h>
#include <vm/vm_extern.h>
#include <vm/vm_kern.h>

#include <machine/atomic.h>
#include <machine/vmparam.h>

#define	BCM2712_MBOX_PA		0x107c013880UL
#define	BCM2712_MBOX_SIZE	0x40
#define	BCM2712_PM_PA		0x107d200000UL
#define	BCM2712_PM_SIZE		0x308
#define	BCM2712_V3D_HUB_PA	0x1002000000UL
#define	BCM2712_V3D_CORE0_PA	0x1002008000UL
#define	BCM2712_V3D_MAP		0x4000

/* The VideoCore sees the first GiB of memory at this bus address. */
#define	BCM2712_BUS_OFFSET	0xc0000000U

#define	PM_GRAFX		0x10c

#define	MBOX_READ		0x00
#define	MBOX_STATUS0		0x18
#define	MBOX_WRITE		0x20
#define	MBOX_STATUS1		0x38
#define	MBOX_FULL		0x80000000U
#define	MBOX_EMPTY		0x40000000U
#define	MBOX_PROP_CHANNEL	8U
#define	MBOX_RESPONSE_OK	0x80000000U

#define	TAG_FIRMWARE_REVISION	0x00000001U
#define	TAG_GET_CLOCK_STATE	0x00030001U
#define	TAG_GET_CLOCK_RATE	0x00030002U
#define	TAG_GET_MAX_CLOCK_RATE	0x00030004U
#define	FIRMWARE_CLOCK_V3D	5U

static struct mtx v3dprobe_mtx;
static int v3dprobe_clock_on;
static char v3dprobe_result[256] = "not read";

static int
v3dprobe_board_ok(void)
{
	char *product;
	int ok;

	product = kern_getenv("smbios.system.product");
	ok = product != NULL && strstr(product, "Raspberry Pi 5") != NULL;
	freeenv(product);
	return (ok);
}

static int
mbox_wait(char *regs, int reg, uint32_t bit)
{
	int i;

	for (i = 0; i < 100000; i++) {
		if ((*(volatile uint32_t *)(regs + reg) & bit) == 0)
			return (0);
		DELAY(10);
	}
	return (ETIMEDOUT);
}

/*
 * One property tag.  value holds the request words and receives the first two
 * response words.
 */
static int
mbox_property(char *regs, volatile uint32_t *buf, uint32_t bus, uint32_t tag,
    uint32_t value[2])
{
	uint32_t msg, reply;
	int error, i;

	buf[0] = 8 * sizeof(uint32_t);
	buf[1] = 0;
	buf[2] = tag;
	buf[3] = 2 * sizeof(uint32_t);
	buf[4] = 0;
	buf[5] = value[0];
	buf[6] = value[1];
	buf[7] = 0;
	dsb(sy);

	msg = (bus & ~0xfU) | MBOX_PROP_CHANNEL;
	error = mbox_wait(regs, MBOX_STATUS1, MBOX_FULL);
	if (error != 0)
		return (error);
	*(volatile uint32_t *)(regs + MBOX_WRITE) = msg;
	for (i = 0; i < 16; i++) {
		error = mbox_wait(regs, MBOX_STATUS0, MBOX_EMPTY);
		if (error != 0)
			return (error);
		reply = *(volatile uint32_t *)(regs + MBOX_READ);
		if (reply == msg)
			break;
	}
	if (i == 16)
		return (EIO);
	dsb(sy);
	if (buf[1] != MBOX_RESPONSE_OK || (buf[4] & MBOX_RESPONSE_OK) == 0)
		return (EIO);
	value[0] = buf[5];
	value[1] = buf[6];
	return (0);
}

static int
sysctl_firmware(SYSCTL_HANDLER_ARGS)
{
	char out[160];
	void *buf, *regs;
	uint32_t hz[2], max[2], rev[2], state[2];
	vm_paddr_t pa;
	uint32_t bus;
	int error;

	if (!v3dprobe_board_ok())
		return (ENXIO);
	buf = kmem_alloc_contig(PAGE_SIZE, M_WAITOK | M_ZERO, 0, 0x3fffffffUL,
	    PAGE_SIZE, 0, VM_MEMATTR_UNCACHEABLE);
	if (buf == NULL)
		return (ENOMEM);
	pa = vtophys(buf);
	bus = (uint32_t)pa + BCM2712_BUS_OFFSET;
	regs = pmap_mapdev(BCM2712_MBOX_PA, BCM2712_MBOX_SIZE);

	rev[0] = rev[1] = 0;
	state[0] = hz[0] = max[0] = FIRMWARE_CLOCK_V3D;
	state[1] = hz[1] = max[1] = 0;
	mtx_lock(&v3dprobe_mtx);
	error = mbox_property(regs, buf, bus, TAG_FIRMWARE_REVISION, rev);
	if (error == 0)
		error = mbox_property(regs, buf, bus, TAG_GET_CLOCK_STATE, state);
	if (error == 0)
		error = mbox_property(regs, buf, bus, TAG_GET_CLOCK_RATE, hz);
	if (error == 0)
		error = mbox_property(regs, buf, bus, TAG_GET_MAX_CLOCK_RATE, max);
	/* bit 0: on; bit 1: the clock does not exist */
	v3dprobe_clock_on = error == 0 && (state[1] & 3) == 1;
	mtx_unlock(&v3dprobe_mtx);

	pmap_unmapdev(regs, BCM2712_MBOX_SIZE);
	/* A mailbox that timed out may still write to the buffer: keep it. */
	if (error != ETIMEDOUT)
		kmem_free(buf, PAGE_SIZE);
	if (error != 0)
		return (error);
	snprintf(out, sizeof(out),
	    "revision=0x%08x v3d_clock_state=%u v3d_clock_hz=%u v3d_clock_max_hz=%u",
	    rev[0], state[1], hz[1], max[1]);
	return (sysctl_handle_string(oidp, out, sizeof(out), req));
}

static int
sysctl_pm(SYSCTL_HANDLER_ARGS)
{
	char out[32];
	char *regs;
	uint32_t grafx;

	if (!v3dprobe_board_ok())
		return (ENXIO);
	regs = pmap_mapdev(BCM2712_PM_PA, BCM2712_PM_SIZE);
	grafx = *(volatile uint32_t *)(regs + PM_GRAFX);
	pmap_unmapdev(regs, BCM2712_PM_SIZE);
	snprintf(out, sizeof(out), "grafx=0x%08x", grafx);
	return (sysctl_handle_string(oidp, out, sizeof(out), req));
}

static int
sysctl_read_v3d(SYSCTL_HANDLER_ARGS)
{
	char *core, *hub;
	uint32_t c[3], h[4];
	int error, i, value;

	value = 0;
	error = sysctl_handle_int(oidp, &value, 0, req);
	if (error != 0 || req->newptr == NULL || value != 1)
		return (error);
	if (!v3dprobe_board_ok())
		return (ENXIO);
	mtx_lock(&v3dprobe_mtx);
	if (!v3dprobe_clock_on) {
		mtx_unlock(&v3dprobe_mtx);
		return (ENXIO);
	}
	hub = pmap_mapdev(BCM2712_V3D_HUB_PA, BCM2712_V3D_MAP);
	core = pmap_mapdev(BCM2712_V3D_CORE0_PA, BCM2712_V3D_MAP);
	/* V3D_HUB_IDENT0..3 at 0x8, V3D_CTL_IDENT0..2 at 0x0 of core 0. */
	for (i = 0; i < 4; i++)
		h[i] = *(volatile uint32_t *)(hub + 0x8 + 4 * i);
	for (i = 0; i < 3; i++)
		c[i] = *(volatile uint32_t *)(core + 4 * i);
	pmap_unmapdev(core, BCM2712_V3D_MAP);
	pmap_unmapdev(hub, BCM2712_V3D_MAP);
	snprintf(v3dprobe_result, sizeof(v3dprobe_result),
	    "hub_ident0=0x%08x hub_ident1=0x%08x hub_ident2=0x%08x "
	    "hub_ident3=0x%08x core_ident0=0x%08x core_ident1=0x%08x "
	    "core_ident2=0x%08x", h[0], h[1], h[2], h[3], c[0], c[1], c[2]);
	mtx_unlock(&v3dprobe_mtx);
	return (0);
}

SYSCTL_NODE(_hw, OID_AUTO, v3dprobe, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "Raspberry Pi 5 V3D reachability probe");
SYSCTL_PROC(_hw_v3dprobe, OID_AUTO, firmware,
    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_SKIP | CTLFLAG_MPSAFE, NULL, 0,
    sysctl_firmware, "A", "Firmware revision and V3D clock");
SYSCTL_PROC(_hw_v3dprobe, OID_AUTO, pm,
    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_SKIP | CTLFLAG_MPSAFE, NULL, 0,
    sysctl_pm, "A", "Power manager graphics register");
SYSCTL_PROC(_hw_v3dprobe, OID_AUTO, read_v3d,
    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_SKIP | CTLFLAG_MPSAFE, NULL, 0,
    sysctl_read_v3d, "I", "Write 1 to read the V3D identification registers");
SYSCTL_STRING(_hw_v3dprobe, OID_AUTO, v3d, CTLFLAG_RD, v3dprobe_result, 0,
    "V3D identification registers");

static int
v3dprobe_modevent(module_t mod __unused, int type, void *data __unused)
{
	switch (type) {
	case MOD_LOAD:
		mtx_init(&v3dprobe_mtx, "v3dprobe", NULL, MTX_DEF);
		return (0);
	case MOD_UNLOAD:
		mtx_destroy(&v3dprobe_mtx);
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t v3dprobe_moddata = { "v3dprobe", v3dprobe_modevent, NULL };
DECLARE_MODULE(v3dprobe, v3dprobe_moddata, SI_SUB_DRIVERS, SI_ORDER_ANY);
MODULE_VERSION(v3dprobe, 1);
