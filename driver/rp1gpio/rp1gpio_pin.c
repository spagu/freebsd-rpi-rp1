/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The gpio(4) methods of rp1gpio.  Pin numbers are RP1 GPIO numbers;
 * rp1gpio_logic.c decides which pins may change and what the registers
 * become.
 *
 * Locking: sc->mtx serialises read-modify-write of pin control and pad
 * registers.  RIO output and direction go through the chip's SET, CLR
 * and XOR aliases, which change single bits atomically and need no lock.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/gpio.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/bus.h>

#include "rp1_bus.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"
#include "rp1gpio_var.h"

/* The host-side copies of the flags must be the kernel's. */
CTASSERT(RP1GPIO_FLAG_INPUT == GPIO_PIN_INPUT);
CTASSERT(RP1GPIO_FLAG_OUTPUT == GPIO_PIN_OUTPUT);
CTASSERT(RP1GPIO_FLAG_PULLUP == GPIO_PIN_PULLUP);
CTASSERT(RP1GPIO_FLAG_PULLDOWN == GPIO_PIN_PULLDOWN);

device_t
rp1gpioGetBus(device_t dev)
{
	struct rp1gpioSoftc *sc = device_get_softc(dev);

	return (sc->busdev);
}

int
rp1gpioPinMax(device_t dev __unused, int *maxpin)
{

	*maxpin = RP1_GPIO_PINS - 1;
	return (0);
}

int
rp1gpioPinGetname(device_t dev __unused, uint32_t pin, char *name)
{

	if (pin >= RP1_GPIO_PINS)
		return (EINVAL);
	rp1gpioPinName(pin, name, GPIOMAXNAME);
	return (0);
}

int
rp1gpioPinGetcaps(device_t dev __unused, uint32_t pin, uint32_t *caps)
{

	if (pin >= RP1_GPIO_PINS)
		return (EINVAL);
	*caps = rp1gpioPinCaps(pin);
	return (0);
}

int
rp1gpioPinGetflags(device_t dev, uint32_t pin, uint32_t *flags)
{
	struct rp1gpioSoftc *sc = device_get_softc(dev);
	struct rp1gpioPin p;
	uint32_t ctrl, pad;
	bool oe;

	if (!rp1gpioPinFind(pin, &p))
		return (EINVAL);
	/* Under the lock, so a half-done setflags is never seen. */
	mtx_lock(&sc->mtx);
	ctrl = bus_read_4(RP1GPIO_CTRL_RES(sc, &p), RP1GPIO_CTRL(p.index));
	pad = bus_read_4(RP1GPIO_PADS_RES(sc, &p), RP1GPIO_PAD(p.index));
	oe = (bus_read_4(RP1GPIO_RIO_RES(sc, &p), RP1GPIO_RIO_OE) &
	    p.mask) != 0;
	mtx_unlock(&sc->mtx);
	*flags = rp1gpioFlagsDecode(ctrl, pad, oe);
	return (0);
}

int
rp1gpioPinSetflags(device_t dev, uint32_t pin, uint32_t flags)
{
	struct rp1gpioSoftc *sc = device_get_softc(dev);
	struct rp1gpioPin p;
	uint32_t ctrl, pad;
	int error;

	error = rp1gpioFlagsCheck(pin, flags);
	if (error != 0)
		return (error);
	rp1gpioPinFind(pin, &p);

	mtx_lock(&sc->mtx);
	/* Pad first, so the pin is readable before RIO takes it over. */
	pad = bus_read_4(RP1GPIO_PADS_RES(sc, &p), RP1GPIO_PAD(p.index));
	bus_write_4(RP1GPIO_PADS_RES(sc, &p), RP1GPIO_PAD(p.index),
	    rp1gpioPadForFlags(pad, flags));
	/* Detach puts this pin back as found (rp1gpio_state.c). */
	rp1gpioTouch(sc, &p);
	if ((flags & (GPIO_PIN_INPUT | GPIO_PIN_OUTPUT)) != 0) {
		bus_write_4(RP1GPIO_RIO_RES(sc, &p), RP1GPIO_RIO_OE +
		    ((flags & GPIO_PIN_OUTPUT) != 0 ? RP1GPIO_ALIAS_SET :
		    RP1GPIO_ALIAS_CLR), p.mask);
		ctrl = bus_read_4(RP1GPIO_CTRL_RES(sc, &p),
		    RP1GPIO_CTRL(p.index));
		bus_write_4(RP1GPIO_CTRL_RES(sc, &p), RP1GPIO_CTRL(p.index),
		    rp1gpioCtrlForGpio(ctrl));
	}
	mtx_unlock(&sc->mtx);
	return (0);
}

int
rp1gpioPinGet(device_t dev, uint32_t pin, uint32_t *value)
{
	struct rp1gpioSoftc *sc = device_get_softc(dev);
	struct rp1gpioPin p;

	if (!rp1gpioPinFind(pin, &p))
		return (EINVAL);
	*value = (bus_read_4(RP1GPIO_RIO_RES(sc, &p), RP1GPIO_RIO_IN) &
	    p.mask) != 0 ? GPIO_PIN_HIGH : GPIO_PIN_LOW;
	return (0);
}

/* Writes mask to the RIO OUT alias at aliasOff; any pin but the fan's. */
static int
rp1gpioOutWrite(device_t dev, uint32_t pin, bus_size_t aliasOff)
{
	struct rp1gpioSoftc *sc = device_get_softc(dev);
	struct rp1gpioPin p;
	int error;

	error = rp1gpioPinWritable(pin);
	if (error != 0)
		return (error);
	rp1gpioPinFind(pin, &p);
	/* OUT changes even on an input pin: put back at detach too. */
	rp1gpioTouch(sc, &p);
	bus_write_4(RP1GPIO_RIO_RES(sc, &p), RP1GPIO_RIO_OUT + aliasOff,
	    p.mask);
	return (0);
}

int
rp1gpioPinSet(device_t dev, uint32_t pin, uint32_t value)
{

	return (rp1gpioOutWrite(dev, pin, value != GPIO_PIN_LOW ?
	    RP1GPIO_ALIAS_SET : RP1GPIO_ALIAS_CLR));
}

int
rp1gpioPinToggle(device_t dev, uint32_t pin)
{

	return (rp1gpioOutWrite(dev, pin, RP1GPIO_ALIAS_XOR));
}
