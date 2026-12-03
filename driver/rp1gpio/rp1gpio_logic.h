/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The parts of rp1gpio that need no kernel: where a pin lives, which pins
 * may be changed, what a pin control or pad register becomes for a set
 * of GPIO flags and which flags the registers stand for now.  Built into
 * the module and into the host tests (tests/test_rp1gpio_logic.c).
 */

#ifndef _RP1GPIO_LOGIC_H_
#define	_RP1GPIO_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

/*
 * The GPIO flags this driver knows.  The values are those of
 * GPIO_PIN_INPUT, _OUTPUT, _PULLUP and _PULLDOWN in sys/sys/gpio.h, which
 * the host may not have; rp1gpio.c checks they match at compile time.
 */
#define	RP1GPIO_FLAG_INPUT	0x00000001u
#define	RP1GPIO_FLAG_OUTPUT	0x00000002u
#define	RP1GPIO_FLAG_PULLUP	0x00000020u
#define	RP1GPIO_FLAG_PULLDOWN	0x00000040u
#define	RP1GPIO_CAPS		(RP1GPIO_FLAG_INPUT | RP1GPIO_FLAG_OUTPUT | \
				    RP1GPIO_FLAG_PULLUP | RP1GPIO_FLAG_PULLDOWN)

/* GPIO 0-27, bank 0, the 40-pin header: the only pins we change. */
#define	RP1GPIO_WRITABLE_PINS	28

/* Where a pin lives: its bank and its bit in that bank's registers. */
struct rp1gpioPin {
	uint32_t	bank;	/* 0..RP1_GPIO_BANKS - 1 */
	uint32_t	index;	/* pin number inside the bank */
	uint32_t	mask;	/* 1 << index, for the RIO registers */
};

/* Fill *p for a pin number; false when the chip has no such pin. */
bool		rp1gpioPinFind(uint32_t pin, struct rp1gpioPin *p);

/*
 * 0 when the pin may be changed, EINVAL when it does not exist, EPERM
 * for banks 1 and 2: rp1fan drives GPIO45 [M] and GPIO32 is thought to
 * reset the Ethernet PHY [U] (docs/gpio.md), so the driver leaves those
 * banks as the firmware set them.
 */
int		rp1gpioPinWritable(uint32_t pin);

/* GPIO_PIN_* capabilities of a pin: none for read-only pins. */
uint32_t	rp1gpioPinCaps(uint32_t pin);

/* 0 when setflags may apply flags to pin, otherwise EINVAL or EPERM. */
int		rp1gpioFlagsCheck(uint32_t pin, uint32_t flags);

/* A pin control register switched to plain GPIO (function SYS_RIO). */
uint32_t	rp1gpioCtrlForGpio(uint32_t ctrl);

/*
 * A pad register for checked flags.  The pulls follow the flags; with a
 * direction in the flags the pad also gets its input enabled and its
 * output no longer disabled, the state a SYS_RIO pin needs.
 */
uint32_t	rp1gpioPadForFlags(uint32_t pad, uint32_t flags);

/* The GPIO_PIN_* flags that pin control, pad and RIO OE bit stand for. */
uint32_t	rp1gpioFlagsDecode(uint32_t ctrl, uint32_t pad, bool oe);

/*
 * Edge detection of a bank 0 pin, as the sysctl dev.gpio.N.pin.J.edge
 * takes it: none, rising (IRQMASK_EDGE_HIGH), falling (_EDGE_LOW), both.
 */
#define	RP1GPIO_EDGE_NONE	0
#define	RP1GPIO_EDGE_RISING	1
#define	RP1GPIO_EDGE_FALLING	2
#define	RP1GPIO_EDGE_BOTH	3

/* True when pin may count edges in that mode (bank 0 only). */
bool		rp1gpioEdgeValid(uint32_t pin, int mode);

/* A pin control register with its interrupt mask set to mode. */
uint32_t	rp1gpioCtrlForEdge(uint32_t ctrl, int mode);

/* The mode a pin control register's interrupt mask stands for. */
int		rp1gpioEdgeDecode(uint32_t ctrl);

/* The pins of PCIE_INTS to handle: pending, enabled by us, bank 0. */
uint32_t	rp1gpioIntPending(uint32_t ints, uint32_t enabled);

/* "GPIO<n>", the name gpioctl(8) shows. */
void		rp1gpioPinName(uint32_t pin, char *name, size_t len);

#endif /* _RP1GPIO_LOGIC_H_ */
