/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rp1/rp1_intr_logic.c. */

#include "check.h"
#include "rp1_bus.h"
#include "rp1_intr_logic.h"
#include "rp1_reg.h"

static void
testUsable(void)
{
	unsigned int v;

	for (v = 0; v < RP1_INT_USBHOST0; v++)
		CHECK(rp1IntrVectorUsable(v));
	/* The USB controllers' vectors, 31 and 36 the firmware's. */
	for (v = RP1_INT_USBHOST0; v <= RP1_INT_USBHOST1_3; v++)
		CHECK(!rp1IntrVectorUsable(v));
	CHECK(!rp1IntrVectorUsable(RP1_INT_USBHOST0_0));
	CHECK(!rp1IntrVectorUsable(RP1_INT_USBHOST1_0));
	for (v = RP1_INT_USBHOST1_3 + 1; v < RP1_INT_COUNT; v++)
		CHECK(rp1IntrVectorUsable(v));
	CHECK(!rp1IntrVectorUsable(RP1_INT_COUNT));
	CHECK(!rp1IntrVectorUsable(64));
}

static void
testRegisters(void)
{

	/* MSIX_CFG(n) at 0x008 + 4n (Rp1.h:190), SET/CLR aliases. */
	CHECK(rp1IntrCfgOff(0) == 0x008);
	CHECK(rp1IntrCfgOff(RP1_INT_ETH) == 0x020);
	CHECK(rp1IntrCfgOff(RP1_INT_COUNT - 1) == 0x0f8);
	CHECK(RP1_PCIE_CLR + rp1IntrCfgOff(RP1_INT_COUNT - 1) < 0x1000);
	CHECK(rp1IntrCfgOff(RP1_INT_COUNT - 1) < RP1_INTSTATL);
	CHECK(rp1IntrEnableBits(false) == 0x1);
	CHECK(rp1IntrEnableBits(true) == 0x9);
	CHECK(rp1IntrBit(0) == 1);
	CHECK(rp1IntrBit(60) == (uint64_t)1 << 60);
	CHECK(rp1IntrBit(64) == 0);
}

static void
testPending(void)
{
	uint64_t en;

	en = rp1IntrBit(0) | rp1IntrBit(RP1_INT_ETH) | rp1IntrBit(56);
	CHECK(rp1IntrPending(0, 0, en, false) == 0);
	/* USB pending on 31: not rp1's. */
	CHECK(rp1IntrPending(1u << 31, 0, en, false) == 0);
	CHECK(rp1IntrPending(0x41, 0, en, false) ==
	    (rp1IntrBit(0) | rp1IntrBit(6)));
	CHECK(rp1IntrPending(0, 1u << (56 - 32), en, false) ==
	    rp1IntrBit(56));
	CHECK(rp1IntrPending(0xffffffffu, 0xffffffffu, en, false) == en);
	CHECK(rp1IntrPending(0, 0, en, true) == en);
	CHECK(rp1IntrPending(0, 0, 0, true) == 0);
}

static void
testNext(void)
{
	uint64_t m = rp1IntrBit(0) | rp1IntrBit(6) | rp1IntrBit(63);

	CHECK(rp1IntrNext(m, -1) == 0);
	CHECK(rp1IntrNext(m, 0) == 6);
	CHECK(rp1IntrNext(m, 6) == 63);
	CHECK(rp1IntrNext(m, 63) == -1);
	CHECK(rp1IntrNext(0, -1) == -1);
}

int
main(void)
{

	testUsable();
	testRegisters();
	testPending();
	testNext();
	return (CHECK_DONE("test_rp1_intr_logic"));
}
