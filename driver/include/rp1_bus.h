/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The contract between the rp1 bus module and the function modules:
 * contract version, child driver names, resource ids, RP1 interrupt
 * numbers, clock ids and the functions rp1 exports.
 * docs/bus-design.md explains it.  Any change here raises
 * RP1_BUS_VERSION, and every module of the repository is rebuilt.
 *
 * The constants are kernel-independent: host tests include this file.
 * The kernel part at the end is seen by files that include <sys/bus.h>
 * first.
 */

#ifndef _RP1_BUS_H_
#define	_RP1_BUS_H_

/* Version of this contract; used in MODULE_VERSION and MODULE_DEPEND. */
#define	RP1_BUS_VERSION		3

/* Name of the bus driver, the parent of every function module. */
#define	RP1_BUS_NAME		"rp1"

/*
 * Child driver class names.  A function module names its driver_t
 * this way and registers it with DRIVER_MODULE(<module>, rp1, ...).
 * The class is the one the FreeBSD bus above the controller attaches
 * to: gpiobus to "gpio", pwmbus to "pwm", spibus to "spi", iicbus to
 * "ig4iic", miibus to "cgem"; uart(4) drivers are all "uart".
 */
#define	RP1_CHILD_GPIO		"gpio"
#define	RP1_CHILD_ETH		"cgem"
#define	RP1_CHILD_PWM		"pwm"
#define	RP1_CHILD_IIC		"ig4iic"
#define	RP1_CHILD_SPI		"spi"
#define	RP1_CHILD_UART		"uart"

/* Instances of each kind (RP1 datasheet, Table 2). */
#define	RP1_PWM_COUNT		2
#define	RP1_IIC_COUNT		7
#define	RP1_SPI_COUNT		9	/* SPI4 and SPI7 are slaves */
#define	RP1_UART_COUNT		6

/*
 * Instance ivar: which RP1 block of its kind a child is (UART3 -> 3,
 * SPI8 -> 8).  The newbus unit number of the child does not say it:
 * uart0 may be a console the firmware describes elsewhere.  Read it with
 * rp1GetUnit() below.
 */
#define	RP1_IVAR_UNIT		0

/*
 * GPIO banks and pins of RP1.  [U] until the banks are read on the
 * board (docs/gpio.md); bank 2 entry 11 (GPIO45) is [M] by rp1fan.
 */
#define	RP1_GPIO_BANKS		3
#define	RP1_GPIO_PINS		54

/*
 * Memory resource ids of the gpio child.  Bank b of each kind is the
 * kind's first rid plus b.
 */
#define	RP1_GPIO_RID_CTRL	0	/* pin control (io_bank0..2) */
#define	RP1_GPIO_RID_RIO	3	/* registered I/O (sys_rio0..2) */
#define	RP1_GPIO_RID_PADS	6	/* pads (pads_bank0..2) */
#define	RP1_GPIO_RID_COUNT	9

/* Memory rids of the cgem child: the MAC and the eth_cfg wrapper. */
#define	RP1_ETH_RID_MAC		0
#define	RP1_ETH_RID_CFG		1

/* Every other child: one 16 KiB slot at memory rid 0. */
#define	RP1_RID_MEM		0

/*
 * Every child has one SYS_RES_IRQ, rid 0, whose start is its RP1
 * vector.  The gpio child gets the vector of bank 0 only.
 */
#define	RP1_RID_IRQ		0

/*
 * RP1 interrupt vector numbers [R] (edk2 Rp1.h, docs/interrupts.md).
 * n is the instance: RP1_INT_SPI(8) is 56.
 */
