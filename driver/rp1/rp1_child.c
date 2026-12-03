/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Children of the rp1 bus: one device per function block of the table
 * in rp1_child_logic.c, named after the driver class that serves it,
 * with a resource list of absolute memory ranges and one RP1 vector.
 * Memory allocation goes up to nexus, whose rman refuses any overlap;
 * vectors come from rp1's own rman (rp1_res.c).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include "rp1_bus.h"
#include "rp1_child_logic.h"
#include "rp1_logic.h"
#include "rp1_reg.h"
#include "rp1_var.h"

static MALLOC_DEFINE(M_RP1, "rp1", "RP1 bus children");

/* What rp1 keeps per child; freed in rp1ChildDeleted(). */
struct rp1Ivar {
	struct resource_list	rl;
	uint32_t		unit;	/* RP1_IVAR_UNIT */
};

/*
 * The range is checked once more against the USB controllers, so that
 * no table mistake can hand a child the registers xhci0 and xhci1 use.
 */
static int
rp1ChildMemory(struct rp1Softc *sc, device_t child, int rid, uint32_t off)
{
	struct rp1Ivar *ivar = device_get_ivars(child);
	rman_res_t start;

	if (!rp1RangeAllowed(off, RP1_SLOT_SIZE)) {
		device_printf(sc->dev, "%s: range %#x refused\n",
		    device_get_nameunit(child), off);
		return (EINVAL);
	}
	start = sc->base + off;
	resource_list_add(&ivar->rl, SYS_RES_MEMORY, rid, start,
	    start + RP1_SLOT_SIZE - 1, RP1_SLOT_SIZE);
	return (0);
}

/* One child from its table entry: device, ivars, memory, vector. */
static int
rp1ChildAdd(struct rp1Softc *sc, const struct rp1ChildDesc *d)
{
	const struct rp1ChildRun *run;
	struct rp1Ivar *ivar;
	device_t child;
	uint32_t i, s;
	int error;

	child = device_add_child(sc->dev, d->name, DEVICE_UNIT_ANY);
	if (child == NULL)
		return (ENOMEM);
	ivar = malloc(sizeof(*ivar), M_RP1, M_WAITOK | M_ZERO);
	resource_list_init(&ivar->rl);
	ivar->unit = d->unit;
	device_set_ivars(child, ivar);
	error = 0;
	for (i = 0; i < d->runCount && error == 0; i++) {
		run = &d->run[i];
		for (s = 0; s < run->slots && error == 0; s++)
			error = rp1ChildMemory(sc, child, run->rid + s,
			    run->off + s * RP1_SLOT_SIZE);
	}
	resource_list_add(&ivar->rl, SYS_RES_IRQ, RP1_RID_IRQ, d->vector,
	    d->vector, 1);
	return (error);
}

/*
 * A child whose module is not loaded stays unattached and costs
 * nothing; a module loaded later attaches to it.  PWM1 belongs to
 * rp1fan until phase 6: its child exists only with hw.rp1.pwm1=1.
 */
int
rp1ChildrenAdd(struct rp1Softc *sc)
{
	const struct rp1ChildDesc *d;
	u_int i;
	int error;

	/* sc->pwm1 is hw.rp1.pwm1, read by rp1ClkAttach(). */
	error = 0;
	for (i = 0; (d = rp1ChildDescGet(i)) != NULL && error == 0; i++) {
		if (rp1ChildWanted(d, sc->pwm1))
			error = rp1ChildAdd(sc, d);
	}
	return (error);
}

int
rp1PrintChild(device_t dev, device_t child)
{
	struct rp1Ivar *ivar = device_get_ivars(child);
	int rv;

	rv = bus_print_child_header(dev, child);
	rv += resource_list_print_type(&ivar->rl, "mem", SYS_RES_MEMORY,
	    "%#jx");
	rv += resource_list_print_type(&ivar->rl, "vector", SYS_RES_IRQ,
	    "%jd");
	rv += bus_print_child_footer(dev, child);
	return (rv);
}

/* Mirror of rp1ChildAdd(): newbus calls it from device_delete_child(). */
void
rp1ChildDeleted(device_t dev __unused, device_t child)
{
	struct rp1Ivar *ivar = device_get_ivars(child);

	rp1OfwForget(child);
	if (ivar == NULL)
		return;
	resource_list_free(&ivar->rl);
	free(ivar, M_RP1);
	device_set_ivars(child, NULL);
}

struct resource_list *
rp1GetResourceList(device_t dev __unused, device_t child)
{
	struct rp1Ivar *ivar = device_get_ivars(child);

	return (ivar != NULL ? &ivar->rl : NULL);
}

int
rp1ReadIvar(device_t dev __unused, device_t child, int which,
    uintptr_t *result)
{
	struct rp1Ivar *ivar = device_get_ivars(child);

	if (ivar == NULL || which != RP1_IVAR_UNIT)
		return (ENOENT);
	*result = ivar->unit;
	return (0);
}
