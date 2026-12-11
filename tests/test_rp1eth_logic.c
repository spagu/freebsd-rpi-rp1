/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Host tests for driver/rp1eth/rp1eth_logic.c and rp1eth_fdt.c; the
 * hw.rp1eth.ether part is in test_rp1eth_mac.c.
 */

#include <errno.h>
#include <string.h>

#include "check.h"
#include "rp1eth_logic.h"
#include "rp1eth_reg.h"

int	testEther(void);	/* test_rp1eth_mac.c */
int	testMbox(void);		/* test_rp1eth_mbox.c */

static uint32_t
get32(const uint8_t *p)
{

	return ((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 |
	    (uint32_t)p[2] << 8 | p[3]);
}

/*
 * Walk the structure block the way libfdt does and check that it is the
 * tree rp1eth means: root, one node `name`, its two properties, the ends.
 */
static void
checkTree(const uint8_t *b, size_t len, const char *name, const char *compat,
    const char *phyMode)
{
	uint32_t structOff = get32(b + 8), stringsOff = get32(b + 12);
	uint32_t structSize = get32(b + 36), off, plen;
	const char *strings = (const char *)b + stringsOff;

	CHECK(get32(b + 0) == 0xd00dfeedu);
	CHECK(get32(b + 4) == len);
	CHECK(get32(b + 16) == 40);
	CHECK(get32(b + 20) == 17 && get32(b + 24) == 16);
	CHECK(structOff % 4 == 0 && get32(b + 16) % 8 == 0);
	CHECK(structOff + structSize == stringsOff);
	CHECK(stringsOff + get32(b + 32) == len);
	/* The reservation map: one empty entry. */
	for (off = 40; off < structOff; off++)
		CHECK(b[off] == 0);

	off = structOff;
	CHECK(get32(b + off) == 1 && b[off + 4] == '\0');
	off += 8;
	CHECK(get32(b + off) == 1);
	CHECK(strcmp((const char *)b + off + 4, name) == 0);
	off += 4 + ((strlen(name) + 1 + 3) & ~3u);
	CHECK(get32(b + off) == 3);
	plen = get32(b + off + 4);
	CHECK(plen == strlen(compat) + 1);
	CHECK(strcmp(strings + get32(b + off + 8), "compatible") == 0);
	CHECK(strcmp((const char *)b + off + 12, compat) == 0);
	off += 12 + ((plen + 3) & ~3u);
	CHECK(get32(b + off) == 3);
	plen = get32(b + off + 4);
	CHECK(plen == strlen(phyMode) + 1);
	CHECK(strcmp(strings + get32(b + off + 8), "phy-mode") == 0);
	CHECK(strcmp((const char *)b + off + 12, phyMode) == 0);
	off += 12 + ((plen + 3) & ~3u);
	CHECK(get32(b + off) == 2 && get32(b + off + 4) == 2);
	CHECK(get32(b + off + 8) == 9);
	CHECK(off + 12 == stringsOff);
}

static void
testFdtBuild(void)
{
	uint8_t buf[RP1ETH_FDT_MAX];
	size_t len, need;

	len = 0;
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), RP1ETH_NODE_NAME, RP1ETH_COMPAT,
	    RP1ETH_PHY_MODE, &len) == 0);
	checkTree(buf, len, RP1ETH_NODE_NAME, RP1ETH_COMPAT, RP1ETH_PHY_MODE);
	CHECK(RP1ETH_NODE_PATH[0] == '/' &&
	    strcmp(RP1ETH_NODE_PATH + 1, RP1ETH_NODE_NAME) == 0);

	/* Lengths on and off a multiple of 4 pad the same way libfdt does. */
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), "eth", "abc",
	    "rgmii-rxid", &len) == 0);
	checkTree(buf, len, "eth", "abc", "rgmii-rxid");

	/* The longest phy-mode fits the documented maximum. */
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), RP1ETH_NODE_NAME, RP1ETH_COMPAT,
	    "rgmii-txid", &need) == 0);
	CHECK(need <= RP1ETH_FDT_MAX);

	/* Too small by one byte, and exactly large enough. */
	CHECK(rp1ethFdtBuild(buf, need - 1, RP1ETH_NODE_NAME, RP1ETH_COMPAT,
	    "rgmii-txid", &len) == ENOMEM);
	CHECK(rp1ethFdtBuild(buf, need, RP1ETH_NODE_NAME, RP1ETH_COMPAT,
	    "rgmii-txid", &len) == 0 && len == need);

	/* Missing or empty arguments. */
	CHECK(rp1ethFdtBuild(NULL, sizeof(buf), "a", "b", "c", &len) ==
	    EINVAL);
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), "a", "b", "c", NULL) ==
	    EINVAL);
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), NULL, "b", "c", &len) ==
	    EINVAL);
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), "a", NULL, "c", &len) ==
	    EINVAL);
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), "a", "b", NULL, &len) ==
	    EINVAL);
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), "", "b", "c", &len) == EINVAL);
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), "a", "", "c", &len) == EINVAL);
	CHECK(rp1ethFdtBuild(buf, sizeof(buf), "a", "b", "", &len) == EINVAL);
}

static void
testPhyMode(void)
{

	CHECK(rp1ethPhyModeValid("rgmii"));
	CHECK(rp1ethPhyModeValid("rgmii-id"));
	CHECK(rp1ethPhyModeValid("rgmii-rxid"));
	CHECK(rp1ethPhyModeValid("rgmii-txid"));
	CHECK(rp1ethPhyModeValid(RP1ETH_PHY_MODE));
	CHECK(!rp1ethPhyModeValid("sgmii"));
	CHECK(!rp1ethPhyModeValid("RGMII"));
	CHECK(!rp1ethPhyModeValid(""));
	CHECK(!rp1ethPhyModeValid(NULL));
}