#define	RP1_INT_IO_BANK0	0
#define	RP1_INT_IO_BANK1	1
#define	RP1_INT_IO_BANK2	2
#define	RP1_INT_PWM0		5
#define	RP1_INT_ETH		6
#define	RP1_INT_I2C(n)		(7 + (n))
#define	RP1_INT_SPI(n)		((n) < 6 ? 19 + (n) : 48 + (n))
#define	RP1_INT_UART(n)		((n) == 0 ? 25 : 41 + (n))
#define	RP1_INT_USBHOST0	30	/* 30-39: the USB controllers */
#define	RP1_INT_USBHOST0_0	31	/* owned by the firmware and xhci0 */
#define	RP1_INT_USBHOST1_0	36	/* owned by the firmware and xhci1 */
#define	RP1_INT_USBHOST1_3	39
#define	RP1_INT_PWM1		41
#define	RP1_INT_COUNT		61

/*
 * Clock ids for rp1ClockRate(), rp1ClockEnable(), rp1ClockDisable().
 * Which clock generator each id is: clk_pwm1 (7), clk_uart (4) and
 * clk_pwm0 (6) are [M]; clk_sys is [U] and unmapped (docs/clocks.md),
 * and the functions return ENOENT for it.
 */
#define	RP1_CLK_SYS		0	/* I2C, SPI, register interfaces */
#define	RP1_CLK_UART		1	/* UART baud clock */
#define	RP1_CLK_PWM0		2
#define	RP1_CLK_PWM1		3
#define	RP1_CLK_COUNT		4

#if defined(_KERNEL) && defined(_SYS_BUS_H_)
/*
 * Functions of rp1.ko for its children; `child` is the caller's own
 * device, a child of rp1.  0 or an errno: EINVAL for a device that is
 * not an rp1 child or an unknown id, ENOENT for an id no generator is
 * known for, ENXIO for a rate rp1 cannot decode, EPERM for a clock rp1
 * must not switch (clk_sys, generators 0 to 2, and clk_pwm1 unless
 * hw.rp1.pwm1=1).  A generator that may run without its enable bit (a
 * source in CTRL [1:0]) is never taken over: enable does not set it and
 * disable never stops it; rp1ClockStart() answers EBUSY.
 * Enable and disable count: the generator is stopped on the last
 * disable, and only if rp1 started it.  clk_pwm1 is never counted and
 * never stopped: with hw.rp1.pwm1=1 its enable sets the bit when it is
 * off and its disable returns 0 and leaves it running.
 */
int	rp1ClockRate(device_t child, u_int clock, uint64_t *hz);
int	rp1ClockEnable(device_t child, u_int clock);
int	rp1ClockDisable(device_t child, u_int clock);

/*
 * Set a stopped generator to hz from the 50 MHz crystal and start it.
 * 0 also when it already runs with the same words; EBUSY when it runs
 * with others; EINVAL for a rate the divider cannot give; other errors
 * as above.  clk_pwm1 is not counted and never stopped by rp1, also
 * not at rp1's detach: it must outlive its user (the fan).  No other
 * clock id can be mapped onto its generator.  Any other clock counts
 * one user like rp1ClockEnable(): undo it with rp1ClockDisable(), which
 * stops the generator and puts back its old words if rp1ClockStart()
 * wrote them.
 */
int	rp1ClockStart(device_t child, u_int clock, uint64_t hz);

/*
 * Lend rp1 an Open Firmware devinfo for `child`, the caller's own
 * device, so that a FreeBSD driver probing through ofw_bus sees a node;
 * NULL takes it back.  One child at a time, under the bus topology
 * lock.  0, EINVAL for a device that is not an rp1 child, EBUSY while
 * another child holds one.  Used by rp1eth only (docs/ethernet.md).
 */
struct ofw_bus_devinfo;
int	rp1OfwSetDevinfo(device_t child, const struct ofw_bus_devinfo *obd);

/* RP1_IVAR_UNIT of a child; UINT32_MAX when the parent is not rp1. */
static __inline uint32_t
rp1GetUnit(device_t dev)
{
	uintptr_t v;

	if (BUS_READ_IVAR(device_get_parent(dev), dev, RP1_IVAR_UNIT,
	    &v) != 0)
		return (UINT32_MAX);
	return ((uint32_t)v);
}
#endif /* _KERNEL && _SYS_BUS_H_ */

#endif /* _RP1_BUS_H_ */
