/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Interrupts of the rp1 bus, route A of docs/interrupts.md: every
 * enabled RP1 vector raises the one line PINT, shared with xhci0 and
 * xhci1.  rp1 maps PINT, puts one filter on it and hands each pending
 * vector to an intr_event of its own, which runs the child's filter
 * and, when asked, the child's ithread.  rp1 is not an INTRNG PIC:
 * intr_pic_deregister() panics in 15.1 (sys/kern/subr_intr.c:874-878).
 *
 * This file: the line and the filter.  rp1_intr_child.c has each
 * vector's intr_event and bus_setup_intr with its relatives, rp1_res.c
 * the vector resources, rp1_intr_logic.c the bit arithmetic.
 *
 * Tunables: hw.rp1.iack=1 sets IACK_EN with ENABLE and writes IACK
 * after each handler (board check C2); hw.rp1.callall=1 calls every
 * enabled vector on each interrupt instead of reading INTSTATL/H.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/interrupt.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <machine/atomic.h>
#include <machine/bus.h>
#include <machine/cpu.h>
#include <machine/resource.h>

#include <contrib/dev/acpica/include/acpi.h>
#include <dev/acpica/acpivar.h>

#include "rp1_bus.h"
#include "rp1_intr_logic.h"
#include "rp1_reg.h"
#include "rp1_var.h"

/*
 * The filter on PINT.  FILTER_STRAY when no vector of rp1 is pending, so
 * that the line's other handlers (xhci) are judged on their own.
 */
static int
rp1IntrFilter(void *arg)
{
	struct rp1Softc *sc = arg;
	struct rp1Vector *vec;
	uint64_t enabled, pending;
	uint32_t lo, hi;
	u_int phase;
	int v;

	/* Counted before intrEnabled is read: rp1IntrBarrier() waits. */
	phase = atomic_load_acq_int(&sc->intrPhase);
	atomic_add_int(&sc->intrActive[phase], 1);
	atomic_thread_fence_seq_cst();
	enabled = atomic_load_acq_64(&sc->intrEnabled);
	pending = 0;
	if (enabled == 0)
		goto out;
	lo = hi = 0;
	if (!sc->intrCallAll) {
		lo = bus_read_4(sc->pcieRes, RP1_INTSTATL);
		hi = bus_read_4(sc->pcieRes, RP1_INTSTATH);
	}
	pending = rp1IntrPending(lo, hi, enabled, sc->intrCallAll);
	for (v = rp1IntrNext(pending, -1); v >= 0;
	    v = rp1IntrNext(pending, v)) {
		vec = &sc->vec[v];
		atomic_add_64(&vec->count, 1);
		if (intr_event_handle(vec->ie, NULL) != 0)
			atomic_add_64(&vec->stray, 1);
	}
out:
	atomic_add_rel_int(&sc->intrActive[phase], -1);
	/* With callall rp1 cannot tell whether anything was its own. */
	return (pending == 0 || sc->intrCallAll ? FILTER_STRAY :
	    FILTER_HANDLED);
}

/*
 * The filter's barrier, as intr_event_barrier() in kern_intr.c: drain
 * the idle generation, switch generations, drain the old one.  After it
 * no filter run can still dispatch a vector the caller has just cleared
 * from intrEnabled, so a child's handler may be removed and freed: with
 * an ithread, intr_event_remove_handler() unlinks it without a barrier
 * of its own (kern_intr.c:896-907).  Callers hold intrLock.
 */
void
rp1IntrBarrier(struct rp1Softc *sc)
{
	u_int phase;

	sx_assert(&sc->intrLock, SA_XLOCKED);
	/*
	 * The caller's store to intrEnabled before any count is read: a run
	 * whose count is missed below then reads the new mask (the filter
	 * fences between its count and its read the same way).
	 */
	atomic_thread_fence_seq_cst();
	phase = sc->intrPhase;
	while (atomic_load_acq_int(&sc->intrActive[!phase]) != 0)
		cpu_spinwait();
	atomic_store_rel_int(&sc->intrPhase, !phase);
	atomic_thread_fence_seq_cst();
	while (atomic_load_acq_int(&sc->intrActive[phase]) != 0)
		cpu_spinwait();
	atomic_thread_fence_acq();
}

/*
 * PINT, mapped and set up.  Without it rp1 still attaches; children
 * then get ENXIO from bus_setup_intr and may poll.
 */
