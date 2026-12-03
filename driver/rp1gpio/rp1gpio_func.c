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
 * tests from userland.  Both go through rp1gpioFuncSet().  The same
 * gate covers rp1gpioPinOut(), a plain output level for other modules
 * through the gpio(4) methods of rp1gpio_pin.c.
 *
 * Setting a function writes the pad first (input enable on, output
 * disable off; the pad resets to IE 0 and OD 1, datasheet table 21) and
 * then CTRL (overrides cleared, FUNCSEL), under sc->mtx like gpio(4)
 * setflags.  The pin is marked for rp1gpio_state.c, which puts it back as
 * found at detach.  Functions exist for bank 0 only (datasheet table 4
 * names no others); banks 1 and 2 are refused.
 *
 * gpio(4): setflags with INPUT or OUTPUT selects SYS_RIO again
 * (rp1gpioCtrlForGpio), so gpioctl -c J IN undoes a mux set here.
 *
 * Calls from other modules can race with devctl detach rp1gpio, and the
 * softc and its mutex are gone once detach returns.  The exported calls
 * therefore find the softc on rp1gpioFuncList, never through the
 * device_t alone, and keep rp1gpioFuncLock shared for the whole call.
 * Detach takes the lock exclusive to take the softc off the list: that
 * waits for the calls in flight, and no call finds the softc after it.
 * The lock is a module global, so it outlives every softc.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/gpio.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/queue.h>
#include <sys/rman.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <machine/bus.h>

#include "rp1_bus.h"
#include "rp1gpio.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"
#include "rp1gpio_var.h"

#define	RP1GPIO_BANK0_CTRL(sc)	((sc)->res[RP1_GPIO_RID_CTRL])
#define	RP1GPIO_BANK0_PADS(sc)	((sc)->res[RP1_GPIO_RID_PADS])

/* Attached softcs open to other modules, under rp1gpioFuncLock. */
static LIST_HEAD(, rp1gpioSoftc) rp1gpioFuncList =
    LIST_HEAD_INITIALIZER(rp1gpioFuncList);
static struct sx rp1gpioFuncLock;
SX_SYSINIT(rp1gpioFunc, &rp1gpioFuncLock, "rp1gpio func");

/*
 * The listed softc of dev, or NULL when dev is not an attached rp1gpio.
 * The caller holds rp1gpioFuncLock; dev is only compared, never used.
 */
static struct rp1gpioSoftc *
rp1gpioFuncSoftc(device_t dev)
{
	struct rp1gpioSoftc *sc;

	sx_assert(&rp1gpioFuncLock, SA_LOCKED);
	LIST_FOREACH(sc, &rp1gpioFuncList, funcLink) {
		if (sc->dev == dev)
			return (sc);
	}
	return (NULL);
}

void
rp1gpioFuncAttach(struct rp1gpioSoftc *sc)
{

	sx_xlock(&rp1gpioFuncLock);
	LIST_INSERT_HEAD(&rp1gpioFuncList, sc, funcLink);
	sc->funcListed = true;
	sx_xunlock(&rp1gpioFuncLock);
}

void
rp1gpioFuncDetach(struct rp1gpioSoftc *sc)
{

	/* Exclusive: waits until no exported call is in flight. */
	sx_xlock(&rp1gpioFuncLock);
	if (sc->funcListed) {
		LIST_REMOVE(sc, funcLink);
		sc->funcListed = false;
	}
	sx_xunlock(&rp1gpioFuncLock);
}

static int
rp1gpioFuncSet(struct rp1gpioSoftc *sc, u_int pin, u_int funcsel)
{
	struct rp1gpioPin p;
	uint32_t ctrl, pad;
	int error;

	error = rp1gpioFuncCheck(pin, funcsel);
	if (error != 0)
		return (error);
	rp1gpioPinFind(pin, &p);
	mtx_lock(&sc->mtx);
	pad = bus_read_4(RP1GPIO_BANK0_PADS(sc), RP1GPIO_PAD(pin));
	bus_write_4(RP1GPIO_BANK0_PADS(sc), RP1GPIO_PAD(pin),
	    rp1gpioPadForFunc(pad));
	ctrl = bus_read_4(RP1GPIO_BANK0_CTRL(sc), RP1GPIO_CTRL(pin));
	bus_write_4(RP1GPIO_BANK0_CTRL(sc), RP1GPIO_CTRL(pin),
	    rp1gpioCtrlForFunc(ctrl, funcsel));
	rp1gpioTouch(sc, &p);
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
	struct rp1gpioSoftc *sc;
	device_t dev;

	sx_slock(&rp1gpioFuncLock);
	sc = LIST_FIRST(&rp1gpioFuncList);
	dev = sc != NULL ? sc->dev : NULL;
	sx_sunlock(&rp1gpioFuncLock);
	return (dev);
}

int
rp1gpioPinFunc(device_t gpioDev, u_int pin, u_int funcsel)
{
	struct rp1gpioSoftc *sc;
	int error;

	sx_slock(&rp1gpioFuncLock);
	sc = rp1gpioFuncSoftc(gpioDev);
	error = sc != NULL ? rp1gpioFuncSet(sc, pin, funcsel) : ENXIO;
	sx_sunlock(&rp1gpioFuncLock);
	return (error);
}

int
rp1gpioPinGetFunc(device_t gpioDev, u_int pin, u_int *funcsel)
{
	struct rp1gpioSoftc *sc;
	int error;

	sx_slock(&rp1gpioFuncLock);
	sc = rp1gpioFuncSoftc(gpioDev);
	if (sc == NULL)
		error = ENXIO;
	else if (!rp1gpioPinIsHeader(pin))
		error = EINVAL;
	else {
		*funcsel = rp1gpioFuncGet(sc, pin);
		error = 0;
	}
	sx_sunlock(&rp1gpioFuncLock);
	return (error);
}

int
rp1gpioPinOut(device_t gpioDev, u_int pin, bool high)
{
	struct rp1gpioSoftc *sc;
	int error;

	sx_slock(&rp1gpioFuncLock);
	sc = rp1gpioFuncSoftc(gpioDev);
	if (sc == NULL)
		error = ENXIO;
	else {
		error = rp1gpioPinSet(gpioDev, pin, high ? GPIO_PIN_HIGH :
		    GPIO_PIN_LOW);
		if (error == 0)
			error = rp1gpioPinSetflags(gpioDev, pin,
			    GPIO_PIN_OUTPUT);
	}
	sx_sunlock(&rp1gpioFuncLock);
	return (error);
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
