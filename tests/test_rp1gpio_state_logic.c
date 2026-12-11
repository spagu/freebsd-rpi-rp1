/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rp1gpio/rp1gpio_state_logic.c. */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "rp1_bus.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"
#include "rp1gpio_state_logic.h"

/* Pad register after reset per the datasheet: OD=1, DRIVE=4 mA, SCHMITT. */
#define	PAD_RESET	(RP1GPIO_PAD_OD | 0x10u | RP1GPIO_PAD_SCHMITT)

static void
testRestorePlan(void)
{
	struct rp1gpioPinState saved;
	struct rp1gpioRestore r;
	uint32_t ctrlNow = rp1gpioCtrlForGpio(0x1f) | RP1GPIO_CTRL_EDGE_LOW;
	uint32_t padNow = RP1GPIO_PAD_IE | RP1GPIO_PAD_PUE | 0x10u;

	/* Firmware drove the pin high (OE 1, OUT 1): OUT first, OE set. */
	saved.ctrl = RP1GPIO_FUNC_SYS_RIO;
	saved.pad = 0x5au;
	saved.oe = true;
	saved.out = true;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(!r.oeFirst);
	CHECK(r.oeAlias == RP1GPIO_ALIAS_SET);
	CHECK(r.outAlias == RP1GPIO_ALIAS_SET);
	CHECK(r.ctrl == (RP1GPIO_FUNC_SYS_RIO | RP1GPIO_CTRL_EDGE_LOW));
	CHECK(r.pad == rp1gpioPadRestore(padNow, 0x5au));

	/* Driven low: OUT is cleared before OE is set. */
	saved.out = false;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(!r.oeFirst && r.outAlias == RP1GPIO_ALIAS_CLR &&
	    r.oeAlias == RP1GPIO_ALIAS_SET);

	/* Not driving: stop first, then OUT as found (high or low). */
	saved.oe = false;
	saved.ctrl = 0x1f;
	saved.pad = PAD_RESET;
	saved.out = true;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(r.oeFirst);
	CHECK(r.oeAlias == RP1GPIO_ALIAS_CLR);
	CHECK(r.outAlias == RP1GPIO_ALIAS_SET);
	CHECK(r.ctrl == (RP1GPIO_FUNC_NULL | RP1GPIO_CTRL_EDGE_LOW));
	/* The pad disables the output again (OD) and drops the pull. */
	CHECK((r.pad & RP1GPIO_PAD_OD) != 0 && (r.pad & RP1GPIO_PAD_PUE) == 0);
	saved.out = false;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(r.oeFirst && r.outAlias == RP1GPIO_ALIAS_CLR);
	CHECK(!r.ctrlFirst);
}

/* An override in the saved CTRL: pad and CTRL go before RIO. */
static void
testRestoreOverride(void)
{
	struct rp1gpioPinState saved;
	struct rp1gpioRestore r;
	uint32_t ctrlNow = rp1gpioCtrlForGpio(0x1f);
	uint32_t padNow = RP1GPIO_PAD_IE | 0x10u;

	saved.pad = PAD_RESET;
	saved.oe = false;
	saved.out = true;

	saved.ctrl = 0x1f | RP1GPIO_CTRL_OEOVER;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(r.ctrlFirst);
	CHECK(r.ctrl == saved.ctrl);
	CHECK((r.pad & RP1GPIO_PAD_OD) != 0);

	saved.ctrl = 0x1f | RP1GPIO_CTRL_OUTOVER;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(r.ctrlFirst && r.ctrl == saved.ctrl);

	/* A single bit of either field counts. */
	saved.ctrl = 0x1f | 0x00004000u;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(r.ctrlFirst);
	saved.ctrl = 0x1f | 0x00001000u;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(r.ctrlFirst);

	/* The override does not change which of OE and OUT goes first. */
	CHECK(r.oeFirst && r.outAlias == RP1GPIO_ALIAS_SET &&
	    r.oeAlias == RP1GPIO_ALIAS_CLR);
	saved.oe = true;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(r.ctrlFirst && !r.oeFirst);

	/* No override, no early write. */
	saved.ctrl = 0x1f | RP1GPIO_CTRL_EDGE_LOW;
	rp1gpioRestorePlan(&saved, ctrlNow, padNow, &r);
	CHECK(!r.ctrlFirst);
}

