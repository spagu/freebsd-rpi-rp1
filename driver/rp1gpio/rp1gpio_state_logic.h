/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The parts of rp1gpio that put pins back and name the LEDs, without the
 * kernel: what one pin held at attach, the writes that restore it and the
 * LED slots (hw.rp1gpio.led.*).  Built into the module and into the host
 * tests (tests/test_rp1gpio_state_logic.c).
 */

#ifndef _RP1GPIO_STATE_LOGIC_H_
#define	_RP1GPIO_STATE_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

#include "rp1gpio_logic.h"

/*
 * What the registers of one pin held at attach, by pin number: CTRL, pad
 * and the pin's bit of RIO OE and RIO OUT.  Detach puts back the pins
 * that were changed.
 */
struct rp1gpioPinState {
	uint32_t	ctrl;
	uint32_t	pad;
	bool		oe;
	bool		out;
};

/*
 * The writes that put one pin back.  Late (the usual case): the RIO OE
 * and OUT bits through their SET/CLR aliases (offsets from the RIO base),
 * then the pad and then CTRL as full register values.  Early (ctrlFirst):
 * the pad and CTRL first, then RIO.  oeFirst tells which of OE and OUT
 * goes first.
 */
struct rp1gpioRestore {
	bool		ctrlFirst;
	bool		oeFirst;
	uint32_t	oeAlias;	/* RP1GPIO_ALIAS_SET or _CLR */
	uint32_t	outAlias;	/* RP1GPIO_ALIAS_SET or _CLR */
	uint32_t	pad;
	uint32_t	ctrl;
};

/*
 * Plan the restore of one pin from its saved state and the CTRL and pad
 * it holds now.  The order keeps the pin from driving any level the
 * firmware had not.  Normally RIO goes first: when the pin was not
 * driving (saved OE 0) the output stops first and OUT follows silently;
 * when it was driving, OUT goes first so the enable only ever drives the
 * saved level; then the pad, so the output is disabled again (OD) before
 * CTRL changes the function under it.  When the saved CTRL has an OE or
 * OUT override (the firmware forces the pin), the pad and CTRL go first
 * (ctrlFirst), so the override is back in force before RIO returns to
 * the saved OE and OUT.
 */
void		rp1gpioRestorePlan(const struct rp1gpioPinState *saved,
		    uint32_t ctrlNow, uint32_t padNow,
		    struct rp1gpioRestore *plan);

/*
 * The LEDs, a fixed table of slots, each a led(4) device.  Slot gpio is
 * the first one and stays as it was: hw.rp1gpio.led.pin, device
 * /dev/led/gpio<N>, active high, driven low at attach.  The named slots
 * pwr and act take hw.rp1gpio.led.<name>.pin and
 * hw.rp1gpio.led.<name>.invert (0 active high, the default; 1 active
 * low; any other value refuses that LED) and appear as /dev/led/<name>.
 * A pin tunable of -1 (the default) means no LED.
 */
#define	RP1GPIO_LED_NONE	(-1)
#define	RP1GPIO_LED_SLOT_GPIO	0
#define	RP1GPIO_LED_SLOTS	3

/* Name of slot (gpio, pwr, act); NULL past the table. */
const char	*rp1gpioLedSlotName(unsigned int slot);

/* Tunable name of slot: what is "pin" or "invert" (gpio has only pin). */
void		rp1gpioLedTunable(unsigned int slot, const char *what, char *buf,
		    size_t len);

/*
 * Check one slot's tunables: 0 with *pin and *inverted set when the pin
 * may be an LED.  ENOENT for none, EINVAL for a value that is no pin,
 * EPERM for the fan pin, EDOM for an invert other than 0 or 1, EBUSY for
 * a pin in the bitmask taken (bit n: pin n belongs to an earlier slot).
 */
int		rp1gpioLedConfig(long value, long invert, uint64_t taken,
		    uint32_t *pin, bool *inverted);

/* The led(4) name: gpio<N> for slot gpio, else the slot's name. */
void		rp1gpioLedName(unsigned int slot, uint32_t pin, char *name,
		    size_t len);

/*
 * Level (true: high) a pin starts on at attach.  The legacy slot starts
 * low.  A named LED keeps the saved OUT level when the saved OE is set;
 * otherwise it starts logically off: low, or high when inverted.  The
 * caller writes it to OUT before it enables the output.
 */
bool		rp1gpioLedInitial(bool legacy, bool savedOe, bool savedOut,
		    bool inverted);

/* The level of the pin for led(4) onoff: on is high XOR inverted. */
bool		rp1gpioLedLevel(int onoff, bool inverted);

#endif /* _RP1GPIO_STATE_LOGIC_H_ */
