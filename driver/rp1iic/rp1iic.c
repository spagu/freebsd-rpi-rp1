/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rp1iic: front-end that attaches the stock ig4iic core to the I2C
 * children of the rp1 bus.  RP1's seven I2C controllers are Synopsys
 * DW_apb_i2c v2.02 (RP1 datasheet, section 3.5), the block ig4iic drives
 * as IG4_EMAG.  The core itself is built in (rp1iic_core.c); this file
 * gives it the register window (memory rid 0) and the vector (rid 0), and
 * programs the SCL counts for clk_sys and the chosen bus speed before the
 * core reads them.  The header pins must be set to the I2C function
 * before use; this module does not touch GPIO (docs/i2c.md).
 *
 * Tunable hw.rp1iic.speed: bus speed in Hz, 100000 (default) or 400000.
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

#include <dev/iicbus/iiconf.h>
#include <dev/ichiic/ig4_reg.h>
#include <dev/ichiic/ig4_var.h>

#include "rp1_bus.h"
#include "rp1iic_core.h"
#include "rp1iic_logic.h"

SYSCTL_NODE(_hw, OID_AUTO, rp1iic, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "RP1 I2C");

static int rp1iicSpeed = RP1IIC_SPEED_STD;
SYSCTL_INT(_hw_rp1iic, OID_AUTO, speed, CTLFLAG_RDTUN, &rp1iicSpeed, 0,
    "Bus speed in Hz, 100000 or 400000");

/* The controller is disabled within this many polls of 100 us. */
#define	RP1IIC_DISABLE_POLLS	1000

static void
rp1iicRegWrite(struct ig4iic_softc *sc, u_int reg, uint32_t val)
{

	bus_write_4(sc->regs_res, reg, val);
	bus_barrier(sc->regs_res, reg, 4, BUS_SPACE_BARRIER_WRITE);
}

/*
 * Disable the controller, then write the SCL counts of both speeds and
 * the speed into IC_CON, which the core reads in ig4iic_attach() and
 * keeps (rp1iicCoreKeepTimings()).  The registers can only be written
 * while the controller is disabled.
 */
static int
rp1iicProgram(struct ig4iic_softc *sc, uint32_t busHz,
    const struct rp1iicTiming *std, const struct rp1iicTiming *fast)
{
	int i;

	rp1iicRegWrite(sc, IG4_REG_I2C_EN, 0);
	for (i = 0; i < RP1IIC_DISABLE_POLLS; i++) {
		if ((bus_read_4(sc->regs_res, IG4_REG_ENABLE_STATUS) &
		    IG4_I2C_ENABLE) == 0)
			break;
		DELAY(100);
	}
	if (i == RP1IIC_DISABLE_POLLS)
		return (ETIMEDOUT);

	rp1iicRegWrite(sc, IG4_REG_SS_SCL_HCNT, std->hcnt);
	rp1iicRegWrite(sc, IG4_REG_SS_SCL_LCNT, std->lcnt);
	rp1iicRegWrite(sc, IG4_REG_FS_SCL_HCNT, fast->hcnt);
	rp1iicRegWrite(sc, IG4_REG_FS_SCL_LCNT, fast->lcnt);
	rp1iicRegWrite(sc, IG4_REG_CTL, IG4_CTL_MASTER |
	    IG4_CTL_SLAVE_DISABLE | IG4_CTL_RESTARTEN |
	    (busHz == RP1IIC_SPEED_STD ? IG4_CTL_SPEED_STD :
	    IG4_CTL_SPEED_FAST));
	return (0);
}

static int	rp1iicDetach(device_t dev);

static int
rp1iicTrialFilter(void *arg)
{

	return (FILTER_STRAY);
}

/*
 * Whether rp1 takes a handler on the vector.  The core fails its attach
 * when bus_setup_intr() does (no PINT on rp1), although it also works
 * without a handler, so this asks first: 0 or the errno of the trial.
 */
static int
rp1iicVectorTrial(struct ig4iic_softc *sc)
{
	void *cookie;
	int error;

	error = bus_setup_intr(sc->dev, sc->intr_res,
	    INTR_TYPE_MISC | INTR_MPSAFE, rp1iicTrialFilter, NULL, sc,
	    &cookie);
	if (error == 0)
		bus_teardown_intr(sc->dev, sc->intr_res, cookie);
	return (error);
}

static int
rp1iicProbe(device_t dev)
{
	uint32_t unit;

	/* The rp1 bus creates one child of class "ig4iic" per instance. */
	unit = rp1GetUnit(dev);
	if (!rp1iicUnitValid(unit))
		return (ENXIO);
	device_set_descf(dev, "RP1 I2C%u (DesignWare)", unit);
	return (BUS_PROBE_DEFAULT);
}

