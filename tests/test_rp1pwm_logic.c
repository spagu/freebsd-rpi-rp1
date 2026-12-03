/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rp1pwm/rp1pwm_logic.c. */

#include <errno.h>

#include "check.h"
#include "rp1pwm.h"
#include "rp1pwm_logic.h"
#include "rp1pwm_reg.h"

/* clk_pwm1 as rp1 decodes rp1fan's words [M]. */
#define	PWM1_RATE	6144003u

static void
testLayout(void)
{

	/* Table 25: channel 3 is where rp1fan writes the fan [M]. */
	CHECK(RP1PWM_CHAN_CTRL(0) == 0x14);
	CHECK(RP1PWM_CHAN_RANGE(0) == 0x18);
	CHECK(RP1PWM_CHAN_PHASE(0) == 0x1c);
	CHECK(RP1PWM_CHAN_DUTY(0) == 0x20);
	CHECK(RP1PWM_CHAN_CTRL(3) == 0x44);
	CHECK(RP1PWM_CHAN_RANGE(3) == 0x48);
	CHECK(RP1PWM_CHAN_DUTY(3) == 0x50);
	CHECK(RP1PWM_CHAN_PHASE(2) == 0x3c);	/* fan speed on PWM1 */
	CHECK(RP1PWM_CHAN_DUTY(RP1PWM_CHANNELS - 1) < RP1PWM_INTS);
	CHECK(RP1PWM_REG_SIZE == RP1PWM_INTS + 4);
	CHECK(rp1pwmChanValid(0) && rp1pwmChanValid(3));
	CHECK(!rp1pwmChanValid(4) && !rp1pwmChanValid(~0u));
}

static void
testTicks(void)
{
	uint32_t t;

	t = 99;
	CHECK(rp1pwmNsToTicks(0, 1000, &t) == EINVAL && t == 99);
	CHECK(rp1pwmNsToTicks(50000000u, 1000, &t) == 0 && t == 50);
	CHECK(rp1pwmNsToTicks(50000000u, 9, &t) == 0 && t == 0);
	CHECK(rp1pwmNsToTicks(50000000u, 10, &t) == 0 && t == 1);
	CHECK(rp1pwmNsToTicks(50000000u, UINT32_MAX, &t) == 0 &&
	    t == 214748365u);
	/* A rate no clock gives, only to reach the 32-bit limit. */
	CHECK(rp1pwmNsToTicks(4000000000u, UINT32_MAX, &t) == ERANGE);
	/* Over 2^32 Hz the 64-bit product could overflow: refused. */
	t = 99;
	CHECK(rp1pwmNsToTicks(UINT32_MAX, 1000, &t) == 0);
	CHECK(rp1pwmNsToTicks((uint64_t)UINT32_MAX + 1, 1000, &t) == EINVAL &&
	    t != 0);
	/* The fan's 255-tick period, about 24 kHz. */
	CHECK(rp1pwmNsToTicks(PWM1_RATE, 41504, &t) == 0 && t == 255);

	CHECK(rp1pwmTicksToNs(0, 5) == 0);
	CHECK(rp1pwmTicksToNs(50000000u, 50) == 1000);
	CHECK(rp1pwmTicksToNs(PWM1_RATE, 255) == 41504);
	CHECK(rp1pwmTicksToNs(1, UINT32_MAX) == UINT32_MAX);
}

static void
testConfig(void)
{
	uint32_t r, d, s;

	r = d = 7;
	CHECK(rp1pwmConfigTicks(50000000u, 1000, 1001, &r, &d) == EINVAL);
	CHECK(rp1pwmConfigTicks(0, 1000, 500, &r, &d) == EINVAL);
	CHECK(rp1pwmConfigTicks(50000000u, 9, 0, &r, &d) == EINVAL);
	CHECK(rp1pwmConfigTicks(4000000000u, UINT32_MAX, 0, &r, &d) ==
	    ERANGE);
	CHECK(rp1pwmConfigTicks(4000000000u, UINT32_MAX - 1, UINT32_MAX - 1,
	    &r, &d) == ERANGE);
	CHECK(r == 7 && d == 7);
	CHECK(rp1pwmConfigTicks(50000000u, 20000000u, 1500000u, &r, &d) ==
	    0);
	CHECK(r == 1000000u && d == 75000u);
	CHECK(rp1pwmConfigTicks(50000000u, 1000, 0, &r, &d) == 0);
	CHECK(r == 50 && d == 0);
	CHECK(rp1pwmConfigTicks(50000000u, 1000, 1000, &r, &d) == 0);
	CHECK(r == 50 && d == 50);
	/* Every fan speed s of 255 comes out as s ticks. */
	for (s = 0; s <= 255; s++) {
		CHECK(rp1pwmConfigTicks(PWM1_RATE, 41504, s * 41504 / 255,
		    &r, &d) == 0);
		CHECK(r == 255 && d == s);
	}
}