static void
testLed(void)
{
	char name[16];
	char small[4];
	uint32_t pin = 99;
	bool inv = true;

	CHECK(rp1gpioLedConfig(RP1GPIO_LED_NONE, 0, 0, &pin, &inv) == ENOENT);
	CHECK(rp1gpioLedConfig(RP1GPIO_LED_NONE, 7, 0, &pin, &inv) == ENOENT);
	CHECK(pin == 99 && inv);
	CHECK(rp1gpioLedConfig(0, 0, 0, &pin, &inv) == 0 && pin == 0 && !inv);
	CHECK(rp1gpioLedConfig(27, 1, 0, &pin, &inv) == 0 && pin == 27 && inv);
	CHECK(rp1gpioLedConfig(44, 0, 0, &pin, &inv) == 0 && pin == 44 && !inv);
	CHECK(rp1gpioLedConfig(53, 0, 0, &pin, &inv) == 0 && pin == 53);
	pin = 99;
	CHECK(rp1gpioLedConfig(RP1GPIO_FAN_PIN, 0, 0, &pin, &inv) == EPERM);
	CHECK(rp1gpioLedConfig(54, 0, 0, &pin, &inv) == EINVAL);
	CHECK(rp1gpioLedConfig(-2, 0, 0, &pin, &inv) == EINVAL);
	CHECK(rp1gpioLedConfig(-1000, 0, 0, &pin, &inv) == EINVAL);
	CHECK(rp1gpioLedConfig(0x100000000L, 0, 0, &pin, &inv) == EINVAL);
	/* Only 0 and 1 are an invert. */
	CHECK(rp1gpioLedConfig(5, 2, 0, &pin, &inv) == EDOM);
	CHECK(rp1gpioLedConfig(5, -1, 0, &pin, &inv) == EDOM);
	/* A pin of an earlier slot is taken; others are not. */
	CHECK(rp1gpioLedConfig(5, 0, (uint64_t)1 << 5, &pin, &inv) == EBUSY);
	CHECK(rp1gpioLedConfig(53, 0, (uint64_t)1 << 53, &pin, &inv) == EBUSY);
	CHECK(rp1gpioLedConfig(6, 0, (uint64_t)1 << 5, &pin, &inv) == 0 &&
	    pin == 6);
	pin = 99;
	CHECK(rp1gpioLedConfig(RP1GPIO_FAN_PIN, 3, 0, &pin, &inv) == EPERM);
	CHECK(pin == 99);

	rp1gpioLedName(RP1GPIO_LED_SLOT_GPIO, 44, name, sizeof(name));
	CHECK(strcmp(name, "gpio44") == 0);
	rp1gpioLedName(RP1GPIO_LED_SLOT_GPIO, 3, name, sizeof(name));
	CHECK(strcmp(name, "gpio3") == 0);
	rp1gpioLedName(RP1GPIO_LED_SLOT_GPIO, 17, small, sizeof(small));
	CHECK(strcmp(small, "gpi") == 0);
	rp1gpioLedName(1, 17, name, sizeof(name));
	CHECK(strcmp(name, "pwr") == 0);
	rp1gpioLedName(2, 3, name, sizeof(name));
	CHECK(strcmp(name, "act") == 0);
}

static void
testLedSlots(void)
{
	char buf[48];
	char small[8];
	unsigned int i;

	CHECK(RP1GPIO_LED_SLOTS == 3);
	CHECK(strcmp(rp1gpioLedSlotName(0), "gpio") == 0);
	CHECK(strcmp(rp1gpioLedSlotName(1), "pwr") == 0);
	CHECK(strcmp(rp1gpioLedSlotName(2), "act") == 0);
	CHECK(rp1gpioLedSlotName(RP1GPIO_LED_SLOTS) == NULL);

	rp1gpioLedTunable(0, "pin", buf, sizeof(buf));
	CHECK(strcmp(buf, "hw.rp1gpio.led.pin") == 0);
	rp1gpioLedTunable(1, "pin", buf, sizeof(buf));
	CHECK(strcmp(buf, "hw.rp1gpio.led.pwr.pin") == 0);
	rp1gpioLedTunable(2, "invert", buf, sizeof(buf));
	CHECK(strcmp(buf, "hw.rp1gpio.led.act.invert") == 0);
	rp1gpioLedTunable(2, "pin", small, sizeof(small));
	CHECK(strcmp(small, "hw.rp1g") == 0);
	/* Every slot name is unique, so no two LEDs share a device. */
	for (i = 1; i < RP1GPIO_LED_SLOTS; i++)
		CHECK(strcmp(rp1gpioLedSlotName(i),
		    rp1gpioLedSlotName(i - 1)) != 0);
}

static void
testLedLevels(void)
{

	/* The legacy slot starts low whatever the pin held. */
	CHECK(!rp1gpioLedInitial(true, true, true, false));
	CHECK(!rp1gpioLedInitial(true, false, true, false));
	/* A driven pin keeps its saved OUT, inverted or not. */
	CHECK(rp1gpioLedInitial(false, true, true, false));
	CHECK(!rp1gpioLedInitial(false, true, false, false));
	CHECK(rp1gpioLedInitial(false, true, true, true));
	CHECK(!rp1gpioLedInitial(false, true, false, true));
	/* Otherwise logically off: low, or high when inverted. */
	CHECK(!rp1gpioLedInitial(false, false, false, false));
	CHECK(!rp1gpioLedInitial(false, false, true, false));
	CHECK(rp1gpioLedInitial(false, false, false, true));
	CHECK(rp1gpioLedInitial(false, false, true, true));

	CHECK(rp1gpioLedLevel(1, false));
	CHECK(!rp1gpioLedLevel(0, false));
	CHECK(!rp1gpioLedLevel(1, true));
	CHECK(rp1gpioLedLevel(0, true));
	CHECK(rp1gpioLedLevel(255, false));
	CHECK(!rp1gpioLedLevel(-1, true));
}

int
main(void)
{

	testRestorePlan();
	testRestoreOverride();
	testLed();
	testLedSlots();
	testLedLevels();
	return (CHECK_DONE("test_rp1gpio_state_logic"));
}