/* Registers as the datasheet gives them after reset. */
static const struct rp1ethCfgRegs regsReset = {
	.control = 0,
	.clkgen = RP1ETH_CLKGEN_ENABLE,
	.inte = 0,
};

static void
testPlanReset(void)
{
	struct rp1ethCfgPlan plan, undo;

	/* After reset only the interrupt enable is missing. */
	CHECK(rp1ethCfgPlanMake(&regsReset, RP1ETH_TXDELAY_KEEP, &plan) == 0);
	CHECK(plan.control.set == 0 && plan.control.clr == 0);
	CHECK(plan.clkgen.set == 0 && plan.clkgen.clr == 0);
	CHECK(plan.inte.set == RP1ETH_INT_ETHERNET && plan.inte.clr == 0);
	CHECK(!rp1ethCfgPlanEmpty(&plan));
	rp1ethCfgPlanUndo(&plan, &undo);
	CHECK(undo.inte.clr == RP1ETH_INT_ETHERNET && undo.inte.set == 0);

	/* The transmit delay on and off. */
	CHECK(rp1ethCfgPlanMake(&regsReset, RP1ETH_TXDELAY_ON, &plan) == 0);
	CHECK(plan.clkgen.set == RP1ETH_CLKGEN_TXCLKDELEN);
	CHECK(rp1ethCfgPlanMake(&regsReset, RP1ETH_TXDELAY_OFF, &plan) == 0);
	CHECK(plan.clkgen.set == 0 && plan.clkgen.clr == 0);
	CHECK(rp1ethCfgPlanMake(&regsReset, 2, &plan) == EINVAL);
	CHECK(rp1ethCfgPlanMake(&regsReset, -2, &plan) == EINVAL);
}

static void
testPlanWorst(void)
{
	struct rp1ethCfgRegs r;
	struct rp1ethCfgPlan plan, undo;

	/* Everything off that must be on, other bits kept. */
	r.control = RP1ETH_CONTROL_MEM_PD | 0x8u;
	r.clkgen = RP1ETH_CLKGEN_KILL | RP1ETH_CLKGEN_TXCLKDELEN | 0x3u;
	r.inte = 0x1000u;
	CHECK(rp1ethCfgPlanMake(&r, RP1ETH_TXDELAY_OFF, &plan) == 0);
	CHECK(plan.control.clr == RP1ETH_CONTROL_MEM_PD &&
	    plan.control.set == 0);
	CHECK(plan.clkgen.clr ==
	    (RP1ETH_CLKGEN_KILL | RP1ETH_CLKGEN_TXCLKDELEN));
	CHECK(plan.clkgen.set == RP1ETH_CLKGEN_ENABLE);
	CHECK(plan.inte.set == RP1ETH_INT_ETHERNET && plan.inte.clr == 0);
	rp1ethCfgPlanUndo(&plan, &undo);
	CHECK(undo.control.set == RP1ETH_CONTROL_MEM_PD &&
	    undo.control.clr == 0);
	CHECK(undo.clkgen.set ==
	    (RP1ETH_CLKGEN_KILL | RP1ETH_CLKGEN_TXCLKDELEN));
	CHECK(undo.clkgen.clr == RP1ETH_CLKGEN_ENABLE);
	CHECK(undo.inte.clr == RP1ETH_INT_ETHERNET);

	/* Already as wanted: nothing to do, nothing to undo. */
	r.control = 0;
	r.clkgen = RP1ETH_CLKGEN_ENABLE | RP1ETH_CLKGEN_TXCLKDELEN;
	r.inte = RP1ETH_INT_ETHERNET;
	CHECK(rp1ethCfgPlanMake(&r, RP1ETH_TXDELAY_ON, &plan) == 0);
	CHECK(rp1ethCfgPlanEmpty(&plan));
	CHECK(rp1ethCfgPlanMake(&r, RP1ETH_TXDELAY_KEEP, &plan) == 0);
	CHECK(rp1ethCfgPlanEmpty(&plan));
	rp1ethCfgPlanUndo(&plan, &undo);
	CHECK(rp1ethCfgPlanEmpty(&undo));

	/* Each register alone makes the plan non-empty. */
	memset(&plan, 0, sizeof(plan));
	plan.control.clr = 1;
	CHECK(!rp1ethCfgPlanEmpty(&plan));
	memset(&plan, 0, sizeof(plan));
	plan.clkgen.clr = 1;
	CHECK(!rp1ethCfgPlanEmpty(&plan));
}

static void
testOfRoute(void)
{

	CHECK(rp1ethOfRouteGet(false, false, false) == RP1ETH_OF_FRESH);
	CHECK(rp1ethOfRouteGet(false, true, false) == RP1ETH_OF_FRESH);
	CHECK(rp1ethOfRouteGet(true, true, false) == RP1ETH_OF_SWAP);
	CHECK(rp1ethOfRouteGet(true, false, false) == RP1ETH_OF_NODTB);
	CHECK(rp1ethOfRouteGet(false, false, true) == RP1ETH_OF_KASSERT);
	CHECK(rp1ethOfRouteGet(true, true, true) == RP1ETH_OF_KASSERT);
}

int
main(void)
{

	testFdtBuild();
	testPhyMode();
	testPlanReset();
	testPlanWorst();
	testOfRoute();
	checkFailures += testEther();
	checkFailures += testMbox();
	return (CHECK_DONE("test_rp1eth_logic"));
}
