/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The contract between the rp1 bus module and the function modules:
 * contract version, child driver names, resource ids and RP1 interrupt
 * numbers.  docs/bus-design.md explains it.  Any change here raises
 * RP1_BUS_VERSION, and every module of the repository is rebuilt.
 *
 * Kernel-independent: host tests include it too.
 */

#ifndef _RP1_BUS_H_
#define	_RP1_BUS_H_

/* Version of this contract; used in MODULE_VERSION and MODULE_DEPEND. */
#define	RP1_BUS_VERSION		1

/* Name of the bus driver, the parent of every function module. */
#define	RP1_BUS_NAME		"rp1"

/* Child driver class names, one child per function module. */
#define	RP1_CHILD_GPIO		"gpio"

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

/*
 * RP1 interrupt vector numbers used as SYS_RES_IRQ rid 0 values of the
 * children from phase 4 on [R] (docs/interrupts.md).
 */
#define	RP1_INT_IO_BANK0	0
#define	RP1_INT_IO_BANK1	1
#define	RP1_INT_IO_BANK2	2
#define	RP1_INT_ETH		6
#define	RP1_INT_USBHOST0_0	31	/* owned by the firmware and xhci0 */
#define	RP1_INT_USBHOST1_0	36	/* owned by the firmware and xhci1 */
#define	RP1_INT_COUNT		61

#endif /* _RP1_BUS_H_ */
