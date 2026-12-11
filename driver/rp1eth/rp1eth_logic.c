/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Kernel-independent parts of rp1eth (rp1eth_logic.h): PHY modes, the
 * eth_cfg plan, the OF route and the hw.rp1eth.ether address.  The blob
 * is built in rp1eth_fdt.c.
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

/* Value of one hexadecimal digit, or -1. */
static int
hexDigit(char c)
{

	if (c >= '0' && c <= '9')
		return (c - '0');
	if (c >= 'a' && c <= 'f')
		return (c - 'a' + 10);
	if (c >= 'A' && c <= 'F')
		return (c - 'A' + 10);
	return (-1);
}

int
rp1ethEtherParse(const char *s, uint8_t mac[RP1ETH_ETHER_LEN])
{
	uint8_t m[RP1ETH_ETHER_LEN];
	int hi, lo, i;

	if (s == NULL || strlen(s) != RP1ETH_ETHER_STRLEN)
		return (EINVAL);
	for (i = 0; i < RP1ETH_ETHER_LEN; i++, s += 3) {
		hi = hexDigit(s[0]);
		lo = hexDigit(s[1]);
		if (hi < 0 || lo < 0)
			return (EINVAL);
		if (i < RP1ETH_ETHER_LEN - 1 && s[2] != ':')
			return (EINVAL);
		m[i] = (uint8_t)(hi << 4 | lo);
	}
	if (!rp1ethEtherUsable(m))
		return (EADDRNOTAVAIL);
	memcpy(mac, m, sizeof(m));
	return (0);
}

bool
rp1ethEtherUsable(const uint8_t mac[RP1ETH_ETHER_LEN])
{

	return ((mac[0] & 0x01) == 0 &&
	    (mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5]) != 0);
}

enum rp1ethEtherSource
rp1ethEtherSourceGet(bool tunableSet, int tunableError, bool mboxAsked,
    int mboxError)
{

	if (tunableSet && tunableError == 0)
		return (RP1ETH_ETHER_TUNABLE);
	if (mboxAsked && mboxError == 0)
		return (RP1ETH_ETHER_MAILBOX);
	return (RP1ETH_ETHER_FOUND);
}

bool
rp1ethEtherAskMailbox(bool tunableSet, int tunableError, bool mboxOn)
{

	return (mboxOn &&
	    rp1ethEtherSourceGet(tunableSet, tunableError, false, 0) !=
	    RP1ETH_ETHER_TUNABLE);
}

void
rp1ethEtherToSpec(const uint8_t mac[RP1ETH_ETHER_LEN], uint32_t *bottom,
    uint32_t *top)
{

	*bottom = (uint32_t)mac[3] << 24 | (uint32_t)mac[2] << 16 |
	    (uint32_t)mac[1] << 8 | mac[0];
	*top = (uint32_t)mac[5] << 8 | mac[4];
}
