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

/*
 * GPIO 0-27, bank 0, the 40-pin header: the pins with alternate functions
 * (rp1gpioFuncName, datasheet table 4 names bank 0 only) and with edge
 * counting (vector 0 serves bank 0).  Not the rule for writing; that is
 * rp1gpioPinWritable().
 */
#define	RP1GPIO_HEADER_PINS	28

/*
 * GPIO45 (bank 2 entry 11) is the fan pin: rp1fan drives it through PWM1
 * (FUNCSEL 0) [M], and the project leaves it alone until phase 6.  The
 * one pin of the chip this driver neither writes nor restores.  The
 * number rests on the bank start (rp1gpio_reg.h, [U]) while the entry 11
 * is measured: rp1gpio_logic.c asserts at compile time that they agree.
 */
#define	RP1GPIO_FAN_PIN		45

/* Where a pin lives: its bank and its bit in that bank's registers. */
struct rp1gpioPin {
	uint32_t	bank;	/* 0..RP1_GPIO_BANKS - 1 */
	uint32_t	index;	/* pin number inside the bank */
	uint32_t	mask;	/* 1 << index, for the RIO registers */
};

/* Fill *p for a pin number; false when the chip has no such pin. */
bool		rp1gpioPinFind(uint32_t pin, struct rp1gpioPin *p);

/* True for GPIO 0-27 (bank 0, the header). */
bool		rp1gpioPinIsHeader(uint32_t pin);

/*
 * 0 when the pin may be changed, EINVAL when it does not exist, EPERM
 * for the fan pin only.  Banks 1 and 2 are writable: take care, GPIO32
 * is thought to reset the Ethernet PHY [U] (docs/gpio.md) and the
 * firmware drives some of these pins high; every pin changed is put
 * back as found when rp1gpio detaches.
 */
int		rp1gpioPinWritable(uint32_t pin);

/* GPIO_PIN_* capabilities of a pin: none for read-only pins. */
uint32_t	rp1gpioPinCaps(uint32_t pin);

/* 0 when setflags may apply flags to pin, otherwise EINVAL or EPERM. */
int		rp1gpioFlagsCheck(uint32_t pin, uint32_t flags);

/* A pin control register switched to plain GPIO (function SYS_RIO). */
uint32_t	rp1gpioCtrlForGpio(uint32_t ctrl);

/*
 * Alternate functions of bank 0 pins (RP1 datasheet table 4).  FUNCSEL
 * a0 to a8 are 0 to 8; the reset value 0x1f is "NULL", no function.
 */
#define	RP1GPIO_FUNC_NULL	0x1fu

/*
 * The datasheet's name of function funcsel on pin ("SPI0_SCLK"), "NULL"
 * for 0x1f, NULL for a pin outside bank 0 or a reserved function.
 */
const char	*rp1gpioFuncName(uint32_t pin, uint32_t funcsel);

/*
 * 0 when funcsel may be selected on pin: EINVAL for a pin that does not
 * exist, a funcsel that is not a0 to a8 or has no name on that pin, and
 * a6 (PROC_RIO belongs to RP1's own processors); EPERM for banks 1 and 2
 * (no function names there in the datasheet, so none are offered; EPERM
 * as for any pin this driver does not mux, EINVAL stays for what does
 * not exist).
 */
int		rp1gpioFuncCheck(uint32_t pin, uint32_t funcsel);

/* The FUNCSEL field of a pin control register. */
uint32_t	rp1gpioFuncOf(uint32_t ctrl);

/* A pin control register with FUNCSEL set and the overrides cleared. */
uint32_t	rp1gpioCtrlForFunc(uint32_t ctrl, uint32_t funcsel);

/* A pad register readable and driven by its function: IE set, OD clear. */
uint32_t	rp1gpioPadForFunc(uint32_t pad);

/*
 * Put back what rp1gpioCtrlForFunc() and rp1gpioPadForFunc() changed
 * (FUNCSEL and the two overrides; IE and OD) from the values saved at
 * attach; every other bit stays as it is now.  The pad restore also
 * puts the pulls back, since gpio(4) setflags changes them.
 */
uint32_t	rp1gpioCtrlRestore(uint32_t ctrl, uint32_t saved);
uint32_t	rp1gpioPadRestore(uint32_t pad, uint32_t saved);

/* Interrupt mask bits of a pin control register put back (edge detach). */
uint32_t	rp1gpioCtrlRestoreIrq(uint32_t ctrl, uint32_t saved);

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
