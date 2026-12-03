/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Alternate functions (FUNCSEL) of the 40-pin header pins, GPIO 0-27
 * (bank 0).  Two ways in: the exported rp1gpioPinFunc() for other
 * modules (driver/include/rp1gpio.h) and the sysctls
 * dev.gpio.N.pin.J.func (read or write the FUNCSEL number) and
 * dev.gpio.N.pin.J.funcname (the datasheet's name, read only), for board
 * tests from userland.  Both go through rp1gpioFuncSet().
 *
 * Setting a function writes the pad first (input enable on, output
 * disable off; the pad resets to IE 0 and OD 1, datasheet table 21) and
 * then CTRL (overrides cleared, FUNCSEL), under sc->mtx like gpio(4)
 * setflags.  Attach records CTRL and pad of every bank 0 pin; detach puts
 * FUNCSEL, the overrides, IE and OD back for the pins whose function we
 * set.  Banks 1 and 2 (rp1fan's GPIO45) are never touched.
 *
 * gpio(4): setflags with INPUT or OUTPUT selects SYS_RIO again
 * (rp1gpioCtrlForGpio), so gpioctl -c J IN undoes a mux set here.  It
 * also marks the pin in funcPins, so detach restores pins changed through
 * gpioctl too (FUNCSEL, overrides, IE, OD, pulls and the RIO OE bit).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/bus.h>

#include "rp1_bus.h"
#include "rp1gpio.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"
#include "rp1gpio_var.h"

#define	RP1GPIO_BANK0_CTRL(sc)	((sc)->res[RP1_GPIO_RID_CTRL])
#define	RP1GPIO_BANK0_PADS(sc)	((sc)->res[RP1_GPIO_RID_PADS])

/* The rp1gpio softc of dev, or NULL when dev is not an attached one. */
static struct rp1gpioSoftc *
rp1gpioFuncSoftc(device_t dev)
{

	if (dev == NULL || device_get_driver(dev) != &rp1gpioDriver ||
	    !device_is_attached(dev))
		return (NULL);
	return (device_get_softc(dev));
}

static int
rp1gpioFuncSet(struct rp1gpioSoftc *sc, u_int pin, u_int funcsel)
{
	uint32_t ctrl, pad;
	int error;

	error = rp1gpioFuncCheck(pin, funcsel);
	if (error != 0)
		return (error);
	mtx_lock(&sc->mtx);
	pad = bus_read_4(RP1GPIO_BANK0_PADS(sc), RP1GPIO_PAD(pin));
	bus_write_4(RP1GPIO_BANK0_PADS(sc), RP1GPIO_PAD(pin),
	    rp1gpioPadForFunc(pad));
	ctrl = bus_read_4(RP1GPIO_BANK0_CTRL(sc), RP1GPIO_CTRL(pin));
	bus_write_4(RP1GPIO_BANK0_CTRL(sc), RP1GPIO_CTRL(pin),
	    rp1gpioCtrlForFunc(ctrl, funcsel));
	sc->funcPins |= 1u << pin;
	mtx_unlock(&sc->mtx);
	return (0);
}

static uint32_t
rp1gpioFuncGet(struct rp1gpioSoftc *sc, u_int pin)
{
	uint32_t ctrl;

	mtx_lock(&sc->mtx);
	ctrl = bus_read_4(RP1GPIO_BANK0_CTRL(sc), RP1GPIO_CTRL(pin));
	mtx_unlock(&sc->mtx);
	return (rp1gpioFuncOf(ctrl));
}

device_t
rp1gpioDevice(void)
{
	devclass_t dc;
	device_t dev;
	int unit;

	dc = devclass_find("gpio");
	if (dc == NULL)
		return (NULL);
	for (unit = 0; unit <= devclass_get_maxunit(dc); unit++) {
		dev = devclass_get_device(dc, unit);
		if (rp1gpioFuncSoftc(dev) != NULL)
			return (dev);
	}
	return (NULL);
}

int
rp1gpioPinFunc(device_t gpioDev, u_int pin, u_int funcsel)
{
	struct rp1gpioSoftc *sc = rp1gpioFuncSoftc(gpioDev);

	if (sc == NULL)
		return (ENXIO);
	return (rp1gpioFuncSet(sc, pin, funcsel));
}

int
rp1gpioPinGetFunc(device_t gpioDev, u_int pin, u_int *funcsel)
{
	struct rp1gpioSoftc *sc = rp1gpioFuncSoftc(gpioDev);

	if (sc == NULL)
		return (ENXIO);
	if (rp1gpioPinWritable(pin) != 0)
		return (EINVAL);
	*funcsel = rp1gpioFuncGet(sc, pin);
	return (0);
}

static int
rp1gpioSysctlFunc(SYSCTL_HANDLER_ARGS)
{
	struct rp1gpioSoftc *sc = arg1;
	int error, j = arg2, funcsel;

	funcsel = rp1gpioFuncGet(sc, j);
	error = sysctl_handle_int(oidp, &funcsel, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	return (rp1gpioFuncSet(sc, j, funcsel));
}

static int
rp1gpioSysctlFuncName(SYSCTL_HANDLER_ARGS)
{
	struct rp1gpioSoftc *sc = arg1;
	const char *name;
	char buf[32];

	name = rp1gpioFuncName(arg2, rp1gpioFuncGet(sc, arg2));
	strlcpy(buf, name != NULL ? name : "reserved", sizeof(buf));
	return (sysctl_handle_string(oidp, buf, sizeof(buf), req));
}

void
rp1gpioFuncSysctl(struct rp1gpioSoftc *sc, struct sysctl_oid_list *pinList,
    int j)
{
	struct sysctl_ctx_list *ctx = &sc->sysctlCtx;

	SYSCTL_ADD_PROC(ctx, pinList, OID_AUTO, "func",
	    CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_MPSAFE, sc, j,
	    rp1gpioSysctlFunc, "I",
	    "FUNCSEL: 0 to 8 for a0 to a8, 5 is plain GPIO, 31 none");
	SYSCTL_ADD_PROC(ctx, pinList, OID_AUTO, "funcname",
	    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, j,
	    rp1gpioSysctlFuncName, "A", "Name of the selected function");
}

/* Records CTRL and pad of every bank 0 pin as the firmware left them. */
void
rp1gpioFuncAttach(struct rp1gpioSoftc *sc)
{
	int j;

	sc->funcPins = 0;
	sc->savedOe = bus_read_4(sc->res[RP1_GPIO_RID_RIO], RP1GPIO_RIO_OE) &
	    ((1u << RP1GPIO_WRITABLE_PINS) - 1);
	for (j = 0; j < RP1GPIO_WRITABLE_PINS; j++) {
		sc->savedCtrl[j] = bus_read_4(RP1GPIO_BANK0_CTRL(sc),
		    RP1GPIO_CTRL(j));
		sc->savedPad[j] = bus_read_4(RP1GPIO_BANK0_PADS(sc),
		    RP1GPIO_PAD(j));
	}
}

/* Mirror of rp1gpioFuncAttach(); the registers are still mapped. */
void
rp1gpioFuncDetach(struct rp1gpioSoftc *sc)
{
	struct resource *rio = sc->res[RP1_GPIO_RID_RIO];
	uint32_t ctrl, pad, mask;
	int j;

	if (RP1GPIO_BANK0_CTRL(sc) == NULL || RP1GPIO_BANK0_PADS(sc) == NULL ||
	    rio == NULL)
		return;
	mtx_lock(&sc->mtx);
	for (j = 0; j < RP1GPIO_WRITABLE_PINS; j++) {
		mask = 1u << j;
		if ((sc->funcPins & mask) == 0)
			continue;
		/* Stop driving first: OE as found, then function, then pad. */
		bus_write_4(rio, RP1GPIO_RIO_OE + ((sc->savedOe & mask) != 0 ?
		    RP1GPIO_ALIAS_SET : RP1GPIO_ALIAS_CLR), mask);
		ctrl = bus_read_4(RP1GPIO_BANK0_CTRL(sc), RP1GPIO_CTRL(j));
		bus_write_4(RP1GPIO_BANK0_CTRL(sc), RP1GPIO_CTRL(j),
		    rp1gpioCtrlRestore(ctrl, sc->savedCtrl[j]));
		pad = bus_read_4(RP1GPIO_BANK0_PADS(sc), RP1GPIO_PAD(j));
		bus_write_4(RP1GPIO_BANK0_PADS(sc), RP1GPIO_PAD(j),
		    rp1gpioPadRestore(pad, sc->savedPad[j]));
	}
	sc->funcPins = 0;
	mtx_unlock(&sc->mtx);
}
