/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rp1: the bus of the RP1 I/O chip of the Raspberry Pi 5.
 *
 * The firmware describes RP1 as the ACPI container \_SB_.RP1B, which
 * acpi_syscontainer already holds, so rp1 attaches below it: identify
 * adds one rp1 device under that container.  attach maps the system
 * information block, checks the chip, takes the clock block
 * (rp1_clk.c) and the shared interrupt line (rp1_intr.c), publishes
 * what it read (rp1_sysctl.c) and creates one child per function block
 * (rp1_child.c).  docs/bus-design.md has the design.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <machine/bus.h>
#include <machine/resource.h>

#include <contrib/dev/acpica/include/acpi.h>
#include <dev/acpica/acpivar.h>
#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>

#include "rp1_bus.h"
#include "rp1_logic.h"
#include "rp1_reg.h"
#include "rp1_var.h"

/*
 * Only the container the firmware named RP1B, and only once: identify
 * runs again for every container on each load of the module, and the
 * rp1 device it added stays after an unload.
 */
static void
rp1Identify(driver_t *driver, device_t parent)
{
	ACPI_HANDLE handle, rp1b;

	handle = acpi_get_handle(parent);
	if (handle == NULL ||
	    ACPI_FAILURE(AcpiGetHandle(NULL, RP1_ACPI_PATH, &rp1b)) ||
	    handle != rp1b)
		return;
	if (device_find_child(parent, driver->name, DEVICE_UNIT_ANY) != NULL)
		return;
	if (BUS_ADD_CHILD(parent, 0, driver->name, DEVICE_UNIT_ANY) == NULL)
		device_printf(parent, "cannot add %s\n", driver->name);
}

static int
rp1Probe(device_t dev)
{

	device_set_desc(dev, "Raspberry Pi RP1 I/O controller");
	return (BUS_PROBE_DEFAULT);
}

/* PBAR is a 64-bit integer; acpi_GetInteger() would cut it to 32 bits. */
static int
rp1ReadBase(device_t dev, uint64_t *base)
{
	ACPI_OBJECT obj;
	ACPI_BUFFER buf = { sizeof(obj), &obj };
	ACPI_HANDLE handle = acpi_get_handle(device_get_parent(dev));
	ACPI_STATUS status;

	status = AcpiEvaluateObjectTyped(handle, RP1_ACPI_PBAR, NULL, &buf,
	    ACPI_TYPE_INTEGER);
	if (ACPI_FAILURE(status))
		return (ENXIO);
	*base = obj.Integer.Value;
	return (0);
}

struct resource *
rp1Map(struct rp1Softc *sc, int rid, uint32_t off, uint32_t size)
{
	rman_res_t start = sc->base + off;

	if (!rp1RangeAllowed(off, size))
		return (NULL);
	return (bus_alloc_resource(sc->dev, SYS_RES_MEMORY, &rid, start,
	    start + size - 1, size, RF_ACTIVE));
}

static int rp1Detach(device_t dev);

static int
rp1Attach(device_t dev)
{
	struct rp1Softc *sc = device_get_softc(dev);
	int error;

	sc->dev = dev;
	sysctl_ctx_init(&sc->sysctlCtx);
	if (rp1ReadBase(dev, &sc->base) != 0 || !rp1BaseValid(sc->base)) {
		device_printf(dev, "no usable PBAR (%#jx)\n",
		    (uintmax_t)sc->base);
		return (ENXIO);
	}

	sc->sysRes = rp1Map(sc, RP1_RID_SYSINFO, RP1_SYSINFO_OFF,
	    RP1_SYSINFO_SIZE);
	if (sc->sysRes == NULL) {
		device_printf(dev, "cannot map system information\n");
		error = ENXIO;
		goto fail;
	}
	sc->chipId = bus_read_4(sc->sysRes, RP1_SYSINFO_CHIP_ID);
	if (!rp1ChipIdValid(sc->chipId)) {
		device_printf(dev, "chip identifier %#x, expected %#x\n",
		    sc->chipId, RP1_CHIP_ID);
		error = ENXIO;
		goto fail;
	}

	error = rp1ClkAttach(sc);
	if (error != 0)
		goto fail;
	error = rp1IntrAttach(sc);
	if (error != 0)
		goto fail;
	rp1SysctlAttach(sc);

	error = rp1ChildrenAdd(sc);
	if (error != 0)
		goto fail;
	device_printf(dev, "chip %#x, window at %#jx\n",
	    sc->chipId, (uintmax_t)sc->base);
	bus_attach_children(dev);
	return (0);

fail:
	rp1Detach(dev);
	return (error);
}

