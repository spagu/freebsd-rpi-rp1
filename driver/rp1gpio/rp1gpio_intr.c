/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Edge counting on the 40-pin header (bank 0) from RP1 vector 0, which
 * the rp1 bus demultiplexes (docs/interrupts.md).  A pin's edge mode is
 * set with the sysctl dev.gpio.N.pin.J.edge (0 none, 1 rising, 2
 * falling, 3 both) and its count read at dev.gpio.N.pin.J.edges.
 *
 * Not through gpio(4) interrupt flags: gpioc and gpio_alloc_intr_resource
 * map pin interrupts through an INTRNG PIC (sys/dev/gpio/gpiobus.c:95-115),
 * and a PIC cannot be deregistered in 15.1 (docs/bus-design.md).
 *
 * Registers (RP1 datasheet 3.1.2, tables 6, 8, 16-18): CTRL IRQMASK
 * selects the edge, the edge latches until CTRL IRQRESET, PCIE_INTE
 * enables the pin into vector 0, PCIE_INTS shows what is pending.  The
 * filter resets each pending latch through the CTRL SET alias, which
 * needs no lock; the mode is changed under sc->mtx like other CTRL
 * read-modify-writes.  Banks 1 and 2 are never touched.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/atomic.h>
#include <machine/bus.h>
#include <machine/resource.h>

#include "rp1_bus.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"
#include "rp1gpio_var.h"

#define	RP1GPIO_BANK0(sc)	((sc)->res[RP1_GPIO_RID_CTRL])
#define	RP1GPIO_BANK0_PINS	((1u << RP1GPIO_WRITABLE_PINS) - 1)

static int
rp1gpioIntr(void *arg)
{
	struct rp1gpioSoftc *sc = arg;
	uint32_t pending;
	int j;

	pending = rp1gpioIntPending(bus_read_4(RP1GPIO_BANK0(sc),
	    RP1GPIO_PCIE_INTS), atomic_load_acq_32(&sc->edgePins));
	if (pending == 0)
		return (FILTER_STRAY);
	for (j = 0; j < RP1GPIO_WRITABLE_PINS; j++) {
		if ((pending & (1u << j)) == 0)
			continue;
		bus_write_4(RP1GPIO_BANK0(sc), RP1GPIO_ALIAS_SET +
		    RP1GPIO_CTRL(j), RP1GPIO_CTRL_IRQRESET);
		atomic_add_64(&sc->edges[j], 1);
	}
	return (FILTER_HANDLED);
}

/* Pin j to mode: off in PCIE_INTE first, latch reset, then on again. */
static void
rp1gpioEdgeSet(struct rp1gpioSoftc *sc, int j, int mode)
{
	struct resource *res = RP1GPIO_BANK0(sc);
	uint32_t ctrl, mask = 1u << j;

	mtx_lock(&sc->mtx);
	bus_write_4(res, RP1GPIO_ALIAS_CLR + RP1GPIO_PCIE_INTE, mask);
	atomic_clear_32(&sc->edgePins, mask);
	ctrl = bus_read_4(res, RP1GPIO_CTRL(j));
	bus_write_4(res, RP1GPIO_CTRL(j), rp1gpioCtrlForEdge(ctrl, mode));
	bus_write_4(res, RP1GPIO_ALIAS_SET + RP1GPIO_CTRL(j),
	    RP1GPIO_CTRL_IRQRESET);
	if (mode != RP1GPIO_EDGE_NONE) {
		atomic_set_32(&sc->edgePins, mask);
		bus_write_4(res, RP1GPIO_ALIAS_SET + RP1GPIO_PCIE_INTE, mask);
	}
	mtx_unlock(&sc->mtx);
}

/* Detach: pin j off, its interrupt mask back as the firmware left it. */
static void
rp1gpioEdgeRestore(struct rp1gpioSoftc *sc, int j)
{
	struct resource *res = RP1GPIO_BANK0(sc);
	uint32_t ctrl, restored;

	if ((sc->edgePins & (1u << j)) != 0)
		rp1gpioEdgeSet(sc, j, RP1GPIO_EDGE_NONE);
	mtx_lock(&sc->mtx);
	ctrl = bus_read_4(res, RP1GPIO_CTRL(j));
	restored = rp1gpioCtrlRestoreIrq(ctrl, sc->savedCtrl[j]);
	if (restored != ctrl)
		bus_write_4(res, RP1GPIO_CTRL(j), restored);
	mtx_unlock(&sc->mtx);
}