static void
testCtrl(void)
{

	/* rp1fan's fan channel [M]: 0x101 with INVERT. */
	CHECK(rp1pwmCtrlValue(0, true) == 0x109);
	CHECK(rp1pwmCtrlValue(0x109, true) == 0x109);
	CHECK(rp1pwmCtrlValue(0x109, false) == 0x101);
	/* Reset value: FIFO_POP 1, mode 0. */
	CHECK(rp1pwmCtrlValue(RP1PWM_CTRL_FIFO_POP, false) == 0x101);
	/* Bind, FIFO, sigma-delta, dither and other modes are cleared. */
	CHECK(rp1pwmCtrlValue(RP1PWM_CTRL_LOW, false) == 0x101);
	/* Bits 31:9 stay. */
	CHECK(rp1pwmCtrlValue(0xabcdf000u, false) == 0xabcdf101u);
	CHECK(RP1PWM_FLAG_INVERTED == 1);
}

static void
testGlobal(void)
{

	CHECK(rp1pwmGlobalValue(0, 0, true) == 0x80000001u);
	CHECK(rp1pwmGlobalValue(0x8, 2, true) == 0x8000000cu);
	/* Turning one channel off leaves the fan's on. */
	CHECK(rp1pwmGlobalValue(0xc, 2, false) == 0x80000008u);
	CHECK(rp1pwmGlobalValue(0x8, 3, false) == 0x80000000u);
	CHECK(rp1pwmGlobalValue(0x80000000u, 1, false) == 0x80000000u);
}

static void
testDetach(void)
{

	CHECK(rp1pwmDetachMask(RP1PWM_PWM0, 0xf) == 0xf);
	CHECK(rp1pwmDetachMask(RP1PWM_PWM0, 0x8) == 0x8);
	CHECK(rp1pwmDetachMask(RP1PWM_PWM0, 0xf0) == 0);
	/* PWM1: the fan channel always stays as it is. */
	CHECK(rp1pwmDetachMask(RP1PWM_PWM1, 0xf) == 0x7);
	CHECK(rp1pwmDetachMask(RP1PWM_PWM1, 0x8) == 0);
	CHECK(rp1pwmDetachMask(RP1PWM_PWM1, 0x2) == 0x2);
}

static void
testRate(void)
{
	bool known;

	CHECK(rp1pwmRate(RP1PWM_PWM1, 0, PWM1_RATE, &known) == PWM1_RATE &&
	    known);
	CHECK(rp1pwmRate(RP1PWM_PWM0, ENOENT, 0, &known) ==
	    RP1PWM_FALLBACK_HZ && !known);
	CHECK(rp1pwmRate(RP1PWM_PWM0, ENXIO, 5, &known) ==
	    RP1PWM_FALLBACK_HZ && !known);
	CHECK(rp1pwmRate(RP1PWM_PWM0, 0, 0, &known) == RP1PWM_FALLBACK_HZ &&
	    !known);
	/* PWM1 never falls back to the crystal: it is the fan's 6.144 MHz. */
	CHECK(rp1pwmRate(RP1PWM_PWM1, ENXIO, 0, &known) == RP1PWM_PWM1_HZ &&
	    !known);
	CHECK(RP1PWM_FALLBACK_HZ == 50000000u);
	CHECK(RP1PWM_PWM1_HZ == 6144000u);
}

int
main(void)
{

	testLayout();
	testTicks();
	testConfig();
	testCtrl();
	testGlobal();
	testDetach();
	testRate();
	return (CHECK_DONE("test_rp1pwm_logic"));
}
