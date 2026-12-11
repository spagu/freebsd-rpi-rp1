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
	CHECK(rp1ClkMapValue(RP1_CLK_UART, -1) == RP1_CLK_GEN_NONE);
	CHECK(rp1ClkMapValue(RP1_CLK_UART, -5) == RP1_CLK_GEN_NONE);
	CHECK(rp1ClkMapValue(RP1_CLK_UART, 3) == 3);
	CHECK(rp1ClkMapValue(RP1_CLK_UART, RP1_CLK_GEN_COUNT - 1) ==
	    RP1_CLK_GEN_COUNT - 1);
	CHECK(rp1ClkMapValue(RP1_CLK_UART, RP1_CLK_GEN_COUNT) ==
	    RP1_CLK_GEN_NONE);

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
	CHECK(rp1ClkSwitchable(map, 3, false) == 0);
	map[RP1_CLK_SYS] = 3;
	CHECK(rp1ClkSwitchable(map, 3, false) == EPERM);
	CHECK(rp1ClkSwitchable(map, 3, true) == EPERM);
	CHECK(rp1ClkSwitchable(map, 8, false) == 0);
	/* g = 0 to 2 never, whatever the map says [M]. */
	rp1ClkMapDefault(map);
	CHECK(rp1ClkSwitchable(map, 0, false) == EPERM);
	CHECK(rp1ClkSwitchable(map, 1, true) == EPERM);
	CHECK(rp1ClkSwitchable(map, 2, true) == EPERM);
	CHECK(rp1ClkSwitchable(map, RP1_CLK_GEN_FIXED, false) == 0);
	map[RP1_CLK_SYS] = 0;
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

/* A counted generator: clk_pwm0's. */
#define	GEN	RP1_CLK_GEN_PWM0

static void
testUse(void)
{
	struct rp1ClkUse use = { 0, false, false, { 0, 0, 0 } };
	bool clear, restore;

	/* Off at first enable: rp1 starts it and stops it at the end. */
	CHECK(rp1ClkEnableStep(&use, GEN, 0));
	CHECK(use.ours && use.refs == 1 && !use.saved);
	CHECK(rp1ClkLeftOver(&use, GEN));
	CHECK(!rp1ClkEnableStep(&use, GEN, PWM1_CTRL));
	CHECK(use.refs == 2);
	CHECK(rp1ClkDisableStep(&use, GEN, &clear, &restore) == 0 &&
	    !clear && !restore);
	CHECK(rp1ClkDisableStep(&use, GEN, &clear, &restore) == 0 &&
	    clear && !restore);
	CHECK(use.refs == 0 && !use.ours);
	CHECK(!rp1ClkLeftOver(&use, GEN));
	CHECK(rp1ClkDisableStep(&use, GEN, &clear, &restore) == EINVAL);

	/* Already on: the firmware's, never stopped by rp1. */
	CHECK(!rp1ClkEnableStep(&use, GEN, PWM1_CTRL));
	CHECK(!use.ours);
	CHECK(!rp1ClkLeftOver(&use, GEN));
	CHECK(rp1ClkDisableStep(&use, GEN, &clear, &restore) == 0 &&
	    !clear && !restore);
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
	CHECK(rp1ClkKept(RP1_CLK_GEN_PWM1));
	CHECK(!rp1ClkKept(RP1_CLK_GEN_UART));
	CHECK(!rp1ClkKept(RP1_CLK_GEN_NONE));

	/* Written by rp1ClockStart(): stopped and put back at the end. */
	rp1ClkStartUse(&use, GEN, true, cur);
	CHECK(use.refs == 1 && use.ours && use.saved);
	CHECK(use.old[0] == cur[0] && use.old[1] == 1 && use.old[2] == 0);
	/* A second user (enable) does not change who started it. */
	CHECK(!rp1ClkEnableStep(&use, GEN, PWM1_CTRL));
	CHECK(use.refs == 2 && use.ours && use.saved);
	CHECK(rp1ClkDisableStep(&use, GEN, &clear, &restore) == 0 &&
	    !clear && !restore);
	CHECK(rp1ClkDisableStep(&use, GEN, &clear, &restore) == 0 &&
	    clear && restore);
	CHECK(use.refs == 0 && !use.ours && !use.saved);

	/* Found running with the same words: counted, never stopped. */
	rp1ClkStartUse(&use, GEN, false, cur);
	CHECK(use.refs == 1 && !use.ours && !use.saved);
	CHECK(use.old[0] == 0);
	/* A second start counts without taking it over. */
	rp1ClkStartUse(&use, GEN, true, cur);
	CHECK(use.refs == 2 && !use.ours && !use.saved);
	CHECK(rp1ClkDisableStep(&use, GEN, &clear, &restore) == 0 && !clear);
	CHECK(rp1ClkDisableStep(&use, GEN, &clear, &restore) == 0 &&
	    !clear && !restore);
	CHECK(use.refs == 0);
}