static int
rp1gpioSysctlEdge(SYSCTL_HANDLER_ARGS)
{
	struct rp1gpioSoftc *sc = arg1;
	int error, j = arg2, mode;

	mtx_lock(&sc->mtx);
	mode = rp1gpioEdgeDecode(bus_read_4(RP1GPIO_BANK0(sc),
	    RP1GPIO_CTRL(j)));
	mtx_unlock(&sc->mtx);
	error = sysctl_handle_int(oidp, &mode, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	if (!rp1gpioEdgeValid(j, mode))
		return (EINVAL);
	if (sc->intrCookie == NULL && mode != RP1GPIO_EDGE_NONE)
		return (ENXIO);
	rp1gpioEdgeSet(sc, j, mode);
	return (0);
}

static void
rp1gpioIntrSysctl(struct rp1gpioSoftc *sc)
{
	struct sysctl_ctx_list *ctx = &sc->sysctlCtx;
	struct sysctl_oid_list *list, *pinList;
	char name[8];
	int j;

	sysctl_ctx_init(ctx);
	sc->sysctlReady = true;
	list = SYSCTL_CHILDREN(SYSCTL_ADD_NODE(ctx,
	    SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev)), OID_AUTO, "pin",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "Header pins (bank 0)"));
	for (j = 0; j < RP1GPIO_WRITABLE_PINS; j++) {
		snprintf(name, sizeof(name), "%d", j);
		pinList = SYSCTL_CHILDREN(SYSCTL_ADD_NODE(ctx, list, OID_AUTO,
		    name, CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "Pin"));
		SYSCTL_ADD_PROC(ctx, pinList, OID_AUTO, "edge",
		    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, j,
		    rp1gpioSysctlEdge, "I",
		    "Edges counted: 0 none, 1 rising, 2 falling, 3 both");
		SYSCTL_ADD_U64(ctx, pinList, OID_AUTO, "edges", CTLFLAG_RD,
		    &sc->edges[j], 0, "Edges seen");
		rp1gpioFuncSysctl(sc, pinList, j);
	}
}

/*
 * Without the vector (no PINT on rp1, or no rp1 interrupt support) the
 * pins still work as GPIO; only edge counting is refused.
 */
void
rp1gpioIntrAttach(struct rp1gpioSoftc *sc)
{
	int error, rid = RP1_RID_IRQ;

	rp1gpioIntrSysctl(sc);
	/* No pin of bank 0 raises the vector before we ask it to. */
	bus_write_4(RP1GPIO_BANK0(sc), RP1GPIO_ALIAS_CLR + RP1GPIO_PCIE_INTE,
	    RP1GPIO_BANK0_PINS);
	sc->irqRes = bus_alloc_resource_any(sc->dev, SYS_RES_IRQ, &rid,
	    RF_ACTIVE);
	if (sc->irqRes == NULL) {
		device_printf(sc->dev, "no interrupt; edges not counted\n");
		return;
	}
	error = bus_setup_intr(sc->dev, sc->irqRes,
	    INTR_TYPE_MISC | INTR_MPSAFE, rp1gpioIntr, NULL, sc,
	    &sc->intrCookie);
	if (error != 0) {
		device_printf(sc->dev, "interrupt not set up (%d); edges "
		    "not counted\n", error);
		bus_release_resource(sc->dev, sc->irqRes);
		sc->irqRes = NULL;
		sc->intrCookie = NULL;
	}
}

/* Mirror of rp1gpioIntrAttach(); the registers are still mapped. */
void
rp1gpioIntrDetach(struct rp1gpioSoftc *sc)
{
	bool attached = sc->sysctlReady;	/* set by rp1gpioIntrAttach */
	int j;

	if (attached) {
		sysctl_ctx_free(&sc->sysctlCtx);
		sc->sysctlReady = false;
	}
	if (attached && RP1GPIO_BANK0(sc) != NULL) {
		for (j = 0; j < RP1GPIO_WRITABLE_PINS; j++)
			rp1gpioEdgeRestore(sc, j);
	}
	if (sc->intrCookie != NULL) {
		bus_teardown_intr(sc->dev, sc->irqRes, sc->intrCookie);
		sc->intrCookie = NULL;
	}
	if (sc->irqRes != NULL) {
		bus_release_resource(sc->dev, sc->irqRes);
		sc->irqRes = NULL;
	}
}
