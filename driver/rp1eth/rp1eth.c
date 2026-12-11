/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rp1eth: RP1's Ethernet MAC, a Cadence GEM_GXL, driven by the kernel's
 * own cgem(4) on the "cgem" child of the rp1 bus.
 *
 * cgem registers only on simplebus and probes only through an OF node;
 * its functions are static (sys/dev/cadence/if_cgem.c:1716-2006).  So
 * rp1eth registers on rp1 a driver class "cgem" whose base class is the
 * kernel's cgem driver, found at load in the simplebus device class.
 * Every cgem method (MII, detach internals) is inherited; rp1eth adds
 * only probe, and wraps attach and detach:
 *
 *   attach: eth_cfg set up and the PHY out of reset through rp1gpio
 *           (rp1eth_cfg.c), hw.rp1eth.ether or the mailbox's address
 *           into SPEC_ADDR (rp1eth_mac.c), OF node lent (rp1eth_of.c), cgem's attach,
 *           OF node taken back
 *   detach: cgem's detach, SPEC_ADDR as found and a kept mailbox
 *           buffer freed, PHY back in reset,
 *           eth_cfg put back
 *
 * rp1 is unchanged but for rp1OfwSetDevinfo() (driver/rp1/rp1_ofw.c).
 * docs/ethernet.md has the design and the board checks.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/kobj.h>
#include <sys/malloc.h>
#include <sys/module.h>

#include <dev/ofw/ofw_bus.h>

#include "rp1_bus.h"
#include "rp1eth_var.h"

#include "device_if.h"

/* The kernel's cgem driver, our base class; NULL until found. */
static kobj_class_t rp1ethBase[2];
static struct rp1ethState rp1ethSt;
static driver_t rp1ethDriver;

/* cgem's own method `desc`, called on our device. */
static int
rp1ethBaseCall(device_t dev, kobjop_desc_t desc)
{
	kobj_method_t *m;

	m = kobj_lookup_method(rp1ethBase[0], NULL, desc);
	return (((device_attach_t *)m->func)(dev));
}

static int
rp1ethProbe(device_t dev)
{

	/* rp1 creates exactly one child of class "cgem": the RP1 MAC. */
	if (rp1ethBase[0] == NULL)
		return (ENXIO);
	device_set_desc(dev, "RP1 Ethernet (Cadence GEM_GXL)");
	return (BUS_PROBE_DEFAULT);
}

/*
 * cgem attaches even when no PHY answers on MDIO: mii_attach() fails, cgem
 * prints one warning and the interface has no media and no link state.
 * On the Pi 5 the PHY answers at address 1 once GPIO32 is high [M], so
 * this means rp1gpio was missing or the reset did not take.
 */
static void
rp1ethPhyCheck(device_t dev)
{
	device_t *kids;
	int count, i;
	bool found;

	if (device_get_children(dev, &kids, &count) != 0)
		return;
	found = false;
	for (i = 0; i < count; i++)
		if (strcmp(device_get_name(kids[i]), "miibus") == 0)
			found = true;
	free(kids, M_TEMP);
	if (!found)
		device_printf(dev, "no PHY answered on MDIO; is it out of "
		    "reset (GPIO32 high)? see docs/ethernet.md\n");
}

static int
rp1ethAttach(device_t dev)
{
	struct rp1ethState *st = &rp1ethSt;
	struct rp1ethOf of;
	char phyMode[16];
	int error, txDelay;

	if (st->dev != NULL)
		return (EBUSY);
	strlcpy(phyMode, RP1ETH_PHY_MODE, sizeof(phyMode));
	TUNABLE_STR_FETCH("hw.rp1eth.phy_mode", phyMode, sizeof(phyMode));
	if (!rp1ethPhyModeValid(phyMode)) {
		device_printf(dev, "hw.rp1eth.phy_mode \"%s\" is not an "
		    "RGMII mode\n", phyMode);
		return (EINVAL);
	}
	txDelay = RP1ETH_TXDELAY_KEEP;
	TUNABLE_INT_FETCH("hw.rp1eth.txclkdelay", &txDelay);

	st->dev = dev;
	error = rp1ethCfgAttach(dev, st, txDelay);
	if (error != 0)
		goto fail;
	rp1ethPhyResetRelease(dev, st);
	rp1ethMacAttach(dev, st);
	error = rp1ethOfLend(dev, phyMode, &of);
	if (error != 0)
		goto fail;
	error = rp1ethBaseCall(dev, &device_attach_desc);
	rp1ethOfReturn(dev, &of);
	if (error != 0)
		goto fail;
	rp1ethPhyCheck(dev);
	return (0);

fail:
	rp1ethMacDetach(dev, st);
	rp1ethPhyResetAssert(dev, st);
	rp1ethCfgDetach(dev, st);
	st->dev = NULL;
	return (error);
}

/* Mirror of rp1ethAttach(). */
static int
rp1ethDetach(device_t dev)
{
	struct rp1ethState *st = &rp1ethSt;
	int error;

	error = rp1ethBaseCall(dev, &device_detach_desc);
	if (error != 0)
		return (error);
	rp1ethMacDetach(dev, st);
	rp1ethPhyResetAssert(dev, st);
	rp1ethCfgDetach(dev, st);
	st->dev = NULL;
	return (0);
}

/*
 * Find cgem in the simplebus class and make it our base; size is its
 * softc's.  Runs before DRIVER_MODULE registers rp1ethDriver
 * (sys/kern/subr_bus.c:5281-5290), whose own result decides the load:
 * without cgem the module loads and probe declines.
 */
static int
rp1ethFindBase(void)
{
	driver_t **list;
	devclass_t dc;
	int count, i;

	dc = devclass_find("simplebus");
	if (dc != NULL && devclass_get_drivers(dc, &list, &count) == 0) {
		for (i = 0; i < count && rp1ethBase[0] == NULL; i++)
			if (strcmp(list[i]->name, RP1_CHILD_ETH) == 0)
				rp1ethBase[0] = list[i];
		free(list, M_TEMP);
	}
	if (rp1ethBase[0] == NULL) {
		printf("rp1eth: cgem(4) is not in this kernel\n");
		return (ENOENT);
	}
	rp1ethDriver.size = rp1ethBase[0]->size;
	rp1ethDriver.baseclasses = rp1ethBase;
	return (0);
}

static int
rp1ethModevent(module_t mod __unused, int what, void *arg __unused)
{

	if (what == MOD_LOAD)
		return (rp1ethFindBase());
	return (0);
}

static device_method_t rp1ethMethods[] = {
	DEVMETHOD(device_probe,		rp1ethProbe),
	DEVMETHOD(device_attach,	rp1ethAttach),
	DEVMETHOD(device_detach,	rp1ethDetach),

	DEVMETHOD_END
};

/*
 * Class "cgem", the name of rp1's child and the class miibus attaches
 * to (if_cgem.c:2003).  Size and base class are set at load.
 */
static driver_t rp1ethDriver = {
	RP1_CHILD_ETH,
	rp1ethMethods,
	0
};

/* After cgem's DRIVER_MODULE (SI_ORDER_MIDDLE) when both load at boot. */
DRIVER_MODULE_ORDERED(rp1eth, rp1, rp1ethDriver, rp1ethModevent, NULL,
    SI_ORDER_ANY);
MODULE_DEPEND(rp1eth, rp1, RP1_BUS_VERSION, RP1_BUS_VERSION,
    RP1_BUS_VERSION);
MODULE_DEPEND(rp1eth, rp1gpio, 1, 1, 1);
MODULE_VERSION(rp1eth, 1);
