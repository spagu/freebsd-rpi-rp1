/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Resources of rp1's children.  Memory goes up to nexus through the
 * resource list (bus_generic_rl_*), whose rman refuses any overlap.  An
 * interrupt is an RP1 vector, not a GIC line: it comes from rp1's own
 * rman of vectors 0..60, one owner per vector, and activating it only
 * marks it active; rp1_intr_child.c wires it up at bus_setup_intr.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <machine/resource.h>

#include "rp1_var.h"

/* True for a vector resource of this rp1. */
static bool
rp1ResIsVector(struct rp1Softc *sc, struct resource *r)
{

	return (sc->irqRmanReady && rman_get_type(r) == SYS_RES_IRQ &&
	    rman_is_region_manager(r, &sc->irqRman));
}

struct resource *
rp1AllocResource(device_t dev, device_t child, int type, int *rid,
    rman_res_t start, rman_res_t end, rman_res_t count, u_int flags)
{
	struct rp1Softc *sc = device_get_softc(dev);
	struct resource_list *rl;
	struct resource_list_entry *rle;
	struct resource *r;

	if (type != SYS_RES_IRQ)
		return (bus_generic_rl_alloc_resource(dev, child, type, rid,
		    start, end, count, flags));

	/* Only a direct child, only the vector its list names. */
	if (device_get_parent(child) != dev || !sc->irqRmanReady ||
	    (rl = rp1GetResourceList(dev, child)) == NULL)
		return (NULL);
	rle = resource_list_find(rl, type, *rid);
	if (rle == NULL || rle->res != NULL)
		return (NULL);
	r = rman_reserve_resource(&sc->irqRman, rle->start, rle->end, 1,
	    flags & ~RF_ACTIVE, child);
	if (r == NULL)
		return (NULL);
	rman_set_rid(r, *rid);
	rman_set_type(r, type);
	if ((flags & RF_ACTIVE) != 0 && bus_activate_resource(child, r) != 0) {
		rman_release_resource(r);
		return (NULL);
	}
	rle->res = r;
	return (r);
}

int
rp1ReleaseResource(device_t dev, device_t child, struct resource *r)
{
	struct rp1Softc *sc = device_get_softc(dev);
	struct resource_list *rl;
	struct resource_list_entry *rle;
	int error;

	if (!rp1ResIsVector(sc, r))
		return (bus_generic_rl_release_resource(dev, child, r));
	if ((rman_get_flags(r) & RF_ACTIVE) != 0) {
		error = bus_deactivate_resource(child, r);
		if (error != 0)
			return (error);
	}
	rl = rp1GetResourceList(dev, child);
	rle = rl != NULL ? resource_list_find(rl, SYS_RES_IRQ,
	    rman_get_rid(r)) : NULL;
	if (rle != NULL && rle->res == r)
		rle->res = NULL;
	return (rman_release_resource(r));
}

int
rp1ActivateResource(device_t dev, device_t child, struct resource *r)
{

	if (rp1ResIsVector(device_get_softc(dev), r))
		return (rman_activate_resource(r));
	return (bus_generic_activate_resource(dev, child, r));
}

int
rp1DeactivateResource(device_t dev, device_t child, struct resource *r)
{

	if (rp1ResIsVector(device_get_softc(dev), r))
		return (rman_deactivate_resource(r));
	return (bus_generic_deactivate_resource(dev, child, r));
}
