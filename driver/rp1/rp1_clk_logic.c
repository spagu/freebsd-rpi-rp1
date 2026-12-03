/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Kernel-independent parts of rp1's clocks; see rp1_clk_logic.h. */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#else
#include <errno.h>
#endif

#include "rp1_bus.h"
#include "rp1_clk_logic.h"
#include "rp1_reg.h"

bool
rp1ClkEnabled(uint32_t ctrl)
{

	return ((ctrl & RP1_CLK_CTRL_ENABLE) != 0);
}

uint64_t
rp1ClkParentHz(uint32_t ctrl)
{
	uint32_t src;

	/* Only the crystal is known: 0x40 in clk_pwm1's CTRL [M]. */
	src = (ctrl & RP1_CLK_CTRL_AUXSRC) >> RP1_CLK_CTRL_AUXSRC_SHIFT;
	return (src == RP1_CLK_AUXSRC_XOSC ? RP1_XOSC_HZ : 0);
}

uint64_t
rp1ClkRateHz(uint32_t ctrl, uint32_t divInt, uint32_t divFrac)
{
	uint64_t parent, div;

	parent = rp1ClkParentHz(ctrl);
	if (parent == 0 || divInt == 0)
		return (0);
	/* In 1/65536 steps; at most 2^48, parent * 65536 below 2^43. */
	div = ((uint64_t)divInt << 16) + (divFrac >> RP1_CLK_FRAC_SHIFT);
	return ((parent << 16) / div);
}

void
rp1ClkMapDefault(int map[])
{
	int i;

	for (i = 0; i < RP1_CLK_COUNT; i++)
		map[i] = RP1_CLK_GEN_NONE;
	map[RP1_CLK_PWM1] = RP1_CLK_GEN_PWM1;
}

int
rp1ClkMapValue(int gen)
{

	return (gen >= 0 && gen < RP1_CLK_GEN_COUNT ? gen : RP1_CLK_GEN_NONE);
}

int
rp1ClkGenerator(const int map[], unsigned int clock, int *gen)
{

	if (clock >= RP1_CLK_COUNT)
		return (EINVAL);
	if (map[clock] == RP1_CLK_GEN_NONE)
		return (ENOENT);
	*gen = map[clock];
	return (0);
}

int
rp1ClkSwitchable(const int map[], int gen)
{

	/* Stopping clk_sys stops every register interface of the chip. */
	if (gen == RP1_CLK_GEN_PWM1 || gen == map[RP1_CLK_SYS])
		return (EPERM);
	return (0);
}

bool
rp1ClkEnableStep(struct rp1ClkUse *use, bool hwOn)
{

	if (use->refs++ != 0)
		return (false);
	use->ours = !hwOn;
	return (use->ours);
}

int
rp1ClkDisableStep(struct rp1ClkUse *use, bool *clear)
{

	if (use->refs == 0)
		return (EINVAL);
	*clear = --use->refs == 0 && use->ours;
	if (use->refs == 0)
		use->ours = false;
	return (0);
}
