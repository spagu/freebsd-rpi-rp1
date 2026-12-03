/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * eth_cfg, RP1's wrapper around the MAC: rp1eth maps it (memory rid 1 of
 * the cgem child; cgem itself maps only rid 0, the MAC), prints what the
 * firmware left, and changes only the bits rp1ethCfgPlanMake() names.
 * Every change goes through the SET and CLR aliases, so no
 * read-modify-write is needed, and is put back at detach.  The PHY reset
 * (GPIO32, through rp1gpio) is here too: it is the other piece of board
 * set-up around cgem's attach.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/rman.h>

#include <machine/bus.h>
#include <machine/resource.h>

#include <dev/ofw/ofw_bus.h>

#include "rp1_bus.h"
#include "rp1gpio.h"
#include "rp1eth_reg.h"
#include "rp1eth_var.h"

/* Clear first, then set: KILL goes before ENABLE, and back the same way. */
static void
rp1ethCfgWrite(struct resource *res, const struct rp1ethCfgPlan *plan)
{

	if (plan->control.clr != 0)
		bus_write_4(res, RP1ETH_ALIAS_CLR + RP1ETH_CFG_CONTROL,
		    plan->control.clr);
	if (plan->clkgen.clr != 0)
		bus_write_4(res, RP1ETH_ALIAS_CLR + RP1ETH_CFG_CLKGEN,
		    plan->clkgen.clr);
	if (plan->inte.clr != 0)
		bus_write_4(res, RP1ETH_ALIAS_CLR + RP1ETH_CFG_INTE,
		    plan->inte.clr);
	if (plan->control.set != 0)
		bus_write_4(res, RP1ETH_ALIAS_SET + RP1ETH_CFG_CONTROL,
		    plan->control.set);
	if (plan->clkgen.set != 0)
		bus_write_4(res, RP1ETH_ALIAS_SET + RP1ETH_CFG_CLKGEN,
		    plan->clkgen.set);
	if (plan->inte.set != 0)
		bus_write_4(res, RP1ETH_ALIAS_SET + RP1ETH_CFG_INTE,
		    plan->inte.set);
}

int
rp1ethCfgAttach(device_t dev, struct rp1ethState *st, int txDelay)
{
	struct rp1ethCfgRegs now;
	int error, rid;

	rid = RP1_ETH_RID_CFG;
	st->cfgRes = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid,
	    RF_ACTIVE);
	if (st->cfgRes == NULL) {
		device_printf(dev, "cannot map eth_cfg\n");
		return (ENXIO);
	}
	if (rman_get_size(st->cfgRes) < RP1ETH_CFG_SIZE) {
		device_printf(dev, "eth_cfg slot too small\n");
		return (ENXIO);
	}
	now.control = bus_read_4(st->cfgRes, RP1ETH_CFG_CONTROL);
	now.clkgen = bus_read_4(st->cfgRes, RP1ETH_CFG_CLKGEN);
	now.inte = bus_read_4(st->cfgRes, RP1ETH_CFG_INTE);
	/* As found, for the board checks in docs/ethernet.md. */
	device_printf(dev, "eth_cfg CONTROL %#x STATUS %#x CLKGEN %#x "
	    "INTE %#x\n", now.control, bus_read_4(st->cfgRes,
	    RP1ETH_CFG_STATUS), now.clkgen, now.inte);
	error = rp1ethCfgPlanMake(&now, txDelay, &st->plan);
	if (error != 0) {
		device_printf(dev, "hw.rp1eth.txclkdelay %d: not -1, 0 or 1\n",
		    txDelay);
		return (error);
	}
	rp1ethCfgWrite(st->cfgRes, &st->plan);
	st->planApplied = true;
	return (0);
}

void
rp1ethCfgDetach(device_t dev, struct rp1ethState *st)
{
	struct rp1ethCfgPlan undo;

	if (st->planApplied) {
		rp1ethCfgPlanUndo(&st->plan, &undo);
		rp1ethCfgWrite(st->cfgRes, &undo);
		st->planApplied = false;
	}
	if (st->cfgRes != NULL) {
		bus_release_resource(dev, st->cfgRes);
		st->cfgRes = NULL;
	}
}

/*
 * Take the PHY out of reset through rp1gpio: GPIO32 low, then high, then
 * wait before cgem probes MDIO.  Without an attached rp1gpio the PHY stays
 * in reset; cgem attaches without media and rp1ethPhyCheck() says so.
 */
void
rp1ethPhyResetRelease(device_t dev, struct rp1ethState *st)
{
	device_t gpioDev;
	int error;

	gpioDev = rp1gpioDevice();
	if (gpioDev == NULL) {
		device_printf(dev, "rp1gpio not attached: PHY left in reset\n");
		return;
	}
	error = rp1gpioPinOut(gpioDev, RP1ETH_PHY_RESET_PIN, false);
	if (error == 0) {
		pause("rp1ethrst", MAX(1, RP1ETH_PHY_RESET_LOW_MS * hz / 1000));
		error = rp1gpioPinOut(gpioDev, RP1ETH_PHY_RESET_PIN, true);
	}
	if (error != 0) {
		device_printf(dev, "PHY reset GPIO%d not driven (%d)\n",
		    RP1ETH_PHY_RESET_PIN, error);
		return;
	}
	st->gpioDev = gpioDev;
	pause("rp1ethrst", MAX(1, RP1ETH_PHY_RESET_WAIT_MS * hz / 1000));
}

/* Mirror of rp1ethPhyResetRelease(): the PHY back in reset. */
void
rp1ethPhyResetAssert(device_t dev __unused, struct rp1ethState *st)
{

	if (st->gpioDev == NULL)
		return;
	(void)rp1gpioPinOut(st->gpioDev, RP1ETH_PHY_RESET_PIN, false);
	st->gpioDev = NULL;
}
