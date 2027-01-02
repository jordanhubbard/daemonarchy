/*
 * Copyright (c) 2026 ShengYi Hung <aokblast@FreeBSD.org>
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * IRQs for the pins of GPIO controllers; see <x86/gpio_intr.h>.
 *
 * A block of IRQ numbers is reserved at boot, after the MSI and Xen blocks.
 * An interrupt source is created the first time a pin is mapped and, as with
 * every x86 interrupt source, is never freed.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/gpio.h>
#include <sys/interrupt.h>
#include <sys/kernel.h>
#include <sys/limits.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/queue.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <machine/intr_machdep.h>

#include <x86/gpio_intr.h>

#define	GPIO_INTR_DEVNAME_LEN	32

struct gpio_intsrc {
	struct intsrc		gi_intsrc;	/* must be first */
	u_int			gi_irq;
	device_t		gi_dev;		/* controller */
	char			gi_devname[GPIO_INTR_DEVNAME_LEN];
	u_int			gi_pin;
	uint32_t		gi_mode;	/* GPIO_INTR_*, or NONE */
	struct gpio_intr_ctlr	*gi_ctlr;	/* NULL while orphaned */
	bool			gi_enabled;	/* has handlers */
	bool			gi_masked;
};

struct gpio_intr_ctlr {
	TAILQ_ENTRY(gpio_intr_ctlr) gc_link;
	device_t		gc_dev;
	const struct gpio_intr_ops *gc_ops;
	u_int			gc_npins;
	struct gpio_intsrc	**gc_pins;	/* by pin; NULL if unmapped */
};

static MALLOC_DEFINE(M_GPIOINTR, "gpio_intr", "GPIO interrupt sources");

static SYSCTL_NODE(_machdep, OID_AUTO, gpio_intr, CTLFLAG_RD | CTLFLAG_MPSAFE,
    0, "GPIO pin interrupts");

static u_int first_gpio_irq;
SYSCTL_UINT(_machdep_gpio_intr, OID_AUTO, first_irq, CTLFLAG_RD,
    &first_gpio_irq, 0, "First IRQ for GPIO pins");

static u_int num_gpio_irqs = 64;
SYSCTL_UINT(_machdep_gpio_intr, OID_AUTO, num_irqs, CTLFLAG_RDTUN,
    &num_gpio_irqs, 0, "Number of IRQs reserved for GPIO pins");

/*
 * Lock hierarchy:
 *   gpio_intr_lock (sx) -> gpio_intr_pic_lock (MTX_SPIN) -> controller spinlock
 *
 * gpio_intr_lock serializes registration, deregistration, IRQ allocation and
 * gpio_isrcs growth.  gpio_intr_pic_lock protects gpio_ctlrs membership,
 * gc_pins[], gi_ctlr, gi_enabled, gi_masked, and gi_mode across filter,
 * ithread, PIC resume, and deregistration paths so controller ops never race
 * with free(gc).
 */
static struct sx gpio_intr_lock;
static struct mtx gpio_intr_pic_lock;
static TAILQ_HEAD(, gpio_intr_ctlr) gpio_ctlrs =
    TAILQ_HEAD_INITIALIZER(gpio_ctlrs);
static struct gpio_intsrc **gpio_isrcs;
static u_int gpio_nisrcs;
static bool gpio_intr_enabled;

static void	gpio_intr_enable_source(struct intsrc *isrc);
static void	gpio_intr_disable_source(struct intsrc *isrc, int eoi);
static void	gpio_intr_eoi_source(struct intsrc *isrc);
static void	gpio_intr_enable_intr(struct intsrc *isrc);
static void	gpio_intr_disable_intr(struct intsrc *isrc);
static int	gpio_intr_vector(struct intsrc *isrc);
static int	gpio_intr_source_pending(struct intsrc *isrc);
static void	gpio_intr_pic_resume(struct pic *pic, bool suspend_cancelled);
static int	gpio_intr_config_intr(struct intsrc *isrc,
		    enum intr_trigger trig, enum intr_polarity pol);
static int	gpio_intr_assign_cpu(struct intsrc *isrc, u_int apic_id);

