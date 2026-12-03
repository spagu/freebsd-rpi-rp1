/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rp1gpio/rp1gpio_logic.c. */

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "rp1_bus.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"

int	testEdge(void);		/* test_rp1gpio_edge.c */

/* Pad register after reset per the datasheet: OD=1, DRIVE=4 mA, SCHMITT. */
#define	PAD_RESET	(RP1GPIO_PAD_OD | 0x10u | RP1GPIO_PAD_SCHMITT)

static void
testPinFind(void)
{
	struct rp1gpioPin p;

	CHECK(rp1gpioPinFind(0, &p));
	CHECK(p.bank == 0 && p.index == 0 && p.mask == 0x1);
	CHECK(rp1gpioPinFind(27, &p));
	CHECK(p.bank == 0 && p.index == 27 && p.mask == 1u << 27);
	CHECK(rp1gpioPinFind(28, &p));
	CHECK(p.bank == 1 && p.index == 0 && p.mask == 0x1);
	/* GPIO32, thought to be the Ethernet PHY reset [U]. */
	CHECK(rp1gpioPinFind(32, &p));
	CHECK(p.bank == 1 && p.index == 4);
	CHECK(rp1gpioPinFind(33, &p));
	CHECK(p.bank == 1 && p.index == 5);
	CHECK(rp1gpioPinFind(34, &p));
	CHECK(p.bank == 2 && p.index == 0);
	/* The fan pin: bank 2 entry 11, as rp1fan has it. */
	CHECK(rp1gpioPinFind(45, &p));
	CHECK(p.bank == 2 && p.index == 11 && p.mask == 1u << 11);
	CHECK(rp1gpioPinFind(53, &p));
	CHECK(p.bank == 2 && p.index == 19);
	CHECK(!rp1gpioPinFind(54, &p));
	CHECK(!rp1gpioPinFind(UINT32_MAX, &p));
}

static void
testOffsets(void)
{

	/* GPIO45: CTRL at +0x5c and pad at +0x30 of bank 2 (rp1fan_reg.h). */
	CHECK(RP1GPIO_CTRL(11) == 0x5c);
	CHECK(RP1GPIO_STATUS(11) == 0x58);
	CHECK(RP1GPIO_PAD(11) == 0x30);
	CHECK(RP1GPIO_CTRL(0) == 0x04 && RP1GPIO_PAD(0) == 0x04);
	/* The last register written sits inside the slot. */
	CHECK(RP1GPIO_RIO_OE + RP1GPIO_ALIAS_CLR < RP1GPIO_SLOT_SIZE);
	CHECK(RP1GPIO_CTRL(27) < RP1GPIO_ALIAS_XOR);
	CHECK(RP1_GPIO_RID_COUNT == 3 * RP1_GPIO_BANKS);
}

static void
testWritable(void)
{

	uint32_t pin;
	int denied = 0;

	CHECK(rp1gpioPinWritable(0) == 0);
	CHECK(rp1gpioPinWritable(27) == 0);
	/* Banks 1 and 2 are writable, the fan pin alone is not. */
	CHECK(rp1gpioPinWritable(28) == 0);
	CHECK(rp1gpioPinWritable(32) == 0);
	CHECK(rp1gpioPinWritable(44) == 0);
	CHECK(rp1gpioPinWritable(45) == EPERM);
	CHECK(rp1gpioPinWritable(46) == 0);
	CHECK(rp1gpioPinWritable(53) == 0);
	CHECK(rp1gpioPinWritable(54) == EINVAL);
	CHECK(rp1gpioPinWritable(UINT32_MAX) == EINVAL);
	for (pin = 0; pin < RP1_GPIO_PINS; pin++)
		denied += rp1gpioPinWritable(pin) != 0;
	CHECK(denied == 1);
	CHECK(RP1GPIO_FAN_PIN == 45);

	CHECK(rp1gpioPinIsHeader(0) && rp1gpioPinIsHeader(27));
	CHECK(!rp1gpioPinIsHeader(28) && !rp1gpioPinIsHeader(45));

	CHECK(rp1gpioPinCaps(17) == RP1GPIO_CAPS);
	CHECK(rp1gpioPinCaps(28) == RP1GPIO_CAPS);
	CHECK(rp1gpioPinCaps(53) == RP1GPIO_CAPS);
	CHECK(rp1gpioPinCaps(45) == 0);
	CHECK(rp1gpioPinCaps(54) == 0);
}