static int
rp1iicAttach(device_t dev)
{
	struct ig4iic_softc *sc = device_get_softc(dev);
	struct rp1iicTiming std, fast;
	uint64_t hz, clkHz;
	uint32_t busHz;
	bool fromClock;
	int error, trial;

	sc->dev = dev;
	sc->version = IG4_EMAG;		/* plain DesignWare, no extra registers */

	busHz = rp1iicSpeed;
	if (!rp1iicSpeedValid(busHz)) {
		device_printf(dev, "hw.rp1iic.speed %d not 100000 or 400000, "
		    "using 100000\n", rp1iicSpeed);
		busHz = RP1IIC_SPEED_STD;
	}
	hz = 0;
	error = rp1ClockRate(dev, RP1_CLK_SYS, &hz);
	clkHz = rp1iicClkHz(error, hz, &fromClock);
	if (!fromClock)
		device_printf(dev, "clk_sys rate unknown (%d), "
		    "assuming %ju Hz\n", error, (uintmax_t)clkHz);
	if (!rp1iicTiming(clkHz, RP1IIC_SPEED_STD, &std) ||
	    !rp1iicTiming(clkHz, RP1IIC_SPEED_FAST, &fast)) {
		device_printf(dev, "no SCL counts for %ju Hz\n",
		    (uintmax_t)clkHz);
		return (ENXIO);
	}

	sc->regs_rid = RP1_RID_MEM;
	sc->regs_res = bus_alloc_resource_any(dev, SYS_RES_MEMORY,
	    &sc->regs_rid, RF_ACTIVE);
	if (sc->regs_res == NULL) {
		device_printf(dev, "unable to map registers\n");
		return (ENXIO);
	}
	/* The core needs a vector; without a firing one it only polls. */
	sc->intr_rid = RP1_RID_IRQ;
	sc->intr_res = bus_alloc_resource_any(dev, SYS_RES_IRQ,
	    &sc->intr_rid, RF_SHAREABLE | RF_ACTIVE);
	if (sc->intr_res == NULL) {
		device_printf(dev, "unable to map interrupt\n");
		error = ENXIO;
		goto fail;
	}

	trial = rp1iicVectorTrial(sc);
	error = rp1iicProgram(sc, busHz, &std, &fast);
	if (error != 0) {
		device_printf(dev, "controller does not disable\n");
		goto fail;
	}
	rp1iicCoreKeepTimings();

	/* As ig4_acpi.c: set before, so a failed attach unwinds the core. */
	sc->platform_attached = true;
	error = ig4iic_attach(sc);
	if (error != 0 && trial != 0 && sc->intr_handle == NULL &&
	    sc->iicbus != NULL && device_is_attached(sc->iicbus)) {
		/*
		 * Only the handler failed, as the trial said it would: the
		 * core attaches its children after a failed bus_setup_intr()
		 * and before any other failure (ig4_iic.c, ig4iic_attach), so
		 * an attached iicbus tells the two apart.  Without a handler
		 * the core waits in 10 ms slices, slow but correct.
		 */
		device_printf(dev, "no interrupt (%d); transfers poll\n",
		    trial);
		error = 0;
	}
	if (error != 0)
		goto fail;
	if (bootverbose)
		device_printf(dev, "ic_clk %ju Hz, bus %u Hz\n",
		    (uintmax_t)clkHz, busHz);
	return (0);

fail:
	rp1iicDetach(dev);
	return (error);
}

/* Undoes rp1iicAttach in reverse; safe after a partial attach. */
static int
rp1iicDetach(device_t dev)
{
	struct ig4iic_softc *sc = device_get_softc(dev);
	int error;

	if (sc->platform_attached) {
		error = ig4iic_detach(sc);
		if (error != 0)
			return (error);
		sc->platform_attached = false;
	}
	if (sc->intr_res != NULL) {
		bus_release_resource(dev, SYS_RES_IRQ, sc->intr_rid,
		    sc->intr_res);
		sc->intr_res = NULL;
	}
	if (sc->regs_res != NULL) {
		bus_release_resource(dev, SYS_RES_MEMORY, sc->regs_rid,
		    sc->regs_res);
		sc->regs_res = NULL;
	}
	return (0);
}

static int
rp1iicSuspend(device_t dev)
{

	return (ig4iic_suspend(device_get_softc(dev)));
}

static int
rp1iicResume(device_t dev)
{

	return (ig4iic_resume(device_get_softc(dev)));
}

static device_method_t rp1iicMethods[] = {
	DEVMETHOD(device_probe,		rp1iicProbe),
	DEVMETHOD(device_attach,	rp1iicAttach),
	DEVMETHOD(device_detach,	rp1iicDetach),
	DEVMETHOD(device_suspend,	rp1iicSuspend),
	DEVMETHOD(device_resume,	rp1iicResume),

	DEVMETHOD(bus_setup_intr,	bus_generic_setup_intr),
	DEVMETHOD(bus_teardown_intr,	bus_generic_teardown_intr),
	DEVMETHOD(bus_alloc_resource,	bus_generic_alloc_resource),
	DEVMETHOD(bus_release_resource,	bus_generic_release_resource),
	DEVMETHOD(bus_activate_resource, bus_generic_activate_resource),
	DEVMETHOD(bus_deactivate_resource, bus_generic_deactivate_resource),
	DEVMETHOD(bus_adjust_resource,	bus_generic_adjust_resource),

	DEVMETHOD(iicbus_transfer,	ig4iic_transfer),
	DEVMETHOD(iicbus_reset,		ig4iic_reset),
	DEVMETHOD(iicbus_callback,	ig4iic_callback),

	DEVMETHOD_END
};

/* Class "ig4iic": the class iicbus attaches to (ig4_iic.c). */
DEFINE_CLASS_0(ig4iic, rp1iicDriver, rp1iicMethods,
    sizeof(struct ig4iic_softc));

DRIVER_MODULE(rp1iic, rp1, rp1iicDriver, NULL, NULL);
MODULE_DEPEND(rp1iic, rp1, RP1_BUS_VERSION, RP1_BUS_VERSION,
    RP1_BUS_VERSION);
MODULE_VERSION(rp1iic, 1);
