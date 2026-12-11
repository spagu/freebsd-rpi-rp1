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

bool
rp1ClkMaybeOn(uint32_t ctrl)
{

	/* g = 0 reads 0x2 without bit 11 and must be running [M]. */
	return (rp1ClkEnabled(ctrl) || (ctrl & RP1_CLK_CTRL_GLMUX) != 0);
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
	map[RP1_CLK_UART] = RP1_CLK_GEN_UART;
	map[RP1_CLK_PWM0] = RP1_CLK_GEN_PWM0;
}

bool
rp1ClkKept(int gen)
{

	/* clk_pwm1 drives the fan after every module is unloaded. */
	return (gen == RP1_CLK_GEN_PWM1);
}

int
rp1ClkMapValue(unsigned int clock, int gen)
{

	if (gen < 0 || gen >= RP1_CLK_GEN_COUNT)
		return (RP1_CLK_GEN_NONE);
	/* g = 0 to 2 only as clk_sys, whose generator is only read. */
	if (gen < RP1_CLK_GEN_FIXED && clock != RP1_CLK_SYS)
		return (RP1_CLK_GEN_NONE);
	/* The fan's generator is clk_pwm1's alone. */
	if (rp1ClkKept(gen) && clock != RP1_CLK_PWM1)
		return (RP1_CLK_GEN_NONE);
	return (gen);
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
rp1ClkSwitchable(const int map[], int gen, bool pwm1)
{

	/* Never written, also if a default map names them one day. */
	if (gen < RP1_CLK_GEN_FIXED)
		return (EPERM);
	/* Stopping clk_sys stops every register interface of the chip. */
	if (gen == map[RP1_CLK_SYS])
		return (EPERM);
	/* clk_pwm1 is rp1fan's own unless hw.rp1.pwm1=1 hands it over. */
	if (gen == RP1_CLK_GEN_PWM1 && !pwm1)
		return (EPERM);
	return (0);
}

int
rp1ClkDivider(uint64_t parentHz, uint64_t hz, uint32_t *divInt,
    uint32_t *divFrac)
{
	uint64_t div;

	if (hz == 0 || hz > parentHz)
		return (EINVAL);
	/* In 1/65536 steps, rounded; parent * 65536 is below 2^43. */
	div = ((parentHz << 16) + hz / 2) / hz;
	if ((div >> 16) > RP1_CLK_DIV_INT_MAX)
		return (EINVAL);
	*divInt = (uint32_t)(div >> 16);
	*divFrac = (uint32_t)(div & 0xffff) << RP1_CLK_FRAC_SHIFT;
	return (0);
}

int
rp1ClkStartStep(const uint32_t cur[3], const uint32_t want[3], bool *write)
{

	*write = false;
	if (!rp1ClkMaybeOn(cur[0])) {
		*write = true;
		return (0);
	}
	if ((cur[0] & ~RP1_CLK_CTRL_RUNNING) ==
	    (want[0] | RP1_CLK_CTRL_ENABLE) && cur[1] == want[1] &&
	    cur[2] == want[2])
		return (0);
	return (EBUSY);
}

void
rp1ClkStartUse(struct rp1ClkUse *use, int gen, bool wrote,
    const uint32_t cur[3])
{
	int i;

	if (rp1ClkKept(gen) || use->refs++ != 0)
		return;
	use->ours = wrote;
	use->saved = wrote;
	for (i = 0; i < 3; i++)
		use->old[i] = wrote ? cur[i] : 0;
}

bool
rp1ClkEnableStep(struct rp1ClkUse *use, int gen, uint32_t ctrl)
{
	bool hwOn;

	hwOn = rp1ClkMaybeOn(ctrl);
	if (rp1ClkKept(gen))
		return (!hwOn);
	if (use->refs++ != 0)
		return (false);
	use->ours = !hwOn;
	use->saved = false;
	return (use->ours);
}

int
rp1ClkDisableStep(struct rp1ClkUse *use, int gen, bool *clear,
    bool *restore)
{

	*clear = false;
	*restore = false;
	if (rp1ClkKept(gen))
		return (0);
	if (use->refs == 0)
		return (EINVAL);
	*clear = --use->refs == 0 && use->ours;
	*restore = *clear && use->saved;
	if (use->refs == 0) {
		use->ours = false;
		use->saved = false;
	}
	return (0);
}

bool
rp1ClkLeftOver(const struct rp1ClkUse *use, int gen)
{

	return (!rp1ClkKept(gen) && use->refs != 0 && use->ours);
}
