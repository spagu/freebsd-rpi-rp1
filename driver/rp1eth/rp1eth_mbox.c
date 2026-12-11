/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The board's MAC address from the firmware mailbox: kernel glue of
 * rp1eth_mbox_logic.c, off unless hw.rp1eth.mailbox is 1.  Not run on the
 * board yet.
 *
 * One exchange at attach, before cgem's attach, and only when:
 *  - the SMBIOS product is the board whose mailbox facts were measured
 *    (addresses and their source in rp1eth_mbox.h; nothing else is mapped);
 *  - no other mailbox client is attached: rpifreq (freebsd-rpi-soc) or the
 *    tree's mbox.  The clients share no lock, and each drops unread replies
 *    before its own request, so two at once can lose each other's reply.
 *    rpifreq's exchanges run at any time (cpufreq), so rp1eth stays away
 *    while it is attached; rp1eth's own exchange runs inside attach, and a
 *    kldload of rpifreq, whose attach runs under the same kld_sx, cannot
 *    start until it is over (sys/kern/kern_linker.c).
 *
 * Start and stop: buffer (contigmalloc, first GiB), mapping of the block;
 * the mapping goes right after the exchange.  The buffer goes too when
 * the firmware has handed it back; otherwise the firmware may still write
 * to it, so it is kept until detach (rp1ethMboxDetach).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/malloc.h>

#include <vm/vm.h>
#include <vm/pmap.h>

#include <machine/bus.h>
#include <machine/cpufunc.h>

#include <dev/ofw/ofw_bus.h>

#include "rp1eth_mbox.h"
#include "rp1eth_var.h"

#define	RP1ETH_MBOX_POLL_LIMIT	200000u		/* about 0.2 s at 1 us each */

static MALLOC_DEFINE(M_RP1ETH, "rp1eth", "rp1eth mailbox buffer");

static void
rp1ethMboxDelay(uint32_t us)
{

	DELAY(us);
}

/* An attached device of class `name`, if any. */
static bool
rp1ethMboxClientAttached(const char *name)
{
	devclass_t dc;
	device_t d;
	int i;

	dc = devclass_find(name);
	if (dc == NULL)
		return (false);
	for (i = 0; i < devclass_get_maxunit(dc); i++) {
		d = devclass_get_device(dc, i);
		if (d != NULL && device_is_attached(d))
			return (true);
	}
	return (false);
}

/* Whether this board and this moment allow the exchange; says why not. */
static bool
rp1ethMboxAllowed(device_t dev)
{
	char *product;
	bool ok;

	product = kern_getenv("smbios.system.product");
	ok = rp1ethMboxBoardOk(product);
	if (product != NULL)
		freeenv(product);
	if (!ok) {
		device_printf(dev, "hw.rp1eth.mailbox: not a \"%s\"\n",
		    RP1ETH_MBOX_PRODUCT);
		return (false);
	}
	if (rp1ethMboxClientAttached("rpifreq") ||
	    rp1ethMboxClientAttached("mbox")) {
		device_printf(dev, "hw.rp1eth.mailbox: another mailbox client "
		    "is attached (rpifreq or mbox)\n");
		return (false);
	}
	return (true);
}

/* Map, exchange, unmap.  0 or the errno of the exchange. */
static int
rp1ethMboxExchange(uint32_t busAddr)
{
	struct rp1ethMboxHw hw;
	vm_paddr_t page;
	vm_size_t size;
	char *va;
	int error;

	page = trunc_page(RP1ETH_MBOX_BASE);
	size = round_page(RP1ETH_MBOX_BASE - page + RP1ETH_MBOX_SPAN);
	va = pmap_mapdev_attr(page, size, VM_MEMATTR_DEVICE);
	if (va == NULL)
		return (ENOMEM);
	hw.regs = (volatile uint32_t *)(va + (RP1ETH_MBOX_BASE - page));
	hw.pollLimit = RP1ETH_MBOX_POLL_LIMIT;
	hw.delayUs = rp1ethMboxDelay;
	error = rp1ethMboxCall(&hw, busAddr);
	pmap_unmapdev(va, size);
	return (error);
}

int
rp1ethMboxMac(device_t dev, struct rp1ethState *st,
    uint8_t mac[RP1ETH_ETHER_LEN])
{
	uint32_t *buf, busAddr;
	int error;

	if (st->mboxBuf != NULL || !rp1ethMboxAllowed(dev))
		return (EBUSY);
	buf = contigmalloc(RP1ETH_MBOX_MSG_BYTES, M_RP1ETH, M_WAITOK | M_ZERO,
	    0, RP1ETH_MBOX_DMA_SIZE - 1, RP1ETH_MBOX_ALIGN, 0);
	if (buf == NULL ||
	    !rp1ethMboxBusAddr(vtophys(buf), RP1ETH_MBOX_MSG_BYTES, &busAddr)) {
		error = ENOMEM;
		goto out;
	}
	rp1ethMboxMacRequest(buf, RP1ETH_MBOX_MSG_WORDS);
	cpu_dcache_wbinv_range(buf, RP1ETH_MBOX_MSG_BYTES);
	error = rp1ethMboxExchange(busAddr);
	cpu_dcache_inv_range(buf, RP1ETH_MBOX_MSG_BYTES);
	if (error == ETIMEDOUT || error == EIO) {
		/* Not handed back: the firmware may write it later. */
		st->mboxBuf = buf;
		buf = NULL;
	} else if (error == 0)
		error = rp1ethMboxMacReply(buf, RP1ETH_MBOX_MSG_WORDS, mac);
out:
	if (buf != NULL)
		contigfree(buf, RP1ETH_MBOX_MSG_BYTES, M_RP1ETH);
	if (error != 0)
		device_printf(dev, "hw.rp1eth.mailbox: no address from the "
		    "firmware mailbox, error %d\n", error);
	return (error);
}

/* Mirror of rp1ethMboxMac(): a buffer kept after a lost reply. */
void
rp1ethMboxDetach(struct rp1ethState *st)
{

	if (st->mboxBuf == NULL)
		return;
	contigfree(st->mboxBuf, RP1ETH_MBOX_MSG_BYTES, M_RP1ETH);
	st->mboxBuf = NULL;
}
