/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rp1/rp1_clk_logic.c. */

#include <errno.h>

#include "check.h"
#include "rp1_bus.h"
#include "rp1_clk_logic.h"
#include "rp1_reg.h"

/* What rp1fan writes to clk_pwm1 [M]: crystal, enabled, 8 + 0x2355/65536. */
#define	PWM1_CTRL	0x840u
#define	PWM1_DIV_INT	8u
#define	PWM1_DIV_FRAC	0x23550000u

static void
testLayout(void)
{

	/* clk_pwm1 at the offsets rp1fan writes [M]. */
	CHECK(RP1_CLK_GEN_CTRL(RP1_CLK_GEN_PWM1) == 0x84);
	CHECK(RP1_CLK_GEN_DIV_INT(RP1_CLK_GEN_PWM1) == 0x88);
	CHECK(RP1_CLK_GEN_DIV_FRAC(RP1_CLK_GEN_PWM1) == 0x8c);
	/* The last generator read ends inside the dump range of clocks.md. */
	CHECK(RP1_CLK_GEN_CTRL(RP1_CLK_GEN_COUNT - 1) == 0x1c4);
	CHECK(RP1_ALIAS_CLR + RP1_CLK_GEN_CTRL(RP1_CLK_GEN_COUNT - 1) <
	    RP1_SLOT_SIZE);
}

static void
testRate(void)
{

	CHECK(rp1ClkEnabled(PWM1_CTRL));
	CHECK(!rp1ClkEnabled(0x40));
	CHECK(rp1ClkParentHz(0x40) == 50000000u);
	CHECK(rp1ClkParentHz(PWM1_CTRL) == 50000000u);
	CHECK(rp1ClkParentHz(0) == 0);		/* source 0: unknown */
	CHECK(rp1ClkParentHz(0x20) == 0);	/* source 1: unknown */
	/* 50 MHz / 8.138 = 6.144 MHz, what the fan runs on. */
	CHECK(rp1ClkRateHz(PWM1_CTRL, PWM1_DIV_INT, PWM1_DIV_FRAC) ==
	    6144003u);
	CHECK(rp1ClkRateHz(0x40, 1, 0) == 50000000u);
	CHECK(rp1ClkRateHz(0x40, 2, 0x80000000u) == 20000000u);
	/* Fraction bits below 16 are not part of the divider. */
	CHECK(rp1ClkRateHz(0x40, 2, 0xffff) == 25000000u);
	CHECK(rp1ClkRateHz(0x40, 0, 0) == 0);	/* divider 0 [U] */
	CHECK(rp1ClkRateHz(0, 8, 0) == 0);	/* unknown parent */
	CHECK(rp1ClkRateHz(0x40, 0xffffffffu, 0xffff0000u) == 0);
}

static void
testMap(void)
{
	int map[RP1_CLK_COUNT], gen, i;

	rp1ClkMapDefault(map);
	for (i = 0; i < RP1_CLK_COUNT; i++)
		CHECK(map[i] == (i == RP1_CLK_PWM1 ? RP1_CLK_GEN_PWM1 :
		    i == RP1_CLK_UART ? RP1_CLK_GEN_UART :
		    i == RP1_CLK_PWM0 ? RP1_CLK_GEN_PWM0 : RP1_CLK_GEN_NONE));
	CHECK(rp1ClkMapValue(-1) == RP1_CLK_GEN_NONE);
	CHECK(rp1ClkMapValue(-5) == RP1_CLK_GEN_NONE);
	CHECK(rp1ClkMapValue(0) == 0);
	CHECK(rp1ClkMapValue(RP1_CLK_GEN_COUNT - 1) == RP1_CLK_GEN_COUNT - 1);
	CHECK(rp1ClkMapValue(RP1_CLK_GEN_COUNT) == RP1_CLK_GEN_NONE);

	gen = -2;
	CHECK(rp1ClkGenerator(map, RP1_CLK_COUNT, &gen) == EINVAL);
	CHECK(rp1ClkGenerator(map, RP1_CLK_SYS, &gen) == ENOENT);
	CHECK(gen == -2);
	CHECK(rp1ClkGenerator(map, RP1_CLK_PWM1, &gen) == 0);
	CHECK(gen == RP1_CLK_GEN_PWM1);
	CHECK(rp1ClkGenerator(map, RP1_CLK_UART, &gen) == 0);
	CHECK(gen == RP1_CLK_GEN_UART);
	CHECK(rp1ClkGenerator(map, RP1_CLK_PWM0, &gen) == 0);
	CHECK(gen == RP1_CLK_GEN_PWM0);
}