static struct pic gpio_intr_pic = {
	.pic_enable_source = gpio_intr_enable_source,
	.pic_disable_source = gpio_intr_disable_source,
	.pic_eoi_source = gpio_intr_eoi_source,
	.pic_enable_intr = gpio_intr_enable_intr,
	.pic_disable_intr = gpio_intr_disable_intr,
	.pic_vector = gpio_intr_vector,
	.pic_source_pending = gpio_intr_source_pending,
	.pic_resume = gpio_intr_pic_resume,
	.pic_config_intr = gpio_intr_config_intr,
	.pic_assign_cpu = gpio_intr_assign_cpu,
};

static bool
gpio_intr_mode_is_level(uint32_t mode)
{

	return ((mode & (GPIO_INTR_LEVEL_LOW | GPIO_INTR_LEVEL_HIGH)) != 0);
}

/*
 * Reserve the IRQ block for GPIO pins and register the PIC.
 */
static void
gpio_intr_init(void *dummy __unused)
{
	if (num_gpio_irqs == 0)
		return;
	if (num_gpio_irqs > UINT_MAX - num_io_irqs)
		panic("%s: num_gpio_irqs too high", __func__);

	first_gpio_irq = num_io_irqs;
	num_io_irqs += num_gpio_irqs;
	gpio_isrcs = mallocarray(num_gpio_irqs, sizeof(*gpio_isrcs),
	    M_GPIOINTR, M_WAITOK | M_ZERO);
	sx_init(&gpio_intr_lock, "gpio_intr");
	mtx_init(&gpio_intr_pic_lock, "gpio_intr_pic", NULL, MTX_SPIN);
	intr_register_pic(&gpio_intr_pic);
	gpio_intr_enabled = true;
}

/*
 * SI_ORDER_FOURTH + 1 orders this after every other IRQ range is sized: the I/O
 * APIC pins, MSI and Xen at SI_ORDER_THIRD, or the ISA IRQs that atpic_init()
 * claims at SI_ORDER_FOURTH when there are no I/O APICs.
 */
SYSINIT(gpio_intr_init, SI_SUB_INTR, SI_ORDER_FOURTH + 1, gpio_intr_init,
    NULL);

static void
gpio_intr_enable_source(struct intsrc *isrc)
{
	struct gpio_intsrc *gi = (struct gpio_intsrc *)isrc;
	struct gpio_intr_ctlr *gc;

	mtx_lock_spin(&gpio_intr_pic_lock);
	gi->gi_masked = false;
	gc = gi->gi_ctlr;
	if (gc != NULL) {
		/*
		 * For level-triggered pins, hardware may have re-latched
		 * interrupt status while the pin was masked before the ithread
		 * serviced and deasserted the device.  Clear stale status
		 * before unmasking so we do not fire a spurious second IRQ;
		 * edge-triggered pins keep any edge latched while masked.
		 */
		if (gpio_intr_mode_is_level(gi->gi_mode))
			gc->gc_ops->gio_eoi(gc->gc_dev, gi->gi_pin);
		gc->gc_ops->gio_unmask(gc->gc_dev, gi->gi_pin);
	}
	mtx_unlock_spin(&gpio_intr_pic_lock);
}

static void
gpio_intr_disable_source(struct intsrc *isrc, int eoi)
{
	struct gpio_intsrc *gi = (struct gpio_intsrc *)isrc;
	struct gpio_intr_ctlr *gc;

	mtx_lock_spin(&gpio_intr_pic_lock);
	gi->gi_masked = true;
	gc = gi->gi_ctlr;
	if (gc != NULL) {
		gc->gc_ops->gio_mask(gc->gc_dev, gi->gi_pin);
		if (eoi == PIC_EOI)
			gc->gc_ops->gio_eoi(gc->gc_dev, gi->gi_pin);
	}
	mtx_unlock_spin(&gpio_intr_pic_lock);
}

static void
gpio_intr_eoi_source(struct intsrc *isrc)
{
	struct gpio_intsrc *gi = (struct gpio_intsrc *)isrc;
	struct gpio_intr_ctlr *gc;

	mtx_lock_spin(&gpio_intr_pic_lock);
	gc = gi->gi_ctlr;
	if (gc != NULL)
		gc->gc_ops->gio_eoi(gc->gc_dev, gi->gi_pin);
	mtx_unlock_spin(&gpio_intr_pic_lock);
}

