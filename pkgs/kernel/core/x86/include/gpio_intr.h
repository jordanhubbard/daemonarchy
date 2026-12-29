/*
 * Copyright (c) 2026 ShengYi Hung <aokblast@FreeBSD.org>
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef __X86_GPIO_INTR_H__
#define	__X86_GPIO_INTR_H__

#ifdef _KERNEL

/* Interrupts on GPIO controller pins. */

struct gpio_intr_ctlr;

/*
 * All callbacks (including gio_config() during PIC resume) may run from
 * interrupt filter or critical section context under gpio_intr_pic_lock
 * (MTX_SPIN).  Implementations must use spin locks only, must never sleep,
 * and must avoid long busy waits.
 */
struct gpio_intr_ops {
	/* Enable or disable interrupt generation on the pin. */
	void	(*gio_enable)(device_t dev, u_int pin);
	void	(*gio_disable)(device_t dev, u_int pin);
	/* Mask or unmask delivery of the pin's interrupt. */
	void	(*gio_mask)(device_t dev, u_int pin);
	void	(*gio_unmask)(device_t dev, u_int pin);
	/* Clear the pin's pending interrupt. */
	void	(*gio_eoi)(device_t dev, u_int pin);
	/*
	 * Check that the pin can interrupt and, unless mode is
	 * GPIO_INTR_NONE, set its trigger mode.
	 */
	int	(*gio_config)(device_t dev, u_int pin, uint32_t mode);
};

struct gpio_intr_ctlr *gpio_intr_register(device_t dev, u_int npins,
	    const struct gpio_intr_ops *ops);
int	gpio_intr_deregister(struct gpio_intr_ctlr *gc);
bool	gpio_intr_dispatch(struct gpio_intr_ctlr *gc, u_int pin);
void	gpio_intr_restore(struct gpio_intr_ctlr *gc);
int	gpio_intr_map(device_t dev, u_int pin, uint32_t mode, u_int *irqp);

#endif /* _KERNEL */

#endif /* !__X86_GPIO_INTR_H__ */
