/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The MAC address cgem(4) finds at attach.  cgem takes the first
 * non-zero SPEC_ADDR pair, else a random address (if_cgem.c:244-290).
 * Nothing before the OS writes SPEC_ADDR on the Pi 5 and no table the
 * firmware hands over carries the board's address (docs/ethernet.md), so
 * the address is, first match wins: the loader tunable hw.rp1eth.ether;
 * with hw.rp1eth.mailbox=1, the board's address from the firmware
 * mailbox (rp1eth_mbox.c); otherwise what cgem does by itself.
 *
 * With an address, rp1eth maps the GEM (memory rid 0) for a moment
 * before cgem's attach, keeps the pair it finds, writes the address,
 * and releases the mapping for cgem.  The mirror, after cgem's detach or
 * a failed attach, puts the kept pair back, so an unload with neither
 * source leaves the MAC as it would be without them.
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
#include "rp1eth_reg.h"
#include "rp1eth_var.h"

/* Map rid 0 for one access; NULL with a message when it cannot. */
static struct resource *
rp1ethMacMap(device_t dev)
{
	struct resource *res;
	int rid;

	rid = RP1_ETH_RID_MAC;
	res = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid, RF_ACTIVE);
	if (res == NULL) {
		device_printf(dev, "cannot map the MAC for its address\n");
		return (NULL);
	}
	if (rman_get_size(res) < RP1ETH_MAC_SPEC_END) {
		device_printf(dev, "MAC slot too small\n");
		bus_release_resource(dev, res);
		return (NULL);
	}
	return (res);
}

/* Bottom first, then top: the GEM matches again once top is written. */
static void
rp1ethMacWrite(struct resource *res, uint32_t bottom, uint32_t top)
{

	bus_write_4(res, RP1ETH_MAC_SPEC_BOTTOM, bottom);
	bus_write_4(res, RP1ETH_MAC_SPEC_TOP, top);
}

void
rp1ethMacAttach(device_t dev, struct rp1ethState *st)
{
	static const char *const from[] = {
		[RP1ETH_ETHER_TUNABLE] = "hw.rp1eth.ether",
		[RP1ETH_ETHER_MAILBOX] = "the firmware mailbox",
	};
	char str[RP1ETH_ETHER_STRLEN + 2];
	uint8_t mac[RP1ETH_ETHER_LEN];
	enum rp1ethEtherSource src;
	struct resource *res;
	uint32_t bottom, top;
	bool asked, set;
	int error, mboxError, mboxOn;

	/* One byte more than an address: a longer value is refused. */
	str[0] = '\0';
	set = TUNABLE_STR_FETCH("hw.rp1eth.ether", str, sizeof(str)) != 0;
	error = set ? rp1ethEtherParse(str, mac) : 0;
	if (set && error != 0)
		device_printf(dev, "hw.rp1eth.ether \"%s\" ignored: %s\n", str,
		    error == EADDRNOTAVAIL ? "zero or multicast address" :
		    "not xx:xx:xx:xx:xx:xx");
	mboxOn = 0;
	TUNABLE_INT_FETCH("hw.rp1eth.mailbox", &mboxOn);
	asked = rp1ethEtherAskMailbox(set, error, mboxOn == 1);
	mboxError = asked ? rp1ethMboxMac(dev, st, mac) : 0;
	src = rp1ethEtherSourceGet(set, error, asked, mboxError);
	if (src == RP1ETH_ETHER_FOUND)
		return;
	res = rp1ethMacMap(dev);
	if (res == NULL)
		return;
	st->macBottom = bus_read_4(res, RP1ETH_MAC_SPEC_BOTTOM);
	st->macTop = bus_read_4(res, RP1ETH_MAC_SPEC_TOP);
	rp1ethEtherToSpec(mac, &bottom, &top);
	rp1ethMacWrite(res, bottom, top);
	bus_release_resource(dev, res);
	st->macWritten = true;
	device_printf(dev, "MAC address from %s; SPEC_ADDR was %#x %#x\n",
	    from[src], st->macBottom, st->macTop);
}

/* Mirror of rp1ethMacAttach(): the pair as it was found. */
void
rp1ethMacDetach(device_t dev, struct rp1ethState *st)
{
	struct resource *res;

	rp1ethMboxDetach(st);
	if (!st->macWritten)
		return;
	st->macWritten = false;
	res = rp1ethMacMap(dev);
	if (res == NULL)
		return;
	rp1ethMacWrite(res, st->macBottom, st->macTop);
	/* Read back, so the board check needs no other tool. */
	device_printf(dev, "SPEC_ADDR put back: %#x %#x\n",
	    bus_read_4(res, RP1ETH_MAC_SPEC_BOTTOM),
	    bus_read_4(res, RP1ETH_MAC_SPEC_TOP));
	bus_release_resource(dev, res);
}
