/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rp1spi: the SPI masters of the RP1 chip (Synopsys DW_apb_ssi v4.02a,
 * RP1 datasheet 3.6) as spibus(4) controllers, children of the rp1 bus.
 * Each instance gets one spibus child, so spigen(4) can provide
 * /dev/spigen*.  SPI4 and SPI7 are slave-only instances; attach refuses
 * them.  docs/spi.md has the design and the board test.
 *
 * This file holds newbus, the input clock and the sysctls; spibus_transfer
 * and the interrupt are in rp1spi_xfer.c, the arithmetic in
 * rp1spi_logic.c.  Pin muxing of the header pins is a precondition
 * (GPIO7-11 to SPI0, docs/spi.md): this module does not change rp1gpio.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/bus.h>
#include <machine/resource.h>

#include <dev/spibus/spi.h>
#include <dev/spibus/spibusvar.h>

#include "rp1_bus.h"
#include "rp1spi_reg.h"
#include "rp1spi_var.h"

#include "spibus_if.h"

/* The logic file keeps its own copy of the flag; they must agree. */
CTASSERT(RP1SPI_CS_HIGH == SPIBUS_CS_HIGH);

static int	rp1spiDetach(device_t dev);

static int
rp1spiProbe(device_t dev)
{

	/* The rp1 bus creates one child of class "spi" per SPI block. */
	device_set_desc(dev, "RP1 SPI (DW_apb_ssi)");
	return (BUS_PROBE_DEFAULT);
}

/*
 * The divider's input clock: clk_sys from rp1, else the datasheet's
 * typical 200 MHz, which is [U] on this board (docs/clocks.md).
 */
static void
rp1spiClock(struct rp1spiSoftc *sc)
{
	uint64_t rate;

	if (rp1ClockRate(sc->dev, RP1_CLK_SYS, &rate) == 0 && rate != 0) {
		sc->clkHz = rate;
		sc->clkFallback = false;
		return;
	}
	sc->clkHz = RP1SPI_CLK_SYS_HZ;
	sc->clkFallback = true;
	device_printf(sc->dev, "clk_sys rate unknown; assuming %u Hz\n",
	    RP1SPI_CLK_SYS_HZ);
}

/*
 * The interrupt is optional: without the vector (no PINT on rp1, or no
 * rp1 interrupt support) transfers poll the FIFOs.
 */
static void
rp1spiIntrAttach(struct rp1spiSoftc *sc)
{
	int error, rid = RP1_RID_IRQ;

	sc->polled = true;
	sc->irqRes = bus_alloc_resource_any(sc->dev, SYS_RES_IRQ, &rid,
	    RF_ACTIVE | RF_SHAREABLE);
	if (sc->irqRes == NULL) {
		device_printf(sc->dev, "no interrupt; polling\n");
		return;
	}
	error = bus_setup_intr(sc->dev, sc->irqRes,
	    INTR_TYPE_MISC | INTR_MPSAFE, NULL, rp1spiIntr, sc,
	    &sc->intrCookie);
	if (error != 0) {
		device_printf(sc->dev, "interrupt not set up (%d); polling\n",
		    error);
		bus_release_resource(sc->dev, sc->irqRes);
		sc->irqRes = NULL;
		sc->intrCookie = NULL;
		return;
	}
	sc->polled = false;
}

/* Mirror of rp1spiIntrAttach(); the registers are quiet by now. */
static void
rp1spiIntrDetach(struct rp1spiSoftc *sc)
{

	if (sc->intrCookie != NULL) {
		bus_teardown_intr(sc->dev, sc->irqRes, sc->intrCookie);
		sc->intrCookie = NULL;
	}
	if (sc->irqRes != NULL) {
		bus_release_resource(sc->dev, sc->irqRes);
		sc->irqRes = NULL;
	}
}

/*
 * dev.spi.N.rxSampleDelay, also a loader tunable: clk_sys cycles the
 * controller waits after its sampling edge before it samples MISO
 * (RX_SAMPLE_DLY).  Used from the next transfer on; the running one
 * keeps its value.
 */
static int
rp1spiSysctlRxDelay(SYSCTL_HANDLER_ARGS)
{
	struct rp1spiSoftc *sc = arg1;
	uint32_t cycles, reg;
	int error;

	cycles = sc->rxDelay;
	error = sysctl_handle_32(oidp, &cycles, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (rp1spiRxDelay(cycles, &reg) != 0)
		return (EINVAL);
	mtx_lock(&sc->mtx);
	sc->rxDelay = reg;
	mtx_unlock(&sc->mtx);
	return (0);
}

static void
rp1spiSysctl(struct rp1spiSoftc *sc)
{
	struct sysctl_ctx_list *ctx = &sc->sysctlCtx;
	struct sysctl_oid_list *list;

	sysctl_ctx_init(ctx);
	sc->sysctlReady = true;
	list = SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev));
	SYSCTL_ADD_U32(ctx, list, OID_AUTO, "unit", CTLFLAG_RD, &sc->unit, 0,
	    "RP1 SPI block");
	SYSCTL_ADD_U32(ctx, list, OID_AUTO, "fifoDepth", CTLFLAG_RD,
	    &sc->depth, 0, "FIFO depth in frames (probed)");
	SYSCTL_ADD_U64(ctx, list, OID_AUTO, "clkHz", CTLFLAG_RD, &sc->clkHz, 0,
	    "Input clock of the baud divider");
	SYSCTL_ADD_BOOL(ctx, list, OID_AUTO, "clkFallback", CTLFLAG_RD,
	    &sc->clkFallback, 0, "Input clock is the typical rate, not read");
	SYSCTL_ADD_PROC(ctx, list, OID_AUTO, "rxSampleDelay",
	    CTLTYPE_U32 | CTLFLAG_RWTUN | CTLFLAG_MPSAFE, sc, 0,
	    rp1spiSysctlRxDelay, "IU",
	    "RX sample delay in clk_sys cycles (RX_SAMPLE_DLY, 0-255)");
	SYSCTL_ADD_BOOL(ctx, list, OID_AUTO, "polled", CTLFLAG_RD,
	    &sc->polled, 0, "No interrupt: transfers poll the FIFOs");
	SYSCTL_ADD_U64(ctx, list, OID_AUTO, "transfers", CTLFLAG_RD,
	    &sc->transfers, 0, "Transfers done");
	SYSCTL_ADD_U64(ctx, list, OID_AUTO, "failures", CTLFLAG_RD,
	    &sc->failures, 0, "Transfers that failed");
	SYSCTL_ADD_U64(ctx, list, OID_AUTO, "timeouts", CTLFLAG_RD,
	    &sc->timeouts, 0, "Transfers that timed out");
}