/*
 * Mirror of rp1Attach(), safe after an attach that stopped half way.
 * Children go first, with their interrupt handlers and clock users;
 * then the sysctls, before the blocks their values come from are
 * unmapped (newbus would remove them only after this returns).
 */
static int
rp1Detach(device_t dev)
{
	struct rp1Softc *sc = device_get_softc(dev);
	int error;

	error = bus_generic_detach(dev);
	if (error != 0)
		return (error);
	sysctl_ctx_free(&sc->sysctlCtx);
	rp1IntrDetach(sc);
	rp1ClkDetach(sc);
	if (sc->sysRes != NULL) {
		bus_release_resource(dev, sc->sysRes);
		sc->sysRes = NULL;
	}
	return (0);
}

static driver_t rp1Driver;

/*
 * The softc of the rp1 bus above a child, or NULL.  Children attach from
 * inside rp1Attach (DS_ATTACHING) after clocks and interrupts are set up,
 * so that state counts as usable.
 */
struct rp1Softc *
rp1ChildSoftc(device_t child)
{
	device_t bus;

	if (child == NULL || (bus = device_get_parent(child)) == NULL ||
	    device_get_driver(bus) != &rp1Driver ||
	    device_get_state(bus) < DS_ATTACHING)
		return (NULL);
	return (device_get_softc(bus));
}

static device_method_t rp1Methods[] = {
	DEVMETHOD(device_identify,	rp1Identify),
	DEVMETHOD(device_probe,		rp1Probe),
	DEVMETHOD(device_attach,	rp1Attach),
	DEVMETHOD(device_detach,	rp1Detach),

	DEVMETHOD(bus_print_child,	rp1PrintChild),
	DEVMETHOD(bus_child_deleted,	rp1ChildDeleted),
	DEVMETHOD(bus_read_ivar,	rp1ReadIvar),
	DEVMETHOD(bus_get_resource_list, rp1GetResourceList),
	DEVMETHOD(bus_get_resource,	bus_generic_rl_get_resource),
	DEVMETHOD(bus_set_resource,	bus_generic_rl_set_resource),
	DEVMETHOD(bus_delete_resource,	bus_generic_rl_delete_resource),
	DEVMETHOD(bus_alloc_resource,	rp1AllocResource),
	DEVMETHOD(bus_release_resource,	rp1ReleaseResource),
	DEVMETHOD(bus_activate_resource, rp1ActivateResource),
	DEVMETHOD(bus_deactivate_resource, rp1DeactivateResource),
	DEVMETHOD(bus_setup_intr,	rp1SetupIntr),
	DEVMETHOD(bus_teardown_intr,	rp1TeardownIntr),
	DEVMETHOD(bus_describe_intr,	rp1DescribeIntr),
	DEVMETHOD(bus_bind_intr,	rp1BindIntr),
	DEVMETHOD(bus_suspend_intr,	rp1IntrUnsupported),
	DEVMETHOD(bus_resume_intr,	rp1IntrUnsupported),

	/* -1 and NULL for every child but one lent a devinfo (rp1_ofw.c). */
	DEVMETHOD(ofw_bus_get_devinfo,	rp1OfwGetDevinfo),
	DEVMETHOD(ofw_bus_get_compat,	ofw_bus_gen_get_compat),
	DEVMETHOD(ofw_bus_get_model,	ofw_bus_gen_get_model),
	DEVMETHOD(ofw_bus_get_name,	ofw_bus_gen_get_name),
	DEVMETHOD(ofw_bus_get_node,	ofw_bus_gen_get_node),
	DEVMETHOD(ofw_bus_get_type,	ofw_bus_gen_get_type),

	DEVMETHOD_END
};

static driver_t rp1Driver = {
	RP1_BUS_NAME,
	rp1Methods,
	sizeof(struct rp1Softc)
};

DRIVER_MODULE(rp1, acpi_syscontainer, rp1Driver, NULL, NULL);
MODULE_VERSION(rp1, RP1_BUS_VERSION);
MODULE_DEPEND(rp1, acpi, 1, 1, 1);
