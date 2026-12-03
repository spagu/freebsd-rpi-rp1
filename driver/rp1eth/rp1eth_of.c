/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The Open Firmware node cgem(4) needs, lent for the length of its
 * attach and taken back at once.
 *
 * cgem matches only through ofw_bus_is_compatible(), which asks the
 * global OF layer for the node's "compatible" length
 * (sys/dev/ofw/ofw_bus_subr.c:262-276).  An ACPI boot has no OF tree
 * unless the firmware also passed a device tree; then the tree is the
 * loader's blob (sys/arm64/arm64/machdep.c:612-636, the only OF_init()
 * caller on arm64).  rp1ethOfLend() therefore installs a one-node blob
 * as the OF tree and lends rp1 a devinfo for the cgem child;
 * rp1ethOfReturn() takes the devinfo back and puts the OF layer back as
 * it was: uninstalled, or the loader's blob again.  cgem, miibus and the
 * PHY drivers read OF only in probe and attach, so nothing reads the
 * lent tree afterwards.  docs/ethernet.md has the reasoning and limits.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/linker.h>
#include <sys/proc.h>
#include <sys/sysctl.h>

#include <machine/metadata.h>

#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/openfirm.h>

#include "rp1_bus.h"
#include "rp1eth_var.h"

/* Static: the OF layer keeps a pointer to the blob it was given. */
static uint8_t rp1ethFdt[RP1ETH_FDT_MAX] __aligned(8);
static char rp1ethCompat[] = RP1ETH_COMPAT;
static char rp1ethName[] = RP1ETH_NODE_NAME;
static char rp1ethOfwImpl[] = OFW_FDT;
static char rp1ethKassertOid[] = "debug.kassert.warn_only";

/*
 * KASSERT support is compiled in (sys/kern/kern_shutdown.c:724-747):
 * then OF_init() after boot would trip kobj's early-boot assertions.
 */
static bool
rp1ethKassert(void)
{
	size_t len;
	int v;

	len = sizeof(v);
	return (kernel_sysctlbyname(curthread, rp1ethKassertOid, &v, &len,
	    NULL, 0, NULL, 0) == 0);
}

/* The blob the loader handed the kernel, as try_load_dtb() fetched it. */
static vm_offset_t
rp1ethLoaderDtb(void)
{
	caddr_t p;

	if (preload_kmdp == NULL)
		return (0);
	p = preload_search_info(preload_kmdp, MODINFO_METADATA |
	    MODINFOMD_DTBP);
	return (p != NULL ? *(vm_offset_t *)p : 0);
}

int
rp1ethOfLend(device_t dev, const char *phyMode, struct rp1ethOf *of)
{
	phandle_t node;
	size_t len;
	int error;

	memset(of, 0, sizeof(*of));
	of->loaderDtb = rp1ethLoaderDtb();
	of->route = rp1ethOfRouteGet(OF_peer(0) != 0, of->loaderDtb != 0,
	    rp1ethKassert());
	switch (of->route) {
	case RP1ETH_OF_KASSERT:
		device_printf(dev, "kernel has KASSERT support; OF_init() "
		    "after boot would assert, not attaching\n");
		return (EOPNOTSUPP);
	case RP1ETH_OF_NODTB:
		device_printf(dev, "a device tree is in use that cannot be "
		    "put back, not attaching\n");
		return (ENXIO);
	default:
		break;
	}

	error = rp1ethFdtBuild(rp1ethFdt, sizeof(rp1ethFdt), RP1ETH_NODE_NAME,
	    RP1ETH_COMPAT, phyMode, &len);
	if (error != 0)
		return (error);
	if (!OF_install(rp1ethOfwImpl, 0)) {
		device_printf(dev, "no %s in this kernel\n", rp1ethOfwImpl);
		return (ENXIO);
	}
	of->installed = true;
	if (OF_init(rp1ethFdt) != 0 ||
	    (node = OF_finddevice(RP1ETH_NODE_PATH)) == -1) {
		device_printf(dev, "own device tree refused\n");
		rp1ethOfReturn(dev, of);
		return (ENXIO);
	}
	of->obd.obd_node = node;
	of->obd.obd_compat = rp1ethCompat;
	of->obd.obd_name = rp1ethName;
	error = rp1OfwSetDevinfo(dev, &of->obd);
	if (error != 0) {
		rp1ethOfReturn(dev, of);
		return (error);
	}
	of->lent = true;
	return (0);
}

void
rp1ethOfReturn(device_t dev, struct rp1ethOf *of)
{

	if (of->lent) {
		(void)rp1OfwSetDevinfo(dev, NULL);
		of->lent = false;
	}
	if (!of->installed)
		return;
	if (of->route == RP1ETH_OF_SWAP) {
		/* The same blob passed this check at boot. */
		if (OF_init((void *)of->loaderDtb) != 0)
			device_printf(dev, "loader device tree not put back\n");
	} else
		(void)OF_install(NULL, 0);
	of->installed = false;
}