static int
rp1spiAttach(device_t dev)
{
	struct rp1spiSoftc *sc = device_get_softc(dev);
	uint32_t version;
	int error, rid = RP1_RID_MEM;

	sc->dev = dev;
	sc->unit = rp1GetUnit(dev);
	mtx_init(&sc->mtx, device_get_nameunit(dev), "rp1spi", MTX_DEF);

	if (!rp1spiIsMaster(sc->unit)) {
		device_printf(dev, "SPI%u is a slave-only block; not "
		    "attached\n", sc->unit);
		error = ENXIO;
		goto fail;
	}
	sc->mem = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid,
	    RF_ACTIVE);
	if (sc->mem == NULL) {
		device_printf(dev, "cannot allocate registers\n");
		error = ENXIO;
		goto fail;
	}
	if (rman_get_size(sc->mem) < RP1SPI_MIN_SIZE) {
		device_printf(dev, "register slot too small\n");
		error = ENXIO;
		goto fail;
	}

	rp1spiHwQuiesce(sc);
	version = RP1SPI_READ(sc, RP1SPI_VERSION_REG);
	if (version == 0xffffffffu) {
		/* A block that does not answer (clock off, in reset). */
		device_printf(dev, "registers read all ones; not attached\n");
		error = ENXIO;
		goto fail;
	}
	if (version != RP1SPI_VERSION_ID)
		device_printf(dev, "SSI_VERSION_ID %#x, expected %#x\n",
		    version, RP1SPI_VERSION_ID);
	sc->depth = rp1spiProbeDepth(sc);
	rp1spiClock(sc);
	rp1spiIntrAttach(sc);
	rp1spiSysctl(sc);

	sc->busdev = device_add_child(dev, "spibus", DEVICE_UNIT_ANY);
	if (sc->busdev == NULL) {
		device_printf(dev, "cannot add spibus\n");
		error = ENXIO;
		goto fail;
	}
	bus_attach_children(dev);
	device_printf(dev, "SPI%u, %u chip selects, FIFO %u, %s\n", sc->unit,
	    rp1spiCsCount(sc->unit), sc->depth,
	    sc->polled ? "polled" : "interrupt");
	return (0);

fail:
	rp1spiDetach(dev);
	return (error);
}

/* Undoes rp1spiAttach in reverse; safe after a partial attach. */
static int
rp1spiDetach(device_t dev)
{
	struct rp1spiSoftc *sc = device_get_softc(dev);
	int error;

	/* Fails while spigen is open; then nothing has been undone. */
	error = bus_generic_detach(dev);
	if (error != 0)
		return (error);
	sc->busdev = NULL;
	if (sc->sysctlReady) {
		sysctl_ctx_free(&sc->sysctlCtx);
		sc->sysctlReady = false;
	}
	if (mtx_initialized(&sc->mtx)) {
		mtx_lock(&sc->mtx);
		sc->detaching = true;
		while (sc->busy)
			mtx_sleep(sc, &sc->mtx, 0, "rp1spid", hz);
		mtx_unlock(&sc->mtx);
	}
	if (sc->mem != NULL)
		rp1spiHwQuiesce(sc);
	rp1spiIntrDetach(sc);
	if (sc->mem != NULL) {
		bus_release_resource(dev, sc->mem);
		sc->mem = NULL;
	}
	if (mtx_initialized(&sc->mtx))
		mtx_destroy(&sc->mtx);
	return (0);
}

static device_method_t rp1spiMethods[] = {
	DEVMETHOD(device_probe,		rp1spiProbe),
	DEVMETHOD(device_attach,	rp1spiAttach),
	DEVMETHOD(device_detach,	rp1spiDetach),

	DEVMETHOD(spibus_transfer,	rp1spiTransfer),

	DEVMETHOD_END
};

/* Class "spi": the class spibus attaches to (spibus.c). */
DEFINE_CLASS_0(spi, rp1spiDriver, rp1spiMethods,
    sizeof(struct rp1spiSoftc));

DRIVER_MODULE(rp1spi, rp1, rp1spiDriver, NULL, NULL);
MODULE_DEPEND(rp1spi, rp1, RP1_BUS_VERSION, RP1_BUS_VERSION,
    RP1_BUS_VERSION);
MODULE_DEPEND(rp1spi, spibus, 1, 1, 1);
MODULE_VERSION(rp1spi, 1);