static void
testFlagsCheck(void)
{

	CHECK(rp1gpioFlagsCheck(17, RP1GPIO_FLAG_OUTPUT) == 0);
	CHECK(rp1gpioFlagsCheck(17, RP1GPIO_FLAG_INPUT |
	    RP1GPIO_FLAG_PULLUP) == 0);
	CHECK(rp1gpioFlagsCheck(17, RP1GPIO_FLAG_PULLDOWN) == 0);
	CHECK(rp1gpioFlagsCheck(17, 0) == 0);
	/* Both directions, both pulls, unsupported flags. */
	CHECK(rp1gpioFlagsCheck(17, RP1GPIO_FLAG_INPUT |
	    RP1GPIO_FLAG_OUTPUT) == EINVAL);
	CHECK(rp1gpioFlagsCheck(17, RP1GPIO_FLAG_PULLUP |
	    RP1GPIO_FLAG_PULLDOWN) == EINVAL);
	CHECK(rp1gpioFlagsCheck(17, RP1GPIO_FLAG_OUTPUT | 0x04) == EINVAL);
	/* Pin errors come first. */
	CHECK(rp1gpioFlagsCheck(45, RP1GPIO_FLAG_INPUT) == EPERM);
	CHECK(rp1gpioFlagsCheck(45, RP1GPIO_FLAG_OUTPUT) == EPERM);
	/* Banks 1 and 2: the same flags as bank 0. */
	CHECK(rp1gpioFlagsCheck(28, RP1GPIO_FLAG_OUTPUT) == 0);
	CHECK(rp1gpioFlagsCheck(53, RP1GPIO_FLAG_INPUT |
	    RP1GPIO_FLAG_PULLUP) == 0);
	CHECK(rp1gpioFlagsCheck(40, RP1GPIO_FLAG_INPUT |
	    RP1GPIO_FLAG_OUTPUT) == EINVAL);
	CHECK(rp1gpioFlagsCheck(54, RP1GPIO_FLAG_INPUT) == EINVAL);
}

static void
testCtrl(void)
{

	/* Reset value: FUNCSEL 0x1f, no overrides. */
	CHECK(rp1gpioCtrlForGpio(0x1f) == RP1GPIO_FUNC_SYS_RIO);
	/* Overrides cleared, interrupt enables (bit 20+) kept. */
	CHECK(rp1gpioCtrlForGpio(0x0010f003u) == 0x00100005u);
	CHECK(rp1gpioCtrlForGpio(0xffffffffu) == 0xffff0fe5u);
}

static void
testPad(void)
{
	uint32_t pad;

	/* A direction makes the pad readable and lets RIO drive it. */
	pad = rp1gpioPadForFlags(PAD_RESET, RP1GPIO_FLAG_OUTPUT);
	CHECK(pad == (RP1GPIO_PAD_IE | 0x10u | RP1GPIO_PAD_SCHMITT));
	pad = rp1gpioPadForFlags(PAD_RESET | RP1GPIO_PAD_PDE,
	    RP1GPIO_FLAG_INPUT | RP1GPIO_FLAG_PULLUP);
	CHECK(pad == (RP1GPIO_PAD_IE | RP1GPIO_PAD_PUE | 0x10u |
	    RP1GPIO_PAD_SCHMITT));
	/* Pulls alone leave IE and OD as they were. */
	pad = rp1gpioPadForFlags(PAD_RESET | RP1GPIO_PAD_PUE,
	    RP1GPIO_FLAG_PULLDOWN);
	CHECK(pad == (PAD_RESET | RP1GPIO_PAD_PDE));
	pad = rp1gpioPadForFlags(PAD_RESET | RP1GPIO_PAD_PUE, 0);
	CHECK(pad == PAD_RESET);
}

