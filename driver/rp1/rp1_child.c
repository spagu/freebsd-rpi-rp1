/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Children of the rp1 bus: one device per function module, named after
 * the module's driver class, with a resource list of absolute ranges as
 * driver/include/rp1_bus.h fixes them.  Allocation goes through
 * bus_generic_rl_alloc_resource() up to nexus, whose rman refuses any
 * overlap, so rp1 keeps no rman of its own (docs/bus-design.md).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include "rp1_bus.h"
#include "rp1_logic.h"
#include "rp1_reg.h"
#include "rp1_var.h"

static MALLOC_DEFINE(M_RP1, "rp1", "RP1 bus children");

/* What rp1 keeps per child; freed in rp1ChildDeleted(). */
struct rp1Ivar {
	struct resource_list	rl;
};

static device_t
rp1ChildAdd(struct rp1Softc *sc, const char *name)
{
	struct rp1Ivar *ivar;
	device_t child;

	child = device_add_child(sc->dev, name, DEVICE_UNIT_ANY);
	if (child == NULL)
		return (NULL);
	ivar = malloc(sizeof(*ivar), M_RP1, M_WAITOK | M_ZERO);
	resource_list_init(&ivar->rl);
	device_set_ivars(child, ivar);
	return (child);
}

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

/* rp1gpio: pin control, RIO and pads of each bank, whole slots. */
static int
rp1ChildGpio(struct rp1Softc *sc)
{
	device_t child;
	uint32_t slot;
	int bank, error;

	child = rp1ChildAdd(sc, RP1_CHILD_GPIO);
	if (child == NULL)
		return (ENOMEM);
	error = 0;
	for (bank = 0; bank < RP1_GPIO_BANKS && error == 0; bank++) {
		slot = bank * RP1_SLOT_SIZE;
		error = rp1ChildMemory(sc, child, RP1_GPIO_RID_CTRL + bank,
		    RP1_IO_BANK0_OFF + slot);
		if (error == 0)
			error = rp1ChildMemory(sc, child,
			    RP1_GPIO_RID_RIO + bank, RP1_SYS_RIO0_OFF + slot);
		if (error == 0)
			error = rp1ChildMemory(sc, child,
			    RP1_GPIO_RID_PADS + bank,
			    RP1_PADS_BANK0_OFF + slot);
	}
	return (error);
}

/*
 * A child whose module is not loaded stays unattached and costs
 * nothing; a module loaded later attaches to it.
 */
int
rp1ChildrenAdd(struct rp1Softc *sc)
{

	return (rp1ChildGpio(sc));
}

int
rp1PrintChild(device_t dev, device_t child)
{
	struct rp1Ivar *ivar = device_get_ivars(child);
	int rv;

	rv = bus_print_child_header(dev, child);
	rv += resource_list_print_type(&ivar->rl, "mem", SYS_RES_MEMORY,
	    "%#jx");
	rv += bus_print_child_footer(dev, child);
	return (rv);
}

/* Mirror of rp1ChildAdd(): newbus calls it from device_delete_child(). */
void
rp1ChildDeleted(device_t dev __unused, device_t child)
{
	struct rp1Ivar *ivar = device_get_ivars(child);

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

/*
 * Interrupts arrive from phase 4, demultiplexed by rp1 from the line
 * the USB controllers share (docs/bus-design.md); until then a child
 * that asks for one learns that there is none.
 */
int
rp1SetupIntr(device_t dev __unused, device_t child __unused,
    struct resource *irq __unused, int flags __unused,
    driver_filter_t *filter __unused, driver_intr_t *intr __unused,
    void *arg __unused, void **cookiep __unused)
{

	return (ENXIO);
}

int
rp1TeardownIntr(device_t dev __unused, device_t child __unused,
    struct resource *irq __unused, void *cookie __unused)
{

	return (ENXIO);
}