/*
 * hw.rp1.pwm1=1 lets generator 7 through rp1ClkSwitchable(); with it off
 * at the first enable rp1 must still never clear its bit, neither at the
 * last disable nor at detach with a user left over.
 */
static void
testKeptEnable(void)
{
	struct rp1ClkUse use = { 0, false, false, { 0, 0, 0 } };
	int map[RP1_CLK_COUNT];
	bool clear, restore;

	rp1ClkMapDefault(map);
	CHECK(rp1ClkSwitchable(map, RP1_CLK_GEN_PWM1, true) == 0);

	/* Off: the enable sets the bit, but nobody is counted on it. */
	CHECK(rp1ClkEnableStep(&use, RP1_CLK_GEN_PWM1, 0));
	CHECK(use.refs == 0 && !use.ours);
	CHECK(!rp1ClkEnableStep(&use, RP1_CLK_GEN_PWM1, PWM1_CTRL));
	CHECK(use.refs == 0 && !use.ours);
	/* The disable leaves the fan's clock running. */
	clear = restore = true;
	CHECK(rp1ClkDisableStep(&use, RP1_CLK_GEN_PWM1, &clear,
	    &restore) == 0 && !clear && !restore);
	clear = restore = true;
	CHECK(rp1ClkDisableStep(&use, RP1_CLK_GEN_PWM1, &clear,
	    &restore) == 0 && !clear && !restore);
	/* Detach with the enable never undone: still left alone. */
	CHECK(rp1ClkEnableStep(&use, RP1_CLK_GEN_PWM1, 0));
	CHECK(!rp1ClkLeftOver(&use, RP1_CLK_GEN_PWM1));

	/* Even a use record that claims rp1 started it is not acted on. */
	use.refs = 1;
	use.ours = use.saved = true;
	CHECK(!rp1ClkLeftOver(&use, RP1_CLK_GEN_PWM1));
	clear = restore = true;
	CHECK(rp1ClkDisableStep(&use, RP1_CLK_GEN_PWM1, &clear,
	    &restore) == 0 && !clear && !restore);
	CHECK(use.refs == 1);
}

/*
 * The legitimate case: with hw.rp1.pwm1=1 rp1pwm starts a stopped
 * clk_pwm1 at 6.144 MHz; the start is allowed and never undone.
 */
static void
testKeptStart(void)
{
	const uint32_t cur[3] = { 0x40, 0, 0 };
	struct rp1ClkUse use = { 0, false, false, { 0, 0, 0 } };
	uint32_t want[3];
	int map[RP1_CLK_COUNT], gen;
	bool clear, restore, write;

	rp1ClkMapDefault(map);
	CHECK(rp1ClkGenerator(map, RP1_CLK_PWM1, &gen) == 0 &&
	    gen == RP1_CLK_GEN_PWM1);
	CHECK(rp1ClkSwitchable(map, gen, true) == 0);
	want[0] = 0x40;
	CHECK(rp1ClkDivider(50000000u, 6144000u, &want[1], &want[2]) == 0);
	CHECK(rp1ClkStartStep(cur, want, &write) == 0 && write);
	rp1ClkStartUse(&use, gen, write, cur);
	CHECK(use.refs == 0 && !use.ours && !use.saved);
	CHECK(!rp1ClkLeftOver(&use, gen));
	clear = restore = true;
	CHECK(rp1ClkDisableStep(&use, gen, &clear, &restore) == 0 &&
	    !clear && !restore);
}

