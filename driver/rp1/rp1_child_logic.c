/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The table of rp1's children; see rp1_child_logic.h.  Block offsets
 * are those of RP1 datasheet Table 2 [R], vectors those of edk2 Rp1.h
 * [R] (docs/hardware.md, docs/interrupts.md).
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stddef.h>
#endif

#include "rp1_bus.h"
#include "rp1_child_logic.h"
#include "rp1_reg.h"

/* A child with one slot at memory rid 0. */
#define	ONE(name, unit, off, vec)				\
	{ (name), (unit), (vec), 0, 1, { { (off), 1, RP1_RID_MEM } } }
#define	SLOT(n)		((n) * RP1_SLOT_SIZE)

static const struct rp1ChildDesc rp1ChildTable[] = {
	/* Pin control, RIO and pads of the three banks; bank 0 vector. */
	{ RP1_CHILD_GPIO, 0, RP1_INT_IO_BANK0, 0, 3, {
	    { RP1_IO_BANK0_OFF, RP1_GPIO_BANKS, RP1_GPIO_RID_CTRL },
	    { RP1_SYS_RIO0_OFF, RP1_GPIO_BANKS, RP1_GPIO_RID_RIO },
	    { RP1_PADS_BANK0_OFF, RP1_GPIO_BANKS, RP1_GPIO_RID_PADS } } },
	/* MAC at rid 0, the eth_cfg wrapper in the next slot at rid 1. */
	{ RP1_CHILD_ETH, 0, RP1_INT_ETH, 0, 1, {
	    { RP1_ETH_OFF, 2, RP1_ETH_RID_MAC } } },
	ONE(RP1_CHILD_PWM, 0, RP1_PWM0_OFF, RP1_INT_PWM0),
	{ RP1_CHILD_PWM, 1, RP1_INT_PWM1, RP1_CHILDF_PWM1, 1, {
	    { RP1_PWM1_OFF, 1, RP1_RID_MEM } } },
	ONE(RP1_CHILD_IIC, 0, RP1_I2C0_OFF + SLOT(0), RP1_INT_I2C(0)),
	ONE(RP1_CHILD_IIC, 1, RP1_I2C0_OFF + SLOT(1), RP1_INT_I2C(1)),
	ONE(RP1_CHILD_IIC, 2, RP1_I2C0_OFF + SLOT(2), RP1_INT_I2C(2)),
	ONE(RP1_CHILD_IIC, 3, RP1_I2C0_OFF + SLOT(3), RP1_INT_I2C(3)),
	ONE(RP1_CHILD_IIC, 4, RP1_I2C0_OFF + SLOT(4), RP1_INT_I2C(4)),
	ONE(RP1_CHILD_IIC, 5, RP1_I2C0_OFF + SLOT(5), RP1_INT_I2C(5)),
	ONE(RP1_CHILD_IIC, 6, RP1_I2C0_OFF + SLOT(6), RP1_INT_I2C(6)),
	ONE(RP1_CHILD_SPI, 0, RP1_SPI0_OFF + SLOT(0), RP1_INT_SPI(0)),
	ONE(RP1_CHILD_SPI, 1, RP1_SPI0_OFF + SLOT(1), RP1_INT_SPI(1)),
	ONE(RP1_CHILD_SPI, 2, RP1_SPI0_OFF + SLOT(2), RP1_INT_SPI(2)),
	ONE(RP1_CHILD_SPI, 3, RP1_SPI0_OFF + SLOT(3), RP1_INT_SPI(3)),
	ONE(RP1_CHILD_SPI, 4, RP1_SPI0_OFF + SLOT(4), RP1_INT_SPI(4)),
	ONE(RP1_CHILD_SPI, 5, RP1_SPI0_OFF + SLOT(5), RP1_INT_SPI(5)),
	ONE(RP1_CHILD_SPI, 6, RP1_SPI0_OFF + SLOT(6), RP1_INT_SPI(6)),
	ONE(RP1_CHILD_SPI, 7, RP1_SPI0_OFF + SLOT(7), RP1_INT_SPI(7)),
	ONE(RP1_CHILD_SPI, 8, RP1_SPI8_OFF, RP1_INT_SPI(8)),
	ONE(RP1_CHILD_UART, 0, RP1_UART0_OFF + SLOT(0), RP1_INT_UART(0)),
	ONE(RP1_CHILD_UART, 1, RP1_UART0_OFF + SLOT(1), RP1_INT_UART(1)),
	ONE(RP1_CHILD_UART, 2, RP1_UART0_OFF + SLOT(2), RP1_INT_UART(2)),
	ONE(RP1_CHILD_UART, 3, RP1_UART0_OFF + SLOT(3), RP1_INT_UART(3)),
	ONE(RP1_CHILD_UART, 4, RP1_UART0_OFF + SLOT(4), RP1_INT_UART(4)),
	ONE(RP1_CHILD_UART, 5, RP1_UART0_OFF + SLOT(5), RP1_INT_UART(5)),
};

unsigned int
rp1ChildDescCount(void)
{

	return (sizeof(rp1ChildTable) / sizeof(rp1ChildTable[0]));
}

const struct rp1ChildDesc *
rp1ChildDescGet(unsigned int i)
{

	return (i < rp1ChildDescCount() ? &rp1ChildTable[i] : NULL);
}

bool
rp1ChildWanted(const struct rp1ChildDesc *d, bool pwm1)
{

	return ((d->flags & RP1_CHILDF_PWM1) == 0 || pwm1);
}
