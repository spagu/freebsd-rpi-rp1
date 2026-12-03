/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Every pin as found at attach, and the way back at detach.  Attach
 * (rp1gpioStateSave) reads CTRL, pad, RIO OE and RIO OUT of all 54 pins,
 * banks 0 to 2.  Whoever changes a pin (setflags, set, toggle, func)
 * marks it with rp1gpioTouch(); detach (rp1gpioStateRestore) puts back
 * exactly the marked pins, in the order rp1gpioRestorePlan() gives.  The
 * fan pin is never marked, and the restore skips it as well.
 *
 * Locking: Touch is atomic.  Save runs in attach and Restore in detach,
 * with the pin writers gone; Restore still takes sc->mtx, like every
 * other read-modify-write of CTRL and pad.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/atomic.h>
#include <machine/bus.h>

#include "rp1_bus.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"
#include "rp1gpio_state_logic.h"
#include "rp1gpio_var.h"

void
rp1gpioTouch(struct rp1gpioSoftc *sc, const struct rp1gpioPin *p)
{

	atomic_set_32(&sc->touched[p->bank], p->mask);
}

/* Records CTRL, pad, OE and OUT of every pin as the firmware left them. */
void
rp1gpioStateSave(struct rp1gpioSoftc *sc)
{
	struct rp1gpioPin p;
	uint32_t pin, oe[RP1_GPIO_BANKS], out[RP1_GPIO_BANKS];
	u_int bank;

	for (bank = 0; bank < RP1_GPIO_BANKS; bank++) {
		sc->touched[bank] = 0;
		oe[bank] = bus_read_4(sc->res[RP1_GPIO_RID_RIO + bank],
		    RP1GPIO_RIO_OE);
		out[bank] = bus_read_4(sc->res[RP1_GPIO_RID_RIO + bank],
		    RP1GPIO_RIO_OUT);
	}
	for (pin = 0; pin < RP1_GPIO_PINS; pin++) {
		rp1gpioPinFind(pin, &p);
		sc->saved[pin].ctrl = bus_read_4(RP1GPIO_CTRL_RES(sc, &p),
		    RP1GPIO_CTRL(p.index));
		sc->saved[pin].pad = bus_read_4(RP1GPIO_PADS_RES(sc, &p),
		    RP1GPIO_PAD(p.index));
		sc->saved[pin].oe = (oe[p.bank] & p.mask) != 0;
		sc->saved[pin].out = (out[p.bank] & p.mask) != 0;
	}
}

/* The pad write, then the CTRL write, of a restore plan. */
static void
rp1gpioRestorePadCtrl(struct rp1gpioSoftc *sc, const struct rp1gpioPin *p,
    const struct rp1gpioRestore *r)
{

	mtx_assert(&sc->mtx, MA_OWNED);
	bus_write_4(RP1GPIO_PADS_RES(sc, p), RP1GPIO_PAD(p->index), r->pad);
	bus_write_4(RP1GPIO_CTRL_RES(sc, p), RP1GPIO_CTRL(p->index), r->ctrl);
}

/* Mirror of rp1gpioStateSave(); the registers are still mapped. */
void
rp1gpioStateRestore(struct rp1gpioSoftc *sc)
{
	struct rp1gpioRestore r;
	struct rp1gpioPin p;
	struct resource *rio;
	uint32_t ctrl, pad, pin;
	u_int bank;

	for (bank = 0; bank < RP1_GPIO_BANKS; bank++) {
		if (sc->res[RP1_GPIO_RID_CTRL + bank] == NULL ||
		    sc->res[RP1_GPIO_RID_RIO + bank] == NULL ||
		    sc->res[RP1_GPIO_RID_PADS + bank] == NULL)
			return;
	}
	mtx_lock(&sc->mtx);
	for (pin = 0; pin < RP1_GPIO_PINS; pin++) {
		rp1gpioPinFind(pin, &p);
		if ((sc->touched[p.bank] & p.mask) == 0 ||
		    rp1gpioPinWritable(pin) != 0)
			continue;
		rio = RP1GPIO_RIO_RES(sc, &p);
		ctrl = bus_read_4(RP1GPIO_CTRL_RES(sc, &p),
		    RP1GPIO_CTRL(p.index));
		pad = bus_read_4(RP1GPIO_PADS_RES(sc, &p),
		    RP1GPIO_PAD(p.index));
		rp1gpioRestorePlan(&sc->saved[pin], ctrl, pad, &r);
		/*
		 * Normally RIO first, then pad and CTRL.  With an override
		 * in the saved CTRL it is pad and CTRL first, so the
		 * firmware's override blocks the drive before RIO returns
		 * to the saved OE and OUT (rp1gpioRestorePlan()).
		 */
		if (r.ctrlFirst)
			rp1gpioRestorePadCtrl(sc, &p, &r);
		if (r.oeFirst) {
			bus_write_4(rio, RP1GPIO_RIO_OE + r.oeAlias, p.mask);
			bus_write_4(rio, RP1GPIO_RIO_OUT + r.outAlias, p.mask);
		} else {
			bus_write_4(rio, RP1GPIO_RIO_OUT + r.outAlias, p.mask);
			bus_write_4(rio, RP1GPIO_RIO_OE + r.oeAlias, p.mask);
		}
		if (!r.ctrlFirst)
			rp1gpioRestorePadCtrl(sc, &p, &r);
	}
	for (bank = 0; bank < RP1_GPIO_BANKS; bank++)
		sc->touched[bank] = 0;
	mtx_unlock(&sc->mtx);
}
