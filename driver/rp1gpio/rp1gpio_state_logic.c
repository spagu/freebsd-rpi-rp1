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

int
rp1gpioLedConfig(long value, uint32_t *pin)
{
	int error;

	if (value == RP1GPIO_LED_NONE)
		return (ENOENT);
	if (value < 0 || value >= RP1_GPIO_PINS)
		return (EINVAL);
	error = rp1gpioPinWritable((uint32_t)value);
	if (error != 0)
		return (error);
	*pin = (uint32_t)value;
	return (0);
}

void
rp1gpioLedName(uint32_t pin, char *name, size_t len)
{

	snprintf(name, len, "gpio%u", (unsigned int)pin);
}

