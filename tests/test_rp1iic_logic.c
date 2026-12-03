/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host test of driver/rp1iic/rp1iic_logic.c. */

#include <errno.h>

#include "check.h"
#include "rp1_bus.h"
#include "rp1iic_logic.h"

static void
testUnitsAndSpeeds(void)
{
	uint32_t u;

	for (u = 0; u < RP1_IIC_COUNT; u++)
		CHECK(rp1iicUnitValid(u));
	CHECK(!rp1iicUnitValid(RP1_IIC_COUNT));
	CHECK(!rp1iicUnitValid(UINT32_MAX));

	CHECK(rp1iicSpeedValid(100000));
	CHECK(rp1iicSpeedValid(400000));
	CHECK(!rp1iicSpeedValid(0));
	CHECK(!rp1iicSpeedValid(1000000));
	CHECK(!rp1iicSpeedValid(99999));
}

static void
testClock(void)
{
	bool fromClock;

	CHECK(rp1iicClkHz(0, 200000000, &fromClock) == 200000000);
	CHECK(fromClock);
	CHECK(rp1iicClkHz(0, 150000000, &fromClock) == 150000000);
	CHECK(fromClock);
	CHECK(rp1iicClkHz(ENOENT, 0, &fromClock) == RP1IIC_CLK_DEFAULT_HZ);
	CHECK(!fromClock);
	CHECK(rp1iicClkHz(EPERM, 5, &fromClock) == RP1IIC_CLK_DEFAULT_HZ);
	CHECK(!fromClock);
	CHECK(rp1iicClkHz(0, 0, &fromClock) == RP1IIC_CLK_DEFAULT_HZ);
	CHECK(!fromClock);
	CHECK(RP1IIC_CLK_DEFAULT_HZ == 200000000ull);
}

/*
 * The expected counts are the ones ig4_iic.c's ig4iic_clk_params() gives
 * for ic_clock_rate = MHz: (MHz * (t + tf) + 500) / 1000 - 3 for HCNT
 * and - 1 for LCNT, by hand below.
 */
static void
testTiming(void)
{
	struct rp1iicTiming t;

	/* 200 MHz: 4300 ns = 860 cycles, 5000 ns = 1000; 900 = 180, 1600 = 320 */
	CHECK(rp1iicTiming(200000000, RP1IIC_SPEED_STD, &t));
	CHECK(t.hcnt == 857 && t.lcnt == 999);
	CHECK(rp1iicTiming(200000000, RP1IIC_SPEED_FAST, &t));
	CHECK(t.hcnt == 177 && t.lcnt == 319);

	/* 100 MHz, what ig4 does for IG4_EMAG: 430 - 3, 500 - 1; 90 - 3, 160 - 1 */
	CHECK(rp1iicTiming(100000000, RP1IIC_SPEED_STD, &t));
	CHECK(t.hcnt == 427 && t.lcnt == 499);
	CHECK(rp1iicTiming(100000000, RP1IIC_SPEED_FAST, &t));
	CHECK(t.hcnt == 87 && t.lcnt == 159);

	/* Rounding to nearest: 133 MHz, 4300 ns = 571.9 -> 572, 5000 = 665 */
	CHECK(rp1iicTiming(133000000, RP1IIC_SPEED_STD, &t));
	CHECK(t.hcnt == 569 && t.lcnt == 664);

	/* Edges of the 16-bit count: 1 is the smallest accepted. */
	CHECK(rp1iicTiming(1000000, RP1IIC_SPEED_STD, &t));
	CHECK(t.hcnt == 1 && t.lcnt == 4);
	/* 800 kHz: 4300 ns is 3 cycles, no count is left after the offset. */
	CHECK(!rp1iicTiming(800000, RP1IIC_SPEED_STD, &t));
	CHECK(!rp1iicTiming(100000, RP1IIC_SPEED_STD, &t));
	CHECK(!rp1iicTiming(1000000, RP1IIC_SPEED_FAST, &t));
	/* Too fast a clock: the low count passes 65535. */
	CHECK(!rp1iicTiming(15000000000ull, RP1IIC_SPEED_STD, &t));
	CHECK(!rp1iicTiming(0, RP1IIC_SPEED_STD, &t));

	/* HCNT fits (56757), LCNT does not (65999). */
	CHECK(!rp1iicTiming(13200000000ull, RP1IIC_SPEED_STD, &t));

	/* Unknown speeds. */
	CHECK(!rp1iicTiming(200000000, 0, &t));
	CHECK(!rp1iicTiming(200000000, 1000000, &t));
}

int
main(void)
{

	testUnitsAndSpeeds();
	testClock();
	testTiming();
	return (CHECK_DONE("rp1iic_logic"));
}
