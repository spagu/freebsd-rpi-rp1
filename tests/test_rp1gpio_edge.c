/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Host tests for the edge part of driver/rp1gpio/rp1gpio_logic.c, linked
 * into test_rp1gpio_logic; returns its own failure count to main.
 */

#include "check.h"
#include "rp1_bus.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"

int	testEdge(void);

static void
testEdgeRegisters(void)
{

	/* DS tables 8 and 16-18. */
	CHECK(RP1GPIO_CTRL_EDGE_LOW == 1u << 20);
	CHECK(RP1GPIO_CTRL_EDGE_HIGH == 1u << 21);
	CHECK(RP1GPIO_CTRL_IRQRESET == 1u << 28);
	CHECK(RP1GPIO_PCIE_INTE == 0x11c && RP1GPIO_PCIE_INTS == 0x124);
	CHECK(RP1GPIO_ALIAS_CLR + RP1GPIO_PCIE_INTS < RP1GPIO_SLOT_SIZE);
	/* The summary registers lie past the last pin's CTRL. */
	CHECK(RP1GPIO_CTRL(27) < RP1GPIO_INTR);
}

static void
testEdgeValid(void)
{

	CHECK(rp1gpioEdgeValid(0, RP1GPIO_EDGE_NONE));
	CHECK(rp1gpioEdgeValid(27, RP1GPIO_EDGE_BOTH));
	/* Banks 1 and 2 are writable now, but vector 0 serves bank 0. */
	CHECK(!rp1gpioEdgeValid(28, RP1GPIO_EDGE_RISING));	/* bank 1 */
	CHECK(!rp1gpioEdgeValid(44, RP1GPIO_EDGE_RISING));	/* bank 2 */
	CHECK(!rp1gpioEdgeValid(45, RP1GPIO_EDGE_RISING));	/* the fan */
	CHECK(!rp1gpioEdgeValid(53, RP1GPIO_EDGE_NONE));
	CHECK(!rp1gpioEdgeValid(17, -1));
	CHECK(!rp1gpioEdgeValid(17, 4));
}

static void
testEdgeCtrl(void)
{
	/* SYS_RIO with a level-high mask and the latch reset requested. */
	uint32_t ctrl = RP1GPIO_FUNC_SYS_RIO | 0x00800000u |
	    RP1GPIO_CTRL_IRQRESET;
	int m;

	CHECK(rp1gpioCtrlForEdge(ctrl, RP1GPIO_EDGE_NONE) ==
	    RP1GPIO_FUNC_SYS_RIO);
	CHECK(rp1gpioCtrlForEdge(ctrl, RP1GPIO_EDGE_RISING) ==
	    (RP1GPIO_FUNC_SYS_RIO | RP1GPIO_CTRL_EDGE_HIGH));
	CHECK(rp1gpioCtrlForEdge(ctrl, RP1GPIO_EDGE_FALLING) ==
	    (RP1GPIO_FUNC_SYS_RIO | RP1GPIO_CTRL_EDGE_LOW));
	CHECK(rp1gpioCtrlForEdge(0, RP1GPIO_EDGE_BOTH) ==
	    (RP1GPIO_CTRL_EDGE_HIGH | RP1GPIO_CTRL_EDGE_LOW));
	for (m = RP1GPIO_EDGE_NONE; m <= RP1GPIO_EDGE_BOTH; m++)
		CHECK(rp1gpioEdgeDecode(rp1gpioCtrlForEdge(ctrl, m)) == m);
	/* Level masks are not edges. */
	CHECK(rp1gpioEdgeDecode(0x00c00000u) == RP1GPIO_EDGE_NONE);
}

static void
testEdgePending(void)
{

	CHECK(rp1gpioIntPending(0, 0xffffffffu) == 0);
	CHECK(rp1gpioIntPending(1u << 17, 1u << 17) == 1u << 17);
	CHECK(rp1gpioIntPending(1u << 17, 1u << 4) == 0);
	/* Bits 28-31 are reserved (table 18). */
	CHECK(rp1gpioIntPending(0xffffffffu, 0xffffffffu) == 0x0fffffffu);
}

int
testEdge(void)
{

	testEdgeRegisters();
	testEdgeValid();
	testEdgeCtrl();
	testEdgePending();
	return (checkFailures);
}
