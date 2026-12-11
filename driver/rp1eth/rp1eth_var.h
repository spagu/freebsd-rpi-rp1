/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State shared by rp1eth.c (newbus, module), rp1eth_cfg.c (the eth_cfg
 * wrapper), rp1eth_mac.c (the MAC address), rp1eth_mbox.c (the board's
 * address from the firmware mailbox) and rp1eth_of.c (the Open Firmware
 * node lent to cgem(4)).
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
	device_t		gpioDev;	/* rp1gpio, PHY out of reset */
	bool			macWritten;	/* an address written */
	uint32_t		macBottom;	/* SPEC_ADDR pair as found */
	uint32_t		macTop;
	uint32_t		*mboxBuf;	/* kept: reply not seen */
};

/*
 * The PHY's reset line: RP1 GPIO32 (bank 1, entry 4), active low [M]
 * (docs/ethernet.md).  The firmware leaves it undriven with its pad's
 * pull-down on, so the PHY stays in reset until rp1eth drives it high.
 * Hold low, then wait after the release before cgem probes MDIO; both
 * times are not from a datasheet [U] and are long enough on the board.
 */
#define	RP1ETH_PHY_RESET_PIN	32
#define	RP1ETH_PHY_RESET_LOW_MS	10
#define	RP1ETH_PHY_RESET_WAIT_MS	150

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

/* The PHY reset (rp1eth_cfg.c); out is safe after any in. */
void	rp1ethPhyResetRelease(device_t dev, struct rp1ethState *st);
void	rp1ethPhyResetAssert(device_t dev, struct rp1ethState *st);

/* The MAC address (rp1eth_mac.c); detach is safe after any attach. */
void	rp1ethMacAttach(device_t dev, struct rp1ethState *st);
void	rp1ethMacDetach(device_t dev, struct rp1ethState *st);

/*
 * The board's address from the firmware mailbox (rp1eth_mbox.c): 0 and
 * the address, or an errno after a console message.  Detach frees what
 * a failed exchange kept and is safe after any call.
 */
int	rp1ethMboxMac(device_t dev, struct rp1ethState *st,
	    uint8_t mac[RP1ETH_ETHER_LEN]);
void	rp1ethMboxDetach(struct rp1ethState *st);

/* The OF node (rp1eth_of.c); return is safe after any lend. */
int	rp1ethOfLend(device_t dev, const char *phyMode, struct rp1ethOf *of);
void	rp1ethOfReturn(device_t dev, struct rp1ethOf *of);

#endif /* _RP1ETH_VAR_H_ */