static void
gpio_intr_enable_intr(struct intsrc *isrc)
{
	struct gpio_intsrc *gi = (struct gpio_intsrc *)isrc;
	struct gpio_intr_ctlr *gc;

	mtx_lock_spin(&gpio_intr_pic_lock);
	gi->gi_enabled = true;
	gc = gi->gi_ctlr;
	if (gc != NULL)
		gc->gc_ops->gio_enable(gc->gc_dev, gi->gi_pin);
	mtx_unlock_spin(&gpio_intr_pic_lock);
}

static void
gpio_intr_disable_intr(struct intsrc *isrc)
{
	struct gpio_intsrc *gi = (struct gpio_intsrc *)isrc;
	struct gpio_intr_ctlr *gc;

	mtx_lock_spin(&gpio_intr_pic_lock);
	gi->gi_enabled = false;
	gc = gi->gi_ctlr;
	if (gc != NULL)
		gc->gc_ops->gio_disable(gc->gc_dev, gi->gi_pin);
	mtx_unlock_spin(&gpio_intr_pic_lock);
}

static int
gpio_intr_vector(struct intsrc *isrc)
{
	return (((struct gpio_intsrc *)isrc)->gi_irq);
}

static int
gpio_intr_source_pending(struct intsrc *isrc)
{
	return (0);
}

static uint32_t
gpio_intr_mode(uint32_t mode, enum intr_trigger trig, enum intr_polarity pol)
{
	bool level, low;

	level = gpio_intr_mode_is_level(mode);
	low = (mode & (GPIO_INTR_LEVEL_LOW | GPIO_INTR_EDGE_FALLING)) != 0;
	if (trig == INTR_TRIGGER_LEVEL)
		level = true;
	else if (trig == INTR_TRIGGER_EDGE)
		level = false;
	if (pol == INTR_POLARITY_LOW)
		low = true;
	else if (pol == INTR_POLARITY_HIGH)
		low = false;
	else if (!level && (mode & GPIO_INTR_EDGE_BOTH) != 0)
		return (GPIO_INTR_EDGE_BOTH);

	if (level)
		return (low ? GPIO_INTR_LEVEL_LOW : GPIO_INTR_LEVEL_HIGH);
	return (low ? GPIO_INTR_EDGE_FALLING : GPIO_INTR_EDGE_RISING);
}

static int
gpio_intr_config_intr(struct intsrc *isrc, enum intr_trigger trig,
    enum intr_polarity pol)
{
	struct gpio_intsrc *gi = (struct gpio_intsrc *)isrc;
	struct gpio_intr_ctlr *gc;
	uint32_t mode;
	int error;

	if (trig == INTR_TRIGGER_CONFORM && pol == INTR_POLARITY_CONFORM)
		return (0);
	mtx_lock_spin(&gpio_intr_pic_lock);
	mode = gpio_intr_mode(gi->gi_mode, trig, pol);
	gc = gi->gi_ctlr;
	if (gc == NULL) {
		mtx_unlock_spin(&gpio_intr_pic_lock);
		return (ENXIO);
	}
	error = gc->gc_ops->gio_config(gc->gc_dev, gi->gi_pin, mode);
	if (error == 0)
		gi->gi_mode = mode;
	mtx_unlock_spin(&gpio_intr_pic_lock);
	return (error);
}

static int
gpio_intr_assign_cpu(struct intsrc *isrc, u_int apic_id)
{
	/* The pin interrupts on the CPU of the controller's interrupt. */
	return (EOPNOTSUPP);
}

static struct gpio_intr_ctlr *
gpio_intr_find_ctlr(device_t dev)
{
	struct gpio_intr_ctlr *gc;

	sx_assert(&gpio_intr_lock, SA_LOCKED);
	TAILQ_FOREACH(gc, &gpio_ctlrs, gc_link) {
		if (gc->gc_dev == dev)
			return (gc);
	}
	return (NULL);
}

static void
gpio_intr_program_locked(struct gpio_intr_ctlr *gc, struct gpio_intsrc *gi)
{
	const struct gpio_intr_ops *ops = gc->gc_ops;

	mtx_assert(&gpio_intr_pic_lock, MA_OWNED);
	if (gi->gi_mode != GPIO_INTR_NONE)
		(void)ops->gio_config(gc->gc_dev, gi->gi_pin, gi->gi_mode);
	if (!gi->gi_enabled)
		return;
	ops->gio_enable(gc->gc_dev, gi->gi_pin);
	if (!gi->gi_masked) {
		if (gpio_intr_mode_is_level(gi->gi_mode))
			ops->gio_eoi(gc->gc_dev, gi->gi_pin);
		ops->gio_unmask(gc->gc_dev, gi->gi_pin);
	}
}