static int
rp1IntrLine(struct rp1Softc *sc)
{
	ACPI_HANDLE handle = acpi_get_handle(device_get_parent(sc->dev));
	UINT32 pint;
	int rid;

	sc->pcieRes = rp1Map(sc, RP1_RID_PCIE, RP1_PCIE_OFF, RP1_SLOT_SIZE);
	if (sc->pcieRes == NULL)
		return (ENXIO);
	if (ACPI_FAILURE(acpi_GetInteger(handle, RP1_ACPI_PINT, &pint)))
		return (ENOENT);
	/* Level, active high: what the firmware declares for PINT. */
	sc->pintIrq = acpi_map_intr(sc->dev, pint, NULL);
	sc->pintMapped = true;
	rid = 0;
	sc->pintRes = bus_alloc_resource(sc->dev, SYS_RES_IRQ, &rid,
	    sc->pintIrq, sc->pintIrq, 1, RF_ACTIVE | RF_SHAREABLE);
	if (sc->pintRes == NULL)
		return (EBUSY);
	return (bus_setup_intr(sc->dev, sc->pintRes,
	    INTR_TYPE_MISC | INTR_MPSAFE, rp1IntrFilter, NULL, sc,
	    &sc->pintCookie));
}

/* Mirror of rp1IntrLine(); safe at any point of it. */
static void
rp1IntrLineDetach(struct rp1Softc *sc)
{

	if (sc->pintCookie != NULL) {
		bus_teardown_intr(sc->dev, sc->pintRes, sc->pintCookie);
		sc->pintCookie = NULL;
	}
	if (sc->pintRes != NULL) {
		bus_release_resource(sc->dev, sc->pintRes);
		sc->pintRes = NULL;
	}
	if (sc->pintMapped) {
		intr_unmap_irq(sc->pintIrq);
		sc->pintMapped = false;
	}
	if (sc->pcieRes != NULL) {
		bus_release_resource(sc->dev, sc->pcieRes);
		sc->pcieRes = NULL;
	}
}

int
rp1IntrAttach(struct rp1Softc *sc)
{
	int error, v;

	sx_init(&sc->intrLock, "rp1intr");
	mtx_init(&sc->intrSpin, "rp1intrspin", NULL, MTX_SPIN);
	sc->intrLocks = true;
	TUNABLE_BOOL_FETCH("hw.rp1.iack", &sc->intrIack);
	TUNABLE_BOOL_FETCH("hw.rp1.callall", &sc->intrCallAll);
	for (v = 0; v < RP1_INT_COUNT; v++) {
		sc->vec[v].sc = sc;
		sc->vec[v].vector = v;
	}
	sc->irqRman.rm_type = RMAN_ARRAY;
	sc->irqRman.rm_descr = "RP1 interrupt vectors";
	error = rman_init(&sc->irqRman);
	if (error != 0)
		return (error);
	sc->irqRmanReady = true;
	error = rman_manage_region(&sc->irqRman, 0, RP1_INT_COUNT - 1);
	if (error != 0)
		return (error);

	error = rp1IntrLine(sc);
	if (error != 0) {
		device_printf(sc->dev, "no interrupts (%d)\n", error);
		rp1IntrLineDetach(sc);
	}
	return (0);
}

/*
 * Mirror of rp1IntrAttach(), after the children are gone.  A vector a
 * child left enabled is switched off before the filter goes, so that
 * the line the USB controllers share is never left asserted; vectors
 * 31 and 36 are never in intrEnabled.
 */
void
rp1IntrDetach(struct rp1Softc *sc)
{
	struct rp1Vector *vec;
	int v;

	if (sc->pcieRes != NULL) {
		for (v = rp1IntrNext(sc->intrEnabled, -1); v >= 0;
		    v = rp1IntrNext(sc->intrEnabled, v))
			rp1IntrVectorOff(sc, v);
	}
	rp1IntrLineDetach(sc);
	for (v = 0; v < RP1_INT_COUNT; v++) {
		vec = &sc->vec[v];
		if (vec->ie != NULL && intr_event_destroy(vec->ie) == 0)
			vec->ie = NULL;
		if (vec->ie != NULL)
			device_printf(sc->dev, "vector %d still in use\n", v);
	}
	if (sc->irqRmanReady) {
		rman_fini(&sc->irqRman);
		sc->irqRmanReady = false;
	}
	if (sc->intrLocks) {
		mtx_destroy(&sc->intrSpin);
		sx_destroy(&sc->intrLock);
		sc->intrLocks = false;
	}
}