static void
testDecode(void)
{
	const uint32_t gpio = RP1GPIO_FUNC_SYS_RIO;
	const uint32_t live = RP1GPIO_PAD_IE;

	CHECK(rp1gpioFlagsDecode(gpio, live, true) == RP1GPIO_FLAG_OUTPUT);
	CHECK(rp1gpioFlagsDecode(gpio, live, false) == RP1GPIO_FLAG_INPUT);
	/* OD stops the pin driving even with OE set. */
	CHECK(rp1gpioFlagsDecode(gpio, RP1GPIO_PAD_OD, true) ==
	    RP1GPIO_FLAG_INPUT);
	CHECK(rp1gpioFlagsDecode(gpio, live | RP1GPIO_PAD_PUE, false) ==
	    (RP1GPIO_FLAG_INPUT | RP1GPIO_FLAG_PULLUP));
	/* The fan pin on PWM1 (ALT0) with its pull-down: no direction. */
	CHECK(rp1gpioFlagsDecode(0, live | RP1GPIO_PAD_PDE, true) ==
	    RP1GPIO_FLAG_PULLDOWN);
	CHECK(rp1gpioFlagsDecode(0x1f, PAD_RESET, false) == 0);

	/* What setflags writes reads back as the same flags. */
	CHECK(rp1gpioFlagsDecode(rp1gpioCtrlForGpio(0x1f),
	    rp1gpioPadForFlags(PAD_RESET, RP1GPIO_FLAG_OUTPUT |
	    RP1GPIO_FLAG_PULLDOWN), true) ==
	    (RP1GPIO_FLAG_OUTPUT | RP1GPIO_FLAG_PULLDOWN));
}

static void
testName(void)
{
	char name[64];
	char small[4];

	rp1gpioPinName(0, name, sizeof(name));
	CHECK(strcmp(name, "GPIO0") == 0);
	rp1gpioPinName(53, name, sizeof(name));
	CHECK(strcmp(name, "GPIO53") == 0);
	/* Truncated, still terminated. */
	rp1gpioPinName(17, small, sizeof(small));
	CHECK(strcmp(small, "GPI") == 0);
}

static void
testFuncName(void)
{
	uint32_t pin, f;

	/* Table 4 spot checks: the pins of docs/uart.md, i2c.md, spi.md. */
	CHECK(strcmp(rp1gpioFuncName(14, 4), "UART0_TX") == 0);
	CHECK(strcmp(rp1gpioFuncName(15, 4), "UART0_RX") == 0);
	CHECK(strcmp(rp1gpioFuncName(0, 2), "UART1_TX") == 0);
	CHECK(strcmp(rp1gpioFuncName(13, 2), "UART4_RX") == 0);
	CHECK(strcmp(rp1gpioFuncName(2, 3), "I2C1_SDA") == 0);
	CHECK(strcmp(rp1gpioFuncName(3, 3), "I2C1_SCL") == 0);
	CHECK(strcmp(rp1gpioFuncName(11, 0), "SPI0_SCLK") == 0);
	CHECK(strcmp(rp1gpioFuncName(10, 0), "SPI0_SIO[0]") == 0);
	CHECK(strcmp(rp1gpioFuncName(8, 0), "SPI0_CSn[0]") == 0);
	CHECK(strcmp(rp1gpioFuncName(12, 0), "PWM0[0]") == 0);
	CHECK(strcmp(rp1gpioFuncName(19, 3), "PWM0[3]") == 0);
	CHECK(strcmp(rp1gpioFuncName(27, 8), "SPI1_CSn[1]") == 0);
	CHECK(strcmp(rp1gpioFuncName(27, 5), "SYS_RIO[27]") == 0);
	CHECK(strcmp(rp1gpioFuncName(0, 31), "NULL") == 0);
	/* Empty cells, out of range values, other banks. */
	CHECK(rp1gpioFuncName(0, 4) == NULL);
	CHECK(rp1gpioFuncName(16, 3) == NULL);
	CHECK(rp1gpioFuncName(16, 8) == NULL);
	CHECK(rp1gpioFuncName(5, 9) == NULL);
	CHECK(rp1gpioFuncName(5, 30) == NULL);
	CHECK(rp1gpioFuncName(28, 5) == NULL);
	CHECK(rp1gpioFuncName(45, 0) == NULL);
	CHECK(rp1gpioFuncName(45, 31) == NULL);
	/* Every pin names SYS_RIO[n] at a5 and PROC_RIO[n] at a6. */
	for (pin = 0; pin < RP1GPIO_HEADER_PINS; pin++) {
		char want[24];

		snprintf(want, sizeof(want), "SYS_RIO[%u]", (unsigned)pin);
		CHECK(strcmp(rp1gpioFuncName(pin, RP1GPIO_FUNC_SYS_RIO),
		    want) == 0);
		snprintf(want, sizeof(want), "PROC_RIO[%u]", (unsigned)pin);
		CHECK(strcmp(rp1gpioFuncName(pin, 6), want) == 0);
		/* a0, a1, a2, a5 to a7 are named on all 28 pins. */
		for (f = 0; f < 3; f++)
			CHECK(rp1gpioFuncName(pin, f) != NULL);
	}
}