/*
 * Restore mapped pins during intr_resume(), before device resume runs, so
 * consumers on sibling buses (e.g. PCI -> ig4 -> iicbus -> iichid) do not
 * resume while their GPIO interrupt pins are still disabled.
 */
static void
gpio_intr_pic_resume(struct pic *pic __unused, bool suspend_cancelled __unused)
{
	struct gpio_intr_ctlr *gc;
	struct gpio_intsrc *gi;
	u_int pin;

	mtx_lock_spin(&gpio_intr_pic_lock);
	TAILQ_FOREACH(gc, &gpio_ctlrs, gc_link) {
		for (pin = 0; pin < gc->gc_npins; pin++) {
			gi = gc->gc_pins[pin];
			if (gi != NULL)
				gpio_intr_program_locked(gc, gi);
		}
	}
	mtx_unlock_spin(&gpio_intr_pic_lock);
}

/*
 * Register a GPIO controller with npins pins. Returns NULL if no IRQs are
 * reserved.
 */
struct gpio_intr_ctlr *
gpio_intr_register(device_t dev, u_int npins,
    const struct gpio_intr_ops *ops)
{
	struct gpio_intr_ctlr *gc;
	struct gpio_intsrc *gi;
	const char *devname;
	u_int i;

	if (!gpio_intr_enabled)
		return (NULL);

	gc = malloc(sizeof(*gc), M_GPIOINTR, M_WAITOK | M_ZERO);
	gc->gc_dev = dev;
	gc->gc_ops = ops;
	gc->gc_npins = npins;
	gc->gc_pins = mallocarray(npins, sizeof(*gc->gc_pins), M_GPIOINTR,
	    M_WAITOK | M_ZERO);
	devname = device_get_nameunit(dev);

	sx_xlock(&gpio_intr_lock);
	KASSERT(gpio_intr_find_ctlr(dev) == NULL,
	    ("%s: %s registered twice", __func__, devname));
	mtx_lock_spin(&gpio_intr_pic_lock);
	/* Re-bind and program any previously mapped sources for this controller. */
	for (i = 0; i < gpio_nisrcs; i++) {
		gi = gpio_isrcs[i];
		if (gi->gi_dev != dev || gi->gi_pin >= npins ||
		    strcmp(gi->gi_devname, devname) != 0)
			continue;
		gc->gc_pins[gi->gi_pin] = gi;
		gi->gi_ctlr = gc;
		gpio_intr_program_locked(gc, gi);
	}
	TAILQ_INSERT_TAIL(&gpio_ctlrs, gc, gc_link);
	mtx_unlock_spin(&gpio_intr_pic_lock);
	sx_xunlock(&gpio_intr_lock);

	return (gc);
}

/*
 * Deregister a controller before it detaches.  Consumers must release all
 * handlers on this controller's pins first; otherwise returns EBUSY.
 */
int
gpio_intr_deregister(struct gpio_intr_ctlr *gc)
{
	struct gpio_intsrc *gi;
	u_int pin;

	sx_xlock(&gpio_intr_lock);
	mtx_lock_spin(&gpio_intr_pic_lock);
	for (pin = 0; pin < gc->gc_npins; pin++) {
		gi = gc->gc_pins[pin];
		if (gi != NULL && gi->gi_enabled) {
			mtx_unlock_spin(&gpio_intr_pic_lock);
			sx_xunlock(&gpio_intr_lock);
			return (EBUSY);
		}
	}
	for (pin = 0; pin < gc->gc_npins; pin++) {
		gi = gc->gc_pins[pin];
		if (gi != NULL) {
			gi->gi_ctlr = NULL;
			gc->gc_pins[pin] = NULL;
		}
	}
	TAILQ_REMOVE(&gpio_ctlrs, gc, gc_link);
	mtx_unlock_spin(&gpio_intr_pic_lock);
	sx_xunlock(&gpio_intr_lock);

	free(gc->gc_pins, M_GPIOINTR);
	free(gc, M_GPIOINTR);
	return (0);
}

/*
 * Run the handlers of a pin.  The controller must not hold its own spin lock
 * across this call.
 */
