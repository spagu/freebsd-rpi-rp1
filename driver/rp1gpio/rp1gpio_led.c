/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * An optional LED on one pin, as led(4) device /dev/led/gpio<N>, for
 * kernels where gpioled(4) cannot attach (it needs a device tree node;
 * rp1gpio sits below ACPI).  Off unless the loader tunable
 * hw.rp1gpio.led.pin names a writable pin, GPIO 0-53 except the fan
 * pin; the LED is taken to be active high [U].
 *
 * Attach puts the pin on output through rp1gpioPinSetflags(), the path of
 * gpioctl(8), so the restore at detach covers it, switches it off and
 * calls led_create().  led_destroy() runs at the start of detach, before
 * the pins are put back.  The callback writes the RIO OUT SET or CLR
 * alias, which is atomic and needs no lock (led(4) calls it from a
 * callout and from write(2)).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/gpio.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/bus.h>

#include <dev/led/led.h>

#include "rp1_bus.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"
#include "rp1gpio_state_logic.h"
#include "rp1gpio_var.h"

#define	RP1GPIO_LED_NAME_LEN	16

static void
rp1gpioLedControl(void *priv, int onoff)
{
	struct rp1gpioSoftc *sc = priv;

	bus_write_4(RP1GPIO_RIO_RES(sc, &sc->ledPin), RP1GPIO_RIO_OUT +
	    (onoff != 0 ? RP1GPIO_ALIAS_SET : RP1GPIO_ALIAS_CLR),
	    sc->ledPin.mask);
}

void
rp1gpioLedAttach(struct rp1gpioSoftc *sc)
{
	char name[RP1GPIO_LED_NAME_LEN];
	uint32_t pin;
	long value = RP1GPIO_LED_NONE;
	int error;

	TUNABLE_LONG_FETCH("hw.rp1gpio.led.pin", &value);
	error = rp1gpioLedConfig(value, &pin);
	if (error == ENOENT)
		return;
	if (error != 0) {
		device_printf(sc->dev, "hw.rp1gpio.led.pin=%ld: %s\n", value,
		    error == EPERM ? "the fan pin is not offered" :
		    "no such pin");
		return;
	}
	rp1gpioPinFind(pin, &sc->ledPin);
	/*
	 * OUT low first, then the output: a pin saved with OUT 1 and OE 0
	 * must not drive high for a moment.  Set marks the pin, so the
	 * restore covers it even if Setflags fails.
	 */
	error = rp1gpioPinSet(sc->dev, pin, GPIO_PIN_LOW);
	if (error == 0)
		error = rp1gpioPinSetflags(sc->dev, pin, GPIO_PIN_OUTPUT);
	if (error != 0) {
		device_printf(sc->dev, "LED pin %u not set up (%d)\n", pin,
		    error);
		return;
	}
	rp1gpioLedName(pin, name, sizeof(name));
	sc->ledCdev = led_create(rp1gpioLedControl, sc, name);
	if (sc->ledCdev == NULL)
		device_printf(sc->dev, "cannot create /dev/led/%s\n", name);
}

/* Mirror of rp1gpioLedAttach(); the pin itself goes with the restore. */
void
rp1gpioLedDetach(struct rp1gpioSoftc *sc)
{

	if (sc->ledCdev != NULL) {
		led_destroy(sc->ledCdev);
		sc->ledCdev = NULL;
	}
}
