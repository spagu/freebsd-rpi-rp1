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
		    RP1_CLK_GEN_NONE));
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
}

static void
testSwitchable(void)
{
	int map[RP1_CLK_COUNT];

	rp1ClkMapDefault(map);
	CHECK(rp1ClkSwitchable(map, RP1_CLK_GEN_PWM1) == EPERM);
	CHECK(rp1ClkSwitchable(map, 0) == 0);
	map[RP1_CLK_SYS] = 0;
	CHECK(rp1ClkSwitchable(map, 0) == EPERM);
	CHECK(rp1ClkSwitchable(map, 3) == 0);
}

static void
testUse(void)
{
	struct rp1ClkUse use = { 0, false };
	bool clear;

	/* Off at first enable: rp1 starts it and stops it at the end. */
	CHECK(rp1ClkEnableStep(&use, false));
	CHECK(use.ours && use.refs == 1);
	CHECK(!rp1ClkEnableStep(&use, true));
	CHECK(use.refs == 2);
	CHECK(rp1ClkDisableStep(&use, &clear) == 0 && !clear);
	CHECK(rp1ClkDisableStep(&use, &clear) == 0 && clear);
	CHECK(use.refs == 0 && !use.ours);
	CHECK(rp1ClkDisableStep(&use, &clear) == EINVAL);

	/* Already on: the firmware's, never stopped by rp1. */
	CHECK(!rp1ClkEnableStep(&use, true));
	CHECK(!use.ours);
	CHECK(rp1ClkDisableStep(&use, &clear) == 0 && !clear);
	CHECK(use.refs == 0);
}

int
main(void)
{

	testLayout();
	testRate();
	testMap();
	testSwitchable();
	testUse();
	return (CHECK_DONE("test_rp1_clk_logic"));
}