bool
gpio_intr_dispatch(struct gpio_intr_ctlr *gc, u_int pin)
{
	struct gpio_intr_ctlr *cur;
	struct gpio_intsrc *gi;

	gi = NULL;
	mtx_lock_spin(&gpio_intr_pic_lock);
	TAILQ_FOREACH(cur, &gpio_ctlrs, gc_link) {
		if (cur == gc) {
			if (pin < gc->gc_npins)
				gi = gc->gc_pins[pin];
			break;
		}
	}
	mtx_unlock_spin(&gpio_intr_pic_lock);
	if (gi == NULL)
		return (false);
	intr_execute_handlers(&gi->gi_intsrc, curthread->td_intr_frame);
	return (true);
}

void
gpio_intr_restore(struct gpio_intr_ctlr *gc)
{
	struct gpio_intr_ctlr *cur;
	struct gpio_intsrc *gi;
	u_int pin;

	mtx_lock_spin(&gpio_intr_pic_lock);
	TAILQ_FOREACH(cur, &gpio_ctlrs, gc_link) {
		if (cur != gc)
			continue;
		for (pin = 0; pin < gc->gc_npins; pin++) {
			gi = gc->gc_pins[pin];
			if (gi != NULL)
				gpio_intr_program_locked(gc, gi);
		}
		break;
	}
	mtx_unlock_spin(&gpio_intr_pic_lock);
}

int
gpio_intr_map(device_t dev, u_int pin, uint32_t mode, u_int *irqp)
{
	struct gpio_intr_ctlr *gc;
	struct gpio_intsrc *gi;
	int error;

	mode &= GPIO_INTR_MASK;
	if (!gpio_intr_enabled)
		return (ENXIO);

	sx_xlock(&gpio_intr_lock);
	gc = gpio_intr_find_ctlr(dev);
	if (gc == NULL) {
		error = ENXIO;
		goto out;
	}
	if (pin >= gc->gc_npins) {
		error = EINVAL;
		goto out;
	}

	mtx_lock_spin(&gpio_intr_pic_lock);
	gi = gc->gc_pins[pin];
	if (gi != NULL) {
		if (mode != GPIO_INTR_NONE &&
		    gi->gi_mode != GPIO_INTR_NONE && gi->gi_mode != mode) {
			mtx_unlock_spin(&gpio_intr_pic_lock);
			error = EBUSY;
			goto out;
		}
		if (mode != GPIO_INTR_NONE && gi->gi_mode == GPIO_INTR_NONE) {
			error = gc->gc_ops->gio_config(dev, pin, mode);
			if (error != 0) {
				mtx_unlock_spin(&gpio_intr_pic_lock);
				goto out;
			}
			gi->gi_mode = mode;
		}
		*irqp = gi->gi_irq;
		mtx_unlock_spin(&gpio_intr_pic_lock);
		error = 0;
		goto out;
	}
	mtx_unlock_spin(&gpio_intr_pic_lock);

	error = gc->gc_ops->gio_config(dev, pin, mode);
	if (error != 0)
		goto out;

	if (gpio_nisrcs >= num_gpio_irqs) {
		printf("%s: out of IRQs for GPIO pins, raise "
		    "machdep.gpio_intr.num_irqs\n", device_get_nameunit(dev));
		error = ENOSPC;
		goto out;
	}
	gi = malloc(sizeof(*gi), M_GPIOINTR, M_WAITOK | M_ZERO);
	gi->gi_intsrc.is_pic = &gpio_intr_pic;
	gi->gi_irq = first_gpio_irq + gpio_nisrcs;
	gi->gi_dev = dev;
	strlcpy(gi->gi_devname, device_get_nameunit(dev),
	    sizeof(gi->gi_devname));
	gi->gi_pin = pin;
	gi->gi_mode = mode;
	gi->gi_masked = true;
	gi->gi_ctlr = gc;
	error = intr_register_source(&gi->gi_intsrc);
	if (error != 0) {
		free(gi, M_GPIOINTR);
		goto out;
	}
	nexus_add_irq(gi->gi_irq);
	gpio_isrcs[gpio_nisrcs++] = gi;
	mtx_lock_spin(&gpio_intr_pic_lock);
	gc->gc_pins[pin] = gi;
	mtx_unlock_spin(&gpio_intr_pic_lock);
	*irqp = gi->gi_irq;
	if (bootverbose)
		printf("%s: pin %u is irq %u\n", device_get_nameunit(dev), pin,
		    gi->gi_irq);
out:
	sx_xunlock(&gpio_intr_lock);
	return (error);
}
