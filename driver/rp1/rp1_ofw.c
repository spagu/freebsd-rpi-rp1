/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Open Firmware bus methods of rp1, for one child at a time.
 *
 * rp1 has no device tree node behind it and answers no OF question by
 * default: ofw_bus_get_node() is -1 for every child, as without these
 * methods.  A function module whose FreeBSD driver probes only through
 * ofw_bus (cgem(4), docs/ethernet.md) lends rp1 a devinfo for its own
 * child with rp1OfwSetDevinfo() for the length of that driver's probe
 * and attach and takes it back with NULL.  rp1 keeps only the pointer.
 *
 * Under the bus topology lock, as newbus probes and attaches.  There is
 * one RP1 chip, so one lent devinfo for all rp1 instances.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>

#include "rp1_bus.h"
#include "rp1_var.h"

static device_t rp1OfwChild;
static const struct ofw_bus_devinfo *rp1OfwInfo;

int
rp1OfwSetDevinfo(device_t child, const struct ofw_bus_devinfo *obd)
{
	device_t bus;

	bus_topo_assert();
	/*
	 * By name, not rp1ChildSoftc(): at boot the child attaches while
	 * rp1 is still DS_ATTACHING, which device_is_attached() refuses.
	 */
	if (child == NULL || (bus = device_get_parent(child)) == NULL ||
	    strcmp(device_get_name(bus), RP1_BUS_NAME) != 0)
		return (EINVAL);
	if (obd == NULL) {
		if (rp1OfwChild == child) {
			rp1OfwChild = NULL;
			rp1OfwInfo = NULL;
		}
		return (0);
	}
	if (rp1OfwChild != NULL && rp1OfwChild != child)
		return (EBUSY);
	rp1OfwChild = child;
	rp1OfwInfo = obd;
	return (0);
}

const struct ofw_bus_devinfo *
rp1OfwGetDevinfo(device_t dev __unused, device_t child)
{

	return (child != NULL && child == rp1OfwChild ? rp1OfwInfo : NULL);
}

/* A deleted child must not stay lent: it would block every other one. */
void
rp1OfwForget(device_t child)
{

	if (rp1OfwChild == child) {
		rp1OfwChild = NULL;
		rp1OfwInfo = NULL;
	}
}
