/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The parts of rp1gpio that put pins back and name the LED, without the
 * kernel: what one pin held at attach, the writes that restore it and the
 * hw.rp1gpio.led.pin tunable.  Built into the module and into the host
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
 * The LED of hw.rp1gpio.led.pin: -1 is none.  rp1gpioLedConfig() reads
 * the tunable's value: 0 with *pin set when it names a writable pin,
 * ENOENT for none, EINVAL for a value that is no pin, EPERM for the
 * fan pin.  The led(4) device is /dev/led/<rp1gpioLedName()>.
 */
#define	RP1GPIO_LED_NONE	(-1)
int		rp1gpioLedConfig(long value, uint32_t *pin);
void		rp1gpioLedName(uint32_t pin, char *name, size_t len);

#endif /* _RP1GPIO_STATE_LOGIC_H_ */
