/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Up to three LEDs, each on one pin, as led(4) devices for kernels where
 * gpioled(4) cannot attach (it needs a device tree node; rp1gpio sits
 * below ACPI).  Every slot is off unless its loader tunable names a
 * writable pin, GPIO 0-53 except the fan pin and a pin an earlier slot
 * has; a slot that is refused is reported and the others go on.  The
 * table and the rules are in rp1gpio_state_logic.[ch].
 *
 *   hw.rp1gpio.led.pin             /dev/led/gpio<N>, active high, driven
 *                                  low at attach (as before) [U]
 *   hw.rp1gpio.led.pwr.pin         /dev/led/pwr
 *   hw.rp1gpio.led.act.pin         /dev/led/act
 *   hw.rp1gpio.led.<name>.invert   0 active high (default), 1 active low
 *
 * All pin tunables default to -1, no LED.  A named LED does not change
 * the level of its pin at attach: a pin the firmware drove (saved OE 1)
 * keeps its saved OUT level, any other starts off (low, or high when
 * inverted) with OUT written before the output is enabled, so the pin
 * never glitches.
 *
 * Attach puts the pin on output through rp1gpioPinSetflags(), the path of
 * gpioctl(8), so the restore at detach covers it, and calls led_create().
 * led_destroy() runs at the start of detach, before the pins are put
 * back.  The callback writes the RIO OUT SET or CLR alias, which is
 * atomic and needs no lock (led(4) calls it from a callout and from
 * write(2)).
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
#define	RP1GPIO_LED_TUNABLE_LEN	48

static void
rp1gpioLedControl(void *priv, int onoff)
{
	struct rp1gpioLed *led = priv;

	bus_write_4(RP1GPIO_RIO_RES(led->sc, &led->pin), RP1GPIO_RIO_OUT +
	    (rp1gpioLedLevel(onoff, led->inverted) ? RP1GPIO_ALIAS_SET :
	    RP1GPIO_ALIAS_CLR), led->pin.mask);
}

/* Reads the tunables of one slot; true when the slot is to be created. */
static bool
rp1gpioLedFetch(struct rp1gpioSoftc *sc, unsigned int slot, uint64_t taken,
    uint32_t *pin, bool *inverted)
{
	char tunable[RP1GPIO_LED_TUNABLE_LEN];
	long value = RP1GPIO_LED_NONE, invert = 0;
	int error;

	rp1gpioLedTunable(slot, "pin", tunable, sizeof(tunable));
	TUNABLE_LONG_FETCH(tunable, &value);
	if (slot != RP1GPIO_LED_SLOT_GPIO) {
		rp1gpioLedTunable(slot, "invert", tunable, sizeof(tunable));
		TUNABLE_LONG_FETCH(tunable, &invert);
	}
	error = rp1gpioLedConfig(value, invert, taken, pin, inverted);
	if (error == 0 || error == ENOENT)
		return (error == 0);
	device_printf(sc->dev, "LED %s: pin %ld invert %ld refused: %s\n",
	    rp1gpioLedSlotName(slot), value, invert,
	    error == EPERM ? "the fan pin is not offered" :
	    error == EDOM ? "invert is 0 or 1" :
	    error == EBUSY ? "the pin belongs to an earlier LED" :
	    "no such pin");
	return (false);
}

/* Sets one LED up: the level, then the output, then the led(4) device. */
static void
rp1gpioLedCreate(struct rp1gpioSoftc *sc, unsigned int slot)
{
	char name[RP1GPIO_LED_NAME_LEN];
	struct rp1gpioLed *led = &sc->leds[slot];
	struct rp1gpioPin p;
	uint64_t taken = 0;
	uint32_t pin;
	bool inverted, level;
	unsigned int i;
	int error;

	/* Pins of the slots before this one that have an LED. */
	for (i = 0; i < slot; i++) {
		if (sc->leds[i].sc != NULL)
			taken |= (uint64_t)1 << sc->leds[i].pinNumber;
	}
	if (!rp1gpioLedFetch(sc, slot, taken, &pin, &inverted))
		return;
	rp1gpioPinFind(pin, &p);
	led->sc = sc;
	led->pinNumber = pin;
	led->pin = p;
	led->inverted = inverted;
	level = rp1gpioLedInitial(slot == RP1GPIO_LED_SLOT_GPIO,
	    sc->saved[pin].oe, sc->saved[pin].out, inverted);
	/*
	 * OUT first, then the output: a pin saved with OUT 1 and OE 0 must
	 * not drive high for a moment.  Set marks the pin, so the restore
	 * covers it even if Setflags fails.
	 */
	error = rp1gpioPinSet(sc->dev, pin, level ? GPIO_PIN_HIGH :
	    GPIO_PIN_LOW);
	if (error == 0)
		error = rp1gpioPinSetflags(sc->dev, pin, GPIO_PIN_OUTPUT);
	if (error != 0) {
		device_printf(sc->dev, "LED %s: pin %u not set up (%d)\n",
		    rp1gpioLedSlotName(slot), pin, error);
		return;
	}
	rp1gpioLedName(slot, pin, name, sizeof(name));
	led->cdev = led_create(rp1gpioLedControl, led, name);
	if (led->cdev == NULL)
		device_printf(sc->dev, "cannot create /dev/led/%s\n", name);
}

void
rp1gpioLedAttach(struct rp1gpioSoftc *sc)
{
	unsigned int slot;

	for (slot = 0; slot < RP1GPIO_LED_SLOTS; slot++)
		rp1gpioLedCreate(sc, slot);
}

/* Mirror of rp1gpioLedAttach(); the pins go with the restore. */
void
rp1gpioLedDetach(struct rp1gpioSoftc *sc)
{
	unsigned int slot;

	for (slot = 0; slot < RP1GPIO_LED_SLOTS; slot++) {
		if (sc->leds[slot].cdev != NULL) {
			led_destroy(sc->leds[slot].cdev);
			sc->leds[slot].cdev = NULL;
		}
		sc->leds[slot].sc = NULL;
	}
}
