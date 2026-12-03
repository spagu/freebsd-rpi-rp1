/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The parts of rp1iic that need no kernel: which RP1 instances it serves,
 * which bus speeds it offers, which clock it assumes for clk_sys and the
 * SCL counts of the DesignWare I2C block for a clock and a speed.  Built
 * into the module and into the host tests (tests/test_rp1iic_logic.c).
 */

#ifndef _RP1IIC_LOGIC_H_
#define	_RP1IIC_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

/*
 * clk_sys when rp1 cannot say: "typically 200MHz" (RP1 datasheet,
 * section 2.5.2).  [U] on the board, see docs/i2c.md.
 */
#define	RP1IIC_CLK_DEFAULT_HZ	200000000ull

/* Bus speeds offered: standard and fast mode (RP1 datasheet, 3.5). */
#define	RP1IIC_SPEED_STD	100000u
#define	RP1IIC_SPEED_FAST	400000u

/* SCL high and low counts, in ic_clk cycles, for one speed. */
struct rp1iicTiming {
	uint16_t	hcnt;
	uint16_t	lcnt;
};

/* True for an instance rp1 has an I2C child for (RP1_IIC_COUNT of them). */
bool	rp1iicUnitValid(uint32_t unit);

/* True for RP1IIC_SPEED_STD and RP1IIC_SPEED_FAST. */
bool	rp1iicSpeedValid(uint32_t busHz);

/*
 * The ic_clk rate: hz when rp1ClockRate() succeeded (clkError 0) with a
 * non-zero rate, otherwise RP1IIC_CLK_DEFAULT_HZ.  *fromClock tells which.
 */
uint64_t rp1iicClkHz(int clkError, uint64_t hz, bool *fromClock);

/*
 * The counts for bus speed busHz (RP1IIC_SPEED_*) at ic_clk rate clkHz,
 * by the formulas and I2C specification times of ig4_iic.c.  False for
 * an unknown speed or a clock for which a count does not fit 1 to 65535.
 */
bool	rp1iicTiming(uint64_t clkHz, uint32_t busHz,
	    struct rp1iicTiming *timing);

#endif /* _RP1IIC_LOGIC_H_ */
