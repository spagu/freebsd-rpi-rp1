/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Kernel-independent parts of rp1eth (rp1eth_logic.h): PHY modes, the
 * eth_cfg plan and the OF route.  The blob is built in rp1eth_fdt.c.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <string.h>
#endif

#include "rp1eth_logic.h"
#include "rp1eth_reg.h"

bool
rp1ethPhyModeValid(const char *phyMode)
{
	static const char *const modes[] = {
		"rgmii", "rgmii-id", "rgmii-rxid", "rgmii-txid"
	};
	size_t i;

	if (phyMode == NULL)
		return (false);
	for (i = 0; i < sizeof(modes) / sizeof(modes[0]); i++)
		if (strcmp(phyMode, modes[i]) == 0)
			return (true);
	return (false);
}

/* Ask for bit `mask` to be `on` in a register now holding `now`. */
static void
want(struct rp1ethCfgChange *c, uint32_t now, uint32_t mask, bool on)
{

	if (on && (now & mask) == 0)
		c->set |= mask;
	else if (!on && (now & mask) != 0)
		c->clr |= mask;
}

int
rp1ethCfgPlanMake(const struct rp1ethCfgRegs *now, int txDelay,
    struct rp1ethCfgPlan *plan)
{

	if (txDelay != RP1ETH_TXDELAY_KEEP && txDelay != RP1ETH_TXDELAY_OFF &&
	    txDelay != RP1ETH_TXDELAY_ON)
		return (EINVAL);
	memset(plan, 0, sizeof(*plan));
	want(&plan->control, now->control, RP1ETH_CONTROL_MEM_PD, false);
	want(&plan->clkgen, now->clkgen, RP1ETH_CLKGEN_KILL, false);
	want(&plan->clkgen, now->clkgen, RP1ETH_CLKGEN_ENABLE, true);
	if (txDelay != RP1ETH_TXDELAY_KEEP)
		want(&plan->clkgen, now->clkgen, RP1ETH_CLKGEN_TXCLKDELEN,
		    txDelay == RP1ETH_TXDELAY_ON);
	want(&plan->inte, now->inte, RP1ETH_INT_ETHERNET, true);
	return (0);
}

static void
swapChange(const struct rp1ethCfgChange *c, struct rp1ethCfgChange *u)
{

	u->set = c->clr;
	u->clr = c->set;
}

void
rp1ethCfgPlanUndo(const struct rp1ethCfgPlan *plan, struct rp1ethCfgPlan *undo)
{

	swapChange(&plan->control, &undo->control);
	swapChange(&plan->clkgen, &undo->clkgen);
	swapChange(&plan->inte, &undo->inte);
}

bool
rp1ethCfgPlanEmpty(const struct rp1ethCfgPlan *plan)
{

	return ((plan->control.set | plan->control.clr | plan->clkgen.set |
	    plan->clkgen.clr | plan->inte.set | plan->inte.clr) == 0);
}

enum rp1ethOfRoute
rp1ethOfRouteGet(bool ofInUse, bool loaderDtb, bool kassert)
{

	if (kassert)
		return (RP1ETH_OF_KASSERT);
	if (!ofInUse)
		return (RP1ETH_OF_FRESH);
	if (loaderDtb)
		return (RP1ETH_OF_SWAP);
	return (RP1ETH_OF_NODTB);
}
