/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State shared by rp1eth.c (newbus, module), rp1eth_cfg.c (the eth_cfg
 * wrapper) and rp1eth_of.c (the Open Firmware node lent to cgem(4)).
 * Kernel only; needs <sys/param.h>, <sys/bus.h> and
 * <dev/ofw/ofw_bus.h> first.
 *
 * The softc of the device is cgem's own (rp1eth's class inherits
 * cgem's), so rp1eth keeps its state outside it: one RP1 chip, one
 * Ethernet MAC, one rp1ethState.
 */

#ifndef _RP1ETH_VAR_H_
#define	_RP1ETH_VAR_H_

#include "rp1eth_logic.h"

struct rp1ethState {
	device_t		dev;		/* attached or attaching */
	struct resource		*cfgRes;	/* eth_cfg, memory rid 1 */
	struct rp1ethCfgPlan	plan;		/* written to eth_cfg */
	bool			planApplied;
};

/* The Open Firmware layer as rp1eth borrows it around cgem's attach. */
struct rp1ethOf {
	enum rp1ethOfRoute	route;
	vm_offset_t		loaderDtb;	/* tree to put back, SWAP */
	bool			installed;	/* our tree is the OF tree */
	bool			lent;		/* devinfo lent to rp1 */
	struct ofw_bus_devinfo	obd;
};

/* eth_cfg (rp1eth_cfg.c); detach is safe after any attach. */
int	rp1ethCfgAttach(device_t dev, struct rp1ethState *st, int txDelay);
void	rp1ethCfgDetach(device_t dev, struct rp1ethState *st);

/* The OF node (rp1eth_of.c); return is safe after any lend. */
int	rp1ethOfLend(device_t dev, const char *phyMode, struct rp1ethOf *of);
void	rp1ethOfReturn(device_t dev, struct rp1ethOf *of);

#endif /* _RP1ETH_VAR_H_ */
