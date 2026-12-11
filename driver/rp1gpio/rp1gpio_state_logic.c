/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Kernel-independent restore and LED parts of rp1gpio; see
 * rp1gpio_state_logic.h. */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#endif

#include "rp1_bus.h"
#include "rp1gpio_logic.h"
#include "rp1gpio_reg.h"
#include "rp1gpio_state_logic.h"

void
rp1gpioRestorePlan(const struct rp1gpioPinState *saved, uint32_t ctrlNow,
    uint32_t padNow, struct rp1gpioRestore *plan)
{

	plan->oeAlias = saved->oe ? RP1GPIO_ALIAS_SET : RP1GPIO_ALIAS_CLR;
	plan->outAlias = saved->out ? RP1GPIO_ALIAS_SET : RP1GPIO_ALIAS_CLR;
	plan->oeFirst = !saved->oe;
	plan->pad = rp1gpioPadRestore(padNow, saved->pad);
	plan->ctrl = rp1gpioCtrlRestore(ctrlNow, saved->ctrl);
	plan->ctrlFirst = (saved->ctrl & (RP1GPIO_CTRL_OEOVER |
	    RP1GPIO_CTRL_OUTOVER)) != 0;
}

static const char *const ledSlotNames[RP1GPIO_LED_SLOTS] = {
	"gpio", "pwr", "act"
};

const char *
rp1gpioLedSlotName(unsigned int slot)
{

	return (slot < RP1GPIO_LED_SLOTS ? ledSlotNames[slot] : NULL);
}

void
rp1gpioLedTunable(unsigned int slot, const char *what, char *buf, size_t len)
{

	if (slot == RP1GPIO_LED_SLOT_GPIO)
		snprintf(buf, len, "hw.rp1gpio.led.%s", what);
	else
		snprintf(buf, len, "hw.rp1gpio.led.%s.%s",
		    rp1gpioLedSlotName(slot), what);
}

int
rp1gpioLedConfig(long value, long invert, uint64_t taken, uint32_t *pin,
    bool *inverted)
{
	int error;

	if (value == RP1GPIO_LED_NONE)
		return (ENOENT);
	if (value < 0 || value >= RP1_GPIO_PINS)
		return (EINVAL);
	error = rp1gpioPinWritable((uint32_t)value);
	if (error != 0)
		return (error);
	if (invert != 0 && invert != 1)
		return (EDOM);
	if ((taken & ((uint64_t)1 << value)) != 0)
		return (EBUSY);
	*pin = (uint32_t)value;
	*inverted = invert == 1;
	return (0);
}

void
rp1gpioLedName(unsigned int slot, uint32_t pin, char *name, size_t len)
{

	if (slot == RP1GPIO_LED_SLOT_GPIO)
		snprintf(name, len, "gpio%u", (unsigned int)pin);
	else
		snprintf(name, len, "%s", rp1gpioLedSlotName(slot));
}

bool
rp1gpioLedInitial(bool legacy, bool savedOe, bool savedOut, bool inverted)
{

	if (legacy)
		return (false);
	return (savedOe ? savedOut : inverted);
}

bool
rp1gpioLedLevel(int onoff, bool inverted)
{

	return ((onoff != 0) != inverted);
}
