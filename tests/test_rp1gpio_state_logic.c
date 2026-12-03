/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rp1gpio/rp1gpio_state_logic.c. */

#include <errno.h>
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

	CHECK(rp1gpioLedConfig(RP1GPIO_LED_NONE, &pin) == ENOENT);
	CHECK(pin == 99);
	CHECK(rp1gpioLedConfig(0, &pin) == 0 && pin == 0);
	CHECK(rp1gpioLedConfig(27, &pin) == 0 && pin == 27);
	CHECK(rp1gpioLedConfig(44, &pin) == 0 && pin == 44);
	CHECK(rp1gpioLedConfig(53, &pin) == 0 && pin == 53);
	pin = 99;
	CHECK(rp1gpioLedConfig(RP1GPIO_FAN_PIN, &pin) == EPERM);
	CHECK(rp1gpioLedConfig(54, &pin) == EINVAL);
	CHECK(rp1gpioLedConfig(-2, &pin) == EINVAL);
	CHECK(rp1gpioLedConfig(-1000, &pin) == EINVAL);
	CHECK(rp1gpioLedConfig(0x100000000L, &pin) == EINVAL);
	CHECK(pin == 99);

	rp1gpioLedName(44, name, sizeof(name));
	CHECK(strcmp(name, "gpio44") == 0);
	rp1gpioLedName(3, name, sizeof(name));
	CHECK(strcmp(name, "gpio3") == 0);
	rp1gpioLedName(17, small, sizeof(small));
	CHECK(strcmp(small, "gpi") == 0);
}

int
main(void)
{

	testRestorePlan();
	testRestoreOverride();
	testLed();
	return (CHECK_DONE("test_rp1gpio_state_logic"));
}