static void
testSwitchable(void)
{
	int map[RP1_CLK_COUNT];

	rp1ClkMapDefault(map);
	/* clk_pwm1 only when hw.rp1.pwm1=1 hands PWM1 to rp1pwm. */
	CHECK(rp1ClkSwitchable(map, RP1_CLK_GEN_PWM1, false) == EPERM);
	CHECK(rp1ClkSwitchable(map, RP1_CLK_GEN_PWM1, true) == 0);
	CHECK(rp1ClkSwitchable(map, 0, false) == 0);
	map[RP1_CLK_SYS] = 0;
	CHECK(rp1ClkSwitchable(map, 0, false) == EPERM);
	CHECK(rp1ClkSwitchable(map, 0, true) == EPERM);
	CHECK(rp1ClkSwitchable(map, 3, false) == 0);
	/* clk_sys mapped onto generator 7 by mistake stays refused. */
	map[RP1_CLK_SYS] = RP1_CLK_GEN_PWM1;
	CHECK(rp1ClkSwitchable(map, RP1_CLK_GEN_PWM1, true) == EPERM);
}

static void
testDivider(void)
{
	uint32_t divInt, divFrac;

	/* The fan's 6.144 MHz gives exactly rp1fan's words [M]. */
	CHECK(rp1ClkDivider(50000000u, 6144000u, &divInt, &divFrac) == 0);
	CHECK(divInt == PWM1_DIV_INT && divFrac == PWM1_DIV_FRAC);
	CHECK(rp1ClkRateHz(0x40, divInt, divFrac) == 6144003u);
	CHECK(rp1ClkDivider(50000000u, 50000000u, &divInt, &divFrac) == 0);
	CHECK(divInt == 1 && divFrac == 0);
	CHECK(rp1ClkDivider(50000000u, 20000000u, &divInt, &divFrac) == 0);
	CHECK(divInt == 2 && divFrac == 0x80000000u);
	divInt = divFrac = 7;
	CHECK(rp1ClkDivider(50000000u, 0, &divInt, &divFrac) == EINVAL);
	CHECK(rp1ClkDivider(50000000u, 50000001u, &divInt, &divFrac) ==
	    EINVAL);
	CHECK(divInt == 7 && divFrac == 7);
	/* Largest DIV_INT: 50 MHz / 65535 is 763 Hz; 762 needs more. */
	CHECK(rp1ClkDivider(50000000u, 763u, &divInt, &divFrac) == 0);
	CHECK(divInt == 65530u);
	CHECK(rp1ClkDivider(50000000u, 762u, &divInt, &divFrac) == EINVAL);
}

static void
testStartStep(void)
{
	const uint32_t want[3] = { 0x40, PWM1_DIV_INT, PWM1_DIV_FRAC };
	uint32_t cur[3] = { 0x40, 0, 0 };
	bool write;

	/* Stopped: write it, whatever the old words. */
	CHECK(rp1ClkStartStep(cur, want, &write) == 0 && write);
	/* Running as rp1fan set it [M]: leave it, the fan keeps running. */
	cur[0] = PWM1_CTRL;
	cur[1] = PWM1_DIV_INT;
	cur[2] = PWM1_DIV_FRAC;
	CHECK(rp1ClkStartStep(cur, want, &write) == 0 && !write);
	/* As the board reads it [M]: bit 28 set by the chip, still a match. */
	cur[0] = PWM1_CTRL | RP1_CLK_CTRL_ENABLE | RP1_CLK_CTRL_RUNNING;
	CHECK(rp1ClkStartStep(cur, want, &write) == 0 && !write);
	/* Running otherwise: somebody else's, refused. */
	cur[2] = 0;
	CHECK(rp1ClkStartStep(cur, want, &write) == EBUSY && !write);
	cur[2] = PWM1_DIV_FRAC;
	cur[1] = 9;
	CHECK(rp1ClkStartStep(cur, want, &write) == EBUSY && !write);
	cur[1] = PWM1_DIV_INT;
	cur[0] = 0x820;		/* another source */
	CHECK(rp1ClkStartStep(cur, want, &write) == EBUSY && !write);
}

