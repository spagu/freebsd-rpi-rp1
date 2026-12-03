/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Kernel-independent parts of rp1iic; see rp1iic_logic.h. */

#include "rp1_bus.h"
#include "rp1iic_logic.h"

/*
 * tHIGH, tLOW and the longest fall time of SDA and SCL, nanoseconds, from
 * the I2C specification as ig4_iic.c writes them (IG4_SPEED_STD_THIGH and
 * the others).
 */
#define	STD_THIGH	4000
#define	STD_TLOW	4700
#define	STD_TF_MAX	300
#define	FAST_THIGH	600
#define	FAST_TLOW	1300
#define	FAST_TF_MAX	300

/* The count registers are 16 bits wide (IG4_SCL_CLOCK_MASK). */
#define	COUNT_MAX	0xffffu

/* Whole ic_clk cycles in ns nanoseconds, rounded to nearest. */
static uint64_t
cycles(uint64_t clkHz, uint32_t ns)
{

	return ((clkHz * ns + 500000000ull) / 1000000000ull);
}

/* cycles(ns) - offset as a count, false when it is not 1 to COUNT_MAX. */
static bool
count(uint64_t clkHz, uint32_t ns, uint32_t offset, uint16_t *out)
{
	uint64_t c = cycles(clkHz, ns);

	if (c <= offset || c - offset > COUNT_MAX)
		return (false);
	*out = (uint16_t)(c - offset);
	return (true);
}

bool
rp1iicUnitValid(uint32_t unit)
{

	return (unit < RP1_IIC_COUNT);
}

bool
rp1iicSpeedValid(uint32_t busHz)
{

	return (busHz == RP1IIC_SPEED_STD || busHz == RP1IIC_SPEED_FAST);
}

uint64_t
rp1iicClkHz(int clkError, uint64_t hz, bool *fromClock)
{

	if (clkError == 0 && hz != 0) {
		*fromClock = true;
		return (hz);
	}
	*fromClock = false;
	return (RP1IIC_CLK_DEFAULT_HZ);
}

bool
rp1iicTiming(uint64_t clkHz, uint32_t busHz, struct rp1iicTiming *timing)
{
	uint32_t thigh, tlow, tf;

	if (busHz == RP1IIC_SPEED_STD) {
		thigh = STD_THIGH;
		tlow = STD_TLOW;
		tf = STD_TF_MAX;
	} else if (busHz == RP1IIC_SPEED_FAST) {
		thigh = FAST_THIGH;
		tlow = FAST_TLOW;
		tf = FAST_TF_MAX;
	} else
		return (false);

	/* HCNT = cycles(tHIGH + tf) - 3, LCNT = cycles(tLOW + tf) - 1. */
	return (count(clkHz, thigh + tf, 3, &timing->hcnt) &&
	    count(clkHz, tlow + tf, 1, &timing->lcnt));
}
