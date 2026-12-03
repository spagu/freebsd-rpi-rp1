/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rp1gpio: the GPIO pins of the RP1 chip as a gpio(4) controller, child
 * of the rp1 bus.  Pin numbers are RP1 GPIO numbers 0-53; every pin but
 * the fan pin (GPIO45) can be changed, and every pin changed is put back
 * as found at detach.  Only bank 0 (GPIO 0-27, the 40-pin header) has
 * alternate functions and counts edges.
 *
 * This file holds newbus and the module; the gpio methods are in
 * rp1gpio_pin.c, edge counting in rp1gpio_intr.c, alternate functions
 * (pin muxing) in rp1gpio_func.c, saving and restoring pins in
 * rp1gpio_state.c, the optional LED in rp1gpio_led.c, the register
 * arithmetic in rp1gpio_logic.c.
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

#include <dev/gpio/gpiobusvar.h>

#include "rp1_bus.h"
#include "rp1gpio_reg.h"
#include "rp1gpio_var.h"

#include "gpio_if.h"

/* rid order and count are the contract in rp1_bus.h. */
static struct resource_spec rp1gpioSpec[] = {
	{ SYS_RES_MEMORY, RP1_GPIO_RID_CTRL + 0, RF_ACTIVE },
	{ SYS_RES_MEMORY, RP1_GPIO_RID_CTRL + 1, RF_ACTIVE },
	{ SYS_RES_MEMORY, RP1_GPIO_RID_CTRL + 2, RF_ACTIVE },
	{ SYS_RES_MEMORY, RP1_GPIO_RID_RIO + 0, RF_ACTIVE },
	{ SYS_RES_MEMORY, RP1_GPIO_RID_RIO + 1, RF_ACTIVE },
	{ SYS_RES_MEMORY, RP1_GPIO_RID_RIO + 2, RF_ACTIVE },
	{ SYS_RES_MEMORY, RP1_GPIO_RID_PADS + 0, RF_ACTIVE },
	{ SYS_RES_MEMORY, RP1_GPIO_RID_PADS + 1, RF_ACTIVE },
	{ SYS_RES_MEMORY, RP1_GPIO_RID_PADS + 2, RF_ACTIVE },
	{ -1, 0, 0 }
};
CTASSERT(nitems(rp1gpioSpec) == RP1_GPIO_RID_COUNT + 1);

static int	rp1gpioDetach(device_t dev);

static int
rp1gpioProbe(device_t dev)
{

	/* The rp1 bus creates exactly one child of class "gpio". */
	device_set_desc(dev, "RP1 GPIO");
	return (BUS_PROBE_DEFAULT);
}

static int
rp1gpioAttach(device_t dev)
{
	struct rp1gpioSoftc *sc = device_get_softc(dev);
	int error, i;

	sc->dev = dev;
	mtx_init(&sc->mtx, device_get_nameunit(dev), "rp1gpio", MTX_DEF);

	error = bus_alloc_resources(dev, rp1gpioSpec, sc->res);
	if (error != 0) {
		device_printf(dev, "cannot allocate registers: %d\n", error);
		goto fail;
	}
	/* Each slot must reach the CLR alias, the last one we write. */
	for (i = 0; i < RP1_GPIO_RID_COUNT; i++) {
		if (rman_get_size(sc->res[i]) < RP1GPIO_SLOT_SIZE) {
			device_printf(dev, "register slot %d too small\n", i);
			error = ENXIO;
			goto fail;
		}
	}

	rp1gpioStateSave(sc);
	rp1gpioIntrAttach(sc);

	sc->busdev = gpiobus_add_bus(dev);
	if (sc->busdev == NULL) {
		device_printf(dev, "cannot add gpiobus\n");
		error = ENXIO;
		goto fail;
	}
	bus_attach_children(dev);
	rp1gpioLedAttach(sc);
	rp1gpioFuncAttach(sc);
	return (0);

fail:
	rp1gpioDetach(dev);
	return (error);
}

/* Undoes rp1gpioAttach in reverse; safe after a partial attach. */
static int
rp1gpioDetach(device_t dev)
{
	struct rp1gpioSoftc *sc = device_get_softc(dev);
	int error;

	if (sc->busdev != NULL) {
		/* Fails while a consumer (gpioc, gpioled) holds on. */
		error = gpiobus_detach_bus(dev);
		if (error != 0)
			return (error);
		sc->busdev = NULL;
	}
	/* Other modules first: no call of theirs is left past this. */
	rp1gpioFuncDetach(sc);
	/* The LED goes before the pins are put back. */
	rp1gpioLedDetach(sc);
	if (mtx_initialized(&sc->mtx)) {
		rp1gpioIntrDetach(sc);
		rp1gpioStateRestore(sc);
	}
	bus_release_resources(dev, rp1gpioSpec, sc->res);
	if (mtx_initialized(&sc->mtx))
		mtx_destroy(&sc->mtx);
	return (0);
}

static device_method_t rp1gpioMethods[] = {
	DEVMETHOD(device_probe,		rp1gpioProbe),
	DEVMETHOD(device_attach,	rp1gpioAttach),
	DEVMETHOD(device_detach,	rp1gpioDetach),

	DEVMETHOD(gpio_get_bus,		rp1gpioGetBus),
	DEVMETHOD(gpio_pin_max,		rp1gpioPinMax),
	DEVMETHOD(gpio_pin_getname,	rp1gpioPinGetname),
	DEVMETHOD(gpio_pin_getcaps,	rp1gpioPinGetcaps),
	DEVMETHOD(gpio_pin_getflags,	rp1gpioPinGetflags),
	DEVMETHOD(gpio_pin_setflags,	rp1gpioPinSetflags),
	DEVMETHOD(gpio_pin_get,		rp1gpioPinGet),
	DEVMETHOD(gpio_pin_set,		rp1gpioPinSet),
	DEVMETHOD(gpio_pin_toggle,	rp1gpioPinToggle),

	DEVMETHOD_END
};

/* Class "gpio": the class gpiobus attaches to (gpiobus.c). */
DEFINE_CLASS_0(gpio, rp1gpioDriver, rp1gpioMethods,
    sizeof(struct rp1gpioSoftc));

DRIVER_MODULE(rp1gpio, rp1, rp1gpioDriver, NULL, NULL);
MODULE_DEPEND(rp1gpio, rp1, RP1_BUS_VERSION, RP1_BUS_VERSION,
    RP1_BUS_VERSION);
MODULE_DEPEND(rp1gpio, gpiobus, 1, 1, 1);
MODULE_VERSION(rp1gpio, 1);