static void
testUse(void)
{
	struct rp1ClkUse use = { 0, false, false, { 0, 0, 0 } };
	bool clear, restore;

	/* Off at first enable: rp1 starts it and stops it at the end. */
	CHECK(rp1ClkEnableStep(&use, false));
	CHECK(use.ours && use.refs == 1 && !use.saved);
	CHECK(!rp1ClkEnableStep(&use, true));
	CHECK(use.refs == 2);
	CHECK(rp1ClkDisableStep(&use, &clear, &restore) == 0 && !clear &&
	    !restore);
	CHECK(rp1ClkDisableStep(&use, &clear, &restore) == 0 && clear &&
	    !restore);
	CHECK(use.refs == 0 && !use.ours);
	CHECK(rp1ClkDisableStep(&use, &clear, &restore) == EINVAL);

	/* Already on: the firmware's, never stopped by rp1. */
	CHECK(!rp1ClkEnableStep(&use, true));
	CHECK(!use.ours);
	CHECK(rp1ClkDisableStep(&use, &clear, &restore) == 0 && !clear &&
	    !restore);
	CHECK(use.refs == 0);
}

static void
testStartUse(void)
{
	/* A stopped generator as the firmware leaves g = 6 [M]. */
	const uint32_t cur[3] = { 0x01000000u, 1, 0 };
	struct rp1ClkUse use = { 0, false, false, { 0, 0, 0 } };
	bool clear, restore;

	/* clk_pwm1 is the fan's: never counted, never stopped. */
	CHECK(rp1ClkStartKept(RP1_CLK_GEN_PWM1));
	CHECK(!rp1ClkStartKept(RP1_CLK_GEN_UART));
	CHECK(!rp1ClkStartKept(RP1_CLK_GEN_NONE));

	/* Written by rp1ClockStart(): stopped and put back at the end. */
	rp1ClkStartUse(&use, true, cur);
	CHECK(use.refs == 1 && use.ours && use.saved);
	CHECK(use.old[0] == cur[0] && use.old[1] == 1 && use.old[2] == 0);
	/* A second user (enable) does not change who started it. */
	CHECK(!rp1ClkEnableStep(&use, true));
	CHECK(use.refs == 2 && use.ours && use.saved);
	CHECK(rp1ClkDisableStep(&use, &clear, &restore) == 0 && !clear &&
	    !restore);
	CHECK(rp1ClkDisableStep(&use, &clear, &restore) == 0 && clear &&
	    restore);
	CHECK(use.refs == 0 && !use.ours && !use.saved);

	/* Found running with the same words: counted, never stopped. */
	rp1ClkStartUse(&use, false, cur);
	CHECK(use.refs == 1 && !use.ours && !use.saved);
	CHECK(use.old[0] == 0);
	/* A second start counts without taking it over. */
	rp1ClkStartUse(&use, true, cur);
	CHECK(use.refs == 2 && !use.ours && !use.saved);
	CHECK(rp1ClkDisableStep(&use, &clear, &restore) == 0 && !clear);
	CHECK(rp1ClkDisableStep(&use, &clear, &restore) == 0 && !clear &&
	    !restore);
	CHECK(use.refs == 0);
}

int
main(void)
{

	testLayout();
	testRate();
	testMap();
	testSwitchable();
	testDivider();
	testStartStep();
	testUse();
	testStartUse();
	return (CHECK_DONE("test_rp1_clk_logic"));
}