/* No tunable maps another clock id onto the fan's generator. */
static void
testMapKept(void)
{
	struct rp1ClkUse use = { 0, false, false, { 0, 0, 0 } };
	int map[RP1_CLK_COUNT], gen;
	bool clear, restore;

	CHECK(rp1ClkMapValue(RP1_CLK_SYS, RP1_CLK_GEN_PWM1) ==
	    RP1_CLK_GEN_NONE);
	CHECK(rp1ClkMapValue(RP1_CLK_UART, RP1_CLK_GEN_PWM1) ==
	    RP1_CLK_GEN_NONE);
	CHECK(rp1ClkMapValue(RP1_CLK_PWM0, RP1_CLK_GEN_PWM1) ==
	    RP1_CLK_GEN_NONE);
	CHECK(rp1ClkMapValue(RP1_CLK_PWM1, RP1_CLK_GEN_PWM1) ==
	    RP1_CLK_GEN_PWM1);
	CHECK(rp1ClkMapValue(RP1_CLK_UART, RP1_CLK_GEN_PWM1 + 1) ==
	    RP1_CLK_GEN_PWM1 + 1);

	/* hw.rp1.clock.uart=7: no generator, so rp1uart gets ENOENT. */
	rp1ClkMapDefault(map);
	map[RP1_CLK_UART] = rp1ClkMapValue(RP1_CLK_UART, RP1_CLK_GEN_PWM1);
	CHECK(rp1ClkGenerator(map, RP1_CLK_UART, &gen) == ENOENT);
	/* Had it got through, enable and unload still leave it running. */
	CHECK(rp1ClkEnableStep(&use, RP1_CLK_GEN_PWM1, 0));
	CHECK(rp1ClkDisableStep(&use, RP1_CLK_GEN_PWM1, &clear,
	    &restore) == 0 && !clear && !restore);
}

/*
 * Generators 0 to 2 [M]: g = 0 reads CTRL 0x2 without bit 11 and is the
 * leading clk_sys candidate, g = 1 and 2 do not take bit 11.  No tunable
 * but hw.rp1.clock.sys names them, and nothing ever writes them.
 */
static void
testFixed(void)
{
	const uint32_t want[3] = { 0x40, 1, 0 };
	uint32_t cur[3] = { 0x2, 1, 0 };	/* g = 0 as read [M] */
	struct rp1ClkUse use = { 0, false, false, { 0, 0, 0 } };
	int map[RP1_CLK_COUNT], g, gen;
	bool write;

	for (g = 0; g < RP1_CLK_GEN_FIXED; g++) {
		CHECK(rp1ClkMapValue(RP1_CLK_PWM0, g) == RP1_CLK_GEN_NONE);
		CHECK(rp1ClkMapValue(RP1_CLK_UART, g) == RP1_CLK_GEN_NONE);
		CHECK(rp1ClkMapValue(RP1_CLK_PWM1, g) == RP1_CLK_GEN_NONE);
		/* clk_sys: read-only, for rp1ClockRate(). */
		CHECK(rp1ClkMapValue(RP1_CLK_SYS, g) == g);
	}
	CHECK(rp1ClkMapValue(RP1_CLK_PWM0, RP1_CLK_GEN_FIXED) ==
	    RP1_CLK_GEN_FIXED);

	/* hw.rp1.clock.pwm0=0 then rp1pwm: no generator, nothing written. */
	rp1ClkMapDefault(map);
	map[RP1_CLK_PWM0] = rp1ClkMapValue(RP1_CLK_PWM0, 0);
	CHECK(rp1ClkGenerator(map, RP1_CLK_PWM0, &gen) == ENOENT);
	/* hw.rp1.clock.sys=0: the rate can be read, never switched. */
	map[RP1_CLK_SYS] = rp1ClkMapValue(RP1_CLK_SYS, 0);
	CHECK(rp1ClkGenerator(map, RP1_CLK_SYS, &gen) == 0 && gen == 0);
	CHECK(rp1ClkSwitchable(map, gen, true) == EPERM);

	/* A source in CTRL [1:0] without bit 11: maybe running, refused. */
	CHECK(rp1ClkStartStep(cur, want, &write) == EBUSY && !write);
	cur[0] = 0x1;
	CHECK(rp1ClkStartStep(cur, want, &write) == EBUSY && !write);
	cur[0] = 0x3 | 0x40;
	CHECK(rp1ClkStartStep(cur, want, &write) == EBUSY && !write);
	/* The enable takes it as running: no write, never stopped. */
	CHECK(!rp1ClkEnableStep(&use, GEN, 0x2));
	CHECK(use.refs == 1 && !use.ours);
	CHECK(!rp1ClkLeftOver(&use, GEN));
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
	testKeptEnable();
	testKeptStart();
	testMapKept();
	testFixed();
	return (CHECK_DONE("test_rp1_clk_logic"));
}