static void
testFuncCheck(void)
{

	CHECK(rp1gpioFuncCheck(14, 4) == 0);
	CHECK(rp1gpioFuncCheck(14, 5) == 0);
	CHECK(rp1gpioFuncCheck(27, 8) == 0);
	CHECK(rp1gpioFuncCheck(0, 0) == 0);
	/* Reserved cell, PROC_RIO, NULL and out of range are refused. */
	CHECK(rp1gpioFuncCheck(0, 4) == EINVAL);
	CHECK(rp1gpioFuncCheck(5, 6) == EINVAL);
	CHECK(rp1gpioFuncCheck(5, 31) == EINVAL);
	CHECK(rp1gpioFuncCheck(5, 9) == EINVAL);
	CHECK(rp1gpioFuncCheck(5, UINT32_MAX) == EINVAL);
	/* Banks 1 and 2 (the fan pin GPIO45), and pins that do not exist. */
	/* Banks 1 and 2 have no functions here: EPERM, 54 does not exist. */
	CHECK(rp1gpioFuncCheck(28, 5) == EPERM);
	CHECK(rp1gpioFuncCheck(44, 0) == EPERM);
	CHECK(rp1gpioFuncCheck(45, 0) == EPERM);
	CHECK(rp1gpioFuncCheck(53, 5) == EPERM);
	CHECK(rp1gpioFuncCheck(54, 5) == EINVAL);
}

static void
testFuncRegs(void)
{
	uint32_t ctrl;

	CHECK(rp1gpioFuncOf(0xffffffe4u) == 4);
	CHECK(rp1gpioFuncOf(0x1f) == RP1GPIO_FUNC_NULL);
	/* Overrides cleared, interrupt bits and the rest kept. */
	ctrl = RP1GPIO_CTRL_OUTOVER | RP1GPIO_CTRL_OEOVER |
	    RP1GPIO_CTRL_EDGE_HIGH | 0x1f;
	CHECK(rp1gpioCtrlForFunc(ctrl, 4) == (RP1GPIO_CTRL_EDGE_HIGH | 4));
	CHECK(rp1gpioCtrlForFunc(ctrl, 0x25) == (RP1GPIO_CTRL_EDGE_HIGH | 5));
	CHECK(rp1gpioCtrlForGpio(ctrl) == rp1gpioCtrlForFunc(ctrl, 5));
	/* Pad: IE on, OD off, pulls and drive kept. */
	CHECK(rp1gpioPadForFunc(PAD_RESET) ==
	    (RP1GPIO_PAD_IE | 0x10u | RP1GPIO_PAD_SCHMITT));
	CHECK(rp1gpioPadForFunc(RP1GPIO_PAD_PUE | RP1GPIO_PAD_IE) ==
	    (RP1GPIO_PAD_PUE | RP1GPIO_PAD_IE));
	/* Restore: only FUNCSEL, overrides, IE and OD return. */
	ctrl = rp1gpioCtrlForFunc(RP1GPIO_CTRL_OUTOVER | 0x1f, 2) |
	    RP1GPIO_CTRL_EDGE_LOW;
	CHECK(rp1gpioCtrlRestore(ctrl, RP1GPIO_CTRL_OUTOVER | 0x1f) ==
	    (RP1GPIO_CTRL_OUTOVER | 0x1f | RP1GPIO_CTRL_EDGE_LOW));
	/* The pulls come back too: setflags changed them. */
	CHECK(rp1gpioPadRestore(RP1GPIO_PAD_IE | RP1GPIO_PAD_PUE | 0x10u,
	    PAD_RESET) == (RP1GPIO_PAD_OD | 0x10u));
	CHECK(rp1gpioPadRestore(RP1GPIO_PAD_IE | RP1GPIO_PAD_PDE, 0x5au) ==
	    0x48u);
	/* Only the interrupt mask returns; the latch request and rest stay. */
	CHECK(rp1gpioCtrlRestoreIrq(RP1GPIO_FUNC_SYS_RIO | 0x00300000u |
	    RP1GPIO_CTRL_IRQRESET, 0x0010001fu) ==
	    (RP1GPIO_FUNC_SYS_RIO | RP1GPIO_CTRL_EDGE_LOW));
}

int
main(void)
{

	testPinFind();
	testOffsets();
	testWritable();
	testFlagsCheck();
	testCtrl();
	testPad();
	testDecode();
	testName();
	testFuncName();
	testFuncCheck();
	testFuncRegs();
	checkFailures += testEdge();
	return (CHECK_DONE("test_rp1gpio_logic"));
}
