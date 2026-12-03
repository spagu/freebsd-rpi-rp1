/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Child interrupts of the rp1 bus: each RP1 vector a child sets up gets
 * an intr_event of its own, created at the first bus_setup_intr and
 * destroyed in rp1's detach after the filter on PINT is gone, so the
 * filter never sees a freed event.  The event runs the child's filter
 * and schedules the child's ithread with the stock interrupt code
 * (sys/kern/kern_intr.c), with rp1's hooks around it: the level vector
 * is masked while the ithread runs and unmasked after.
 *
 * The vector is enabled in MSIX_CFG only after the first handler is in
 * place, and disabled before the last one goes.  intrLock (sx)
 * serialises setup and teardown; intrSpin orders the enable bit
 * against the ithread hook that sets it again.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/interrupt.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <machine/atomic.h>
#include <machine/bus.h>

#include "rp1_bus.h"
#include "rp1_intr_logic.h"
#include "rp1_reg.h"
#include "rp1_var.h"

/* Vector v on: rp1 dispatches it, then RP1 raises it. */
void
rp1IntrVectorOn(struct rp1Softc *sc, u_int v)
{

	mtx_lock_spin(&sc->intrSpin);
	/* Release: the filter that sees the bit also sees vec->ie. */
	atomic_set_rel_64(&sc->intrEnabled, rp1IntrBit(v));
	bus_write_4(sc->pcieRes, RP1_PCIE_SET + rp1IntrCfgOff(v),
	    rp1IntrEnableBits(sc->intrIack));
	mtx_unlock_spin(&sc->intrSpin);
}

/* Vector v off: RP1 stops raising it, then rp1 stops dispatching it. */
void
rp1IntrVectorOff(struct rp1Softc *sc, u_int v)
{

	mtx_lock_spin(&sc->intrSpin);
	bus_write_4(sc->pcieRes, RP1_PCIE_CLR + rp1IntrCfgOff(v),
	    rp1IntrEnableBits(sc->intrIack));
	atomic_clear_64(&sc->intrEnabled, rp1IntrBit(v));
	mtx_unlock_spin(&sc->intrSpin);
}

/* Before a child's ithread runs: the level source stays, so mask it. */
static void
rp1IntrPreIthread(void *arg)
{
	struct rp1Vector *vec = arg;

	bus_write_4(vec->sc->pcieRes, RP1_PCIE_CLR +
	    rp1IntrCfgOff(vec->vector), RP1_MSIX_CFG_ENABLE);
}

/* After the ithread: unmask, unless teardown switched the vector off. */
static void
rp1IntrPostIthread(void *arg)
{
	struct rp1Vector *vec = arg;
	struct rp1Softc *sc = vec->sc;
	uint32_t bits;

	mtx_lock_spin(&sc->intrSpin);
	if ((sc->intrEnabled & rp1IntrBit(vec->vector)) != 0) {
		bits = RP1_MSIX_CFG_ENABLE |
		    (sc->intrIack ? RP1_MSIX_CFG_IACK : 0);
		bus_write_4(sc->pcieRes, RP1_PCIE_SET +
		    rp1IntrCfgOff(vec->vector), bits);
	}
	mtx_unlock_spin(&sc->intrSpin);
}

/* After the child's filter handled it: IACK, if hw.rp1.iack. */
static void
rp1IntrPostFilter(void *arg)
{
	struct rp1Vector *vec = arg;

	if (vec->sc->intrIack)
		bus_write_4(vec->sc->pcieRes, RP1_PCIE_SET +
		    rp1IntrCfgOff(vec->vector), RP1_MSIX_CFG_IACK);
}

/* The vector of an rp1 interrupt resource the child holds, or NULL. */
static struct rp1Vector *
rp1IntrVector(struct rp1Softc *sc, device_t child, struct resource *irq)
{
	u_int v;

	if (irq == NULL || !sc->irqRmanReady ||
	    !rman_is_region_manager(irq, &sc->irqRman) ||
	    rman_get_device(irq) != child)
		return (NULL);
	v = rman_get_start(irq);
	return (rp1IntrVectorUsable(v) ? &sc->vec[v] : NULL);
}

int
rp1SetupIntr(device_t dev, device_t child, struct resource *irq,
    int flags, driver_filter_t *filter, driver_intr_t *intr, void *arg,
    void **cookiep)
{
	struct rp1Softc *sc = device_get_softc(dev);
	struct rp1Vector *vec;
	int error;

	vec = rp1IntrVector(sc, child, irq);
	if (vec == NULL || (rman_get_flags(irq) & RF_ACTIVE) == 0)
		return (EINVAL);
	if (sc->pintCookie == NULL)
		return (ENXIO);
	sx_xlock(&sc->intrLock);
	error = 0;
	if (vec->ie == NULL)
		error = intr_event_create(&vec->ie, vec, 0, vec->vector,
		    rp1IntrPreIthread, rp1IntrPostIthread, rp1IntrPostFilter,
		    NULL, "rp1:%u", vec->vector);
	if (error == 0)
		error = intr_event_add_handler(vec->ie,
		    device_get_nameunit(child), filter, intr, arg,
		    intr_priority(flags), flags, cookiep);
	if (error == 0 && vec->handlers++ == 0)
		rp1IntrVectorOn(sc, vec->vector);
	sx_xunlock(&sc->intrLock);
	return (error);
}

int
rp1TeardownIntr(device_t dev, device_t child, struct resource *irq,
    void *cookie)
{
	struct rp1Softc *sc = device_get_softc(dev);
	struct rp1Vector *vec;
	int error;

	vec = rp1IntrVector(sc, child, irq);
	if (vec == NULL || vec->ie == NULL)
		return (EINVAL);
	sx_xlock(&sc->intrLock);
	/*
	 * Off and drained first, whatever handlers stay: the event's ithread
	 * unlinks an ithread handler while the filter may still walk the
	 * list, which is safe only while nothing dispatches the vector.
	 */
	rp1IntrVectorOff(sc, vec->vector);
	rp1IntrBarrier(sc);
	error = intr_event_remove_handler(cookie);
	if (error == 0)
		vec->handlers--;
	if (vec->handlers != 0)
		rp1IntrVectorOn(sc, vec->vector);
	sx_xunlock(&sc->intrLock);
	return (error);
}

int
rp1DescribeIntr(device_t dev, device_t child, struct resource *irq,
    void *cookie, const char *descr)
{
	struct rp1Vector *vec;

	vec = rp1IntrVector(device_get_softc(dev), child, irq);
	if (vec == NULL || vec->ie == NULL)
		return (EINVAL);
	return (intr_event_describe_handler(vec->ie, cookie, descr));
}

/*
 * Binding and suspending act on the GIC line, which the USB controllers
 * share; a child may not change them.
 */
int
rp1BindIntr(device_t dev __unused, device_t child __unused,
    struct resource *irq __unused, int cpu __unused)
{

	return (EOPNOTSUPP);
}

int
rp1IntrUnsupported(device_t dev __unused, device_t child __unused,
    struct resource *irq __unused)
{

	return (EOPNOTSUPP);
}
