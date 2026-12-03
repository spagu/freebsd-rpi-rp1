/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Kernel-independent parts of rp1gpio; see rp1gpio_logic.h. */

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
#include "rp1gpio_funcs.h"

/*
 * The fan pin is bank 2 entry 11 [M]; the pin numbering is [U].  If the
 * bank start moves, the fan protection must be looked at again.
 */
_Static_assert(RP1GPIO_FAN_PIN - RP1GPIO_BANK2_FIRST == 11,
    "RP1GPIO_FAN_PIN is not bank 2 entry 11");

bool
rp1gpioPinFind(uint32_t pin, struct rp1gpioPin *p)
{

	if (pin >= RP1_GPIO_PINS)
		return (false);
	if (pin >= RP1GPIO_BANK2_FIRST) {
		p->bank = 2;
		p->index = pin - RP1GPIO_BANK2_FIRST;
	} else if (pin >= RP1GPIO_BANK1_FIRST) {
		p->bank = 1;
		p->index = pin - RP1GPIO_BANK1_FIRST;
	} else {
		p->bank = 0;
		p->index = pin;
	}
	p->mask = 1u << p->index;
	return (true);
}

bool
rp1gpioPinIsHeader(uint32_t pin)
{

	return (pin < RP1GPIO_HEADER_PINS);
}

int
rp1gpioPinWritable(uint32_t pin)
{

	if (pin >= RP1_GPIO_PINS)
		return (EINVAL);
	return (pin == RP1GPIO_FAN_PIN ? EPERM : 0);
}

uint32_t
rp1gpioPinCaps(uint32_t pin)
{

	return (rp1gpioPinWritable(pin) == 0 ? RP1GPIO_CAPS : 0);
}

int
rp1gpioFlagsCheck(uint32_t pin, uint32_t flags)
{
	const uint32_t inOut = RP1GPIO_FLAG_INPUT | RP1GPIO_FLAG_OUTPUT;
	const uint32_t pulls = RP1GPIO_FLAG_PULLUP | RP1GPIO_FLAG_PULLDOWN;
	int error;

	error = rp1gpioPinWritable(pin);
	if (error != 0)
		return (error);
	/* Open drain, inversion, presets and interrupts are not offered. */
	if ((flags & ~RP1GPIO_CAPS) != 0)
		return (EINVAL);
	if ((flags & inOut) == inOut || (flags & pulls) == pulls)
		return (EINVAL);
	return (0);
}

uint32_t
rp1gpioCtrlForGpio(uint32_t ctrl)
{

	return (rp1gpioCtrlForFunc(ctrl, RP1GPIO_FUNC_SYS_RIO));
}

const char *
rp1gpioFuncName(uint32_t pin, uint32_t funcsel)
{

	if (!rp1gpioPinIsHeader(pin))
		return (NULL);
	if (funcsel == RP1GPIO_FUNC_NULL)
		return ("NULL");
	if (funcsel >= RP1GPIO_FUNC_COUNT)
		return (NULL);
	return (rp1gpioFuncTable[pin][funcsel]);
}

int
rp1gpioFuncCheck(uint32_t pin, uint32_t funcsel)
{

	if (pin >= RP1_GPIO_PINS)
		return (EINVAL);
	if (!rp1gpioPinIsHeader(pin))
		return (EPERM);
	if (funcsel == RP1GPIO_FUNC_PROC_RIO ||
	    funcsel >= RP1GPIO_FUNC_COUNT ||
	    rp1gpioFuncTable[pin][funcsel] == NULL)
		return (EINVAL);
	return (0);
}

uint32_t
rp1gpioFuncOf(uint32_t ctrl)
{

	return (ctrl & RP1GPIO_CTRL_FUNCSEL);
}

uint32_t
rp1gpioCtrlForFunc(uint32_t ctrl, uint32_t funcsel)
{

	/*
	 * Output and output-enable overrides back to "from the function",
	 * so the function (or RIO for SYS_RIO) decides; interrupt and
	 * input bits stay.
	 */
	ctrl &= ~(RP1GPIO_CTRL_FUNCSEL | RP1GPIO_CTRL_OUTOVER |
	    RP1GPIO_CTRL_OEOVER);
	return (ctrl | (funcsel & RP1GPIO_CTRL_FUNCSEL));
}

uint32_t
rp1gpioPadForFunc(uint32_t pad)
{

	return ((pad & ~RP1GPIO_PAD_OD) | RP1GPIO_PAD_IE);
}

uint32_t
rp1gpioCtrlRestore(uint32_t ctrl, uint32_t saved)
{
	const uint32_t bits = RP1GPIO_CTRL_FUNCSEL | RP1GPIO_CTRL_OUTOVER |
	    RP1GPIO_CTRL_OEOVER;

	return ((ctrl & ~bits) | (saved & bits));
}

uint32_t
rp1gpioPadRestore(uint32_t pad, uint32_t saved)
{
	const uint32_t bits = RP1GPIO_PAD_IE | RP1GPIO_PAD_OD |
	    RP1GPIO_PAD_PUE | RP1GPIO_PAD_PDE;

	return ((pad & ~bits) | (saved & bits));
}

uint32_t
rp1gpioCtrlRestoreIrq(uint32_t ctrl, uint32_t saved)
{

	return ((ctrl & ~(RP1GPIO_CTRL_IRQMASK | RP1GPIO_CTRL_IRQRESET)) |
	    (saved & RP1GPIO_CTRL_IRQMASK));
}

uint32_t
rp1gpioPadForFlags(uint32_t pad, uint32_t flags)
{

	pad &= ~(RP1GPIO_PAD_PUE | RP1GPIO_PAD_PDE);
	if ((flags & RP1GPIO_FLAG_PULLUP) != 0)
		pad |= RP1GPIO_PAD_PUE;
	if ((flags & RP1GPIO_FLAG_PULLDOWN) != 0)
		pad |= RP1GPIO_PAD_PDE;
	/* The pad resets with OD=1 and IE=0: neither driven nor read. */
	if ((flags & (RP1GPIO_FLAG_INPUT | RP1GPIO_FLAG_OUTPUT)) != 0)
		pad = (pad & ~RP1GPIO_PAD_OD) | RP1GPIO_PAD_IE;
	return (pad);
}

uint32_t
rp1gpioFlagsDecode(uint32_t ctrl, uint32_t pad, bool oe)
{
	uint32_t flags = 0;

	/* A pin given to another function has no GPIO direction. */
	if ((ctrl & RP1GPIO_CTRL_FUNCSEL) == RP1GPIO_FUNC_SYS_RIO) {
		/* OD wins over OE, so such a pin does not drive. */
		if (oe && (pad & RP1GPIO_PAD_OD) == 0)
			flags |= RP1GPIO_FLAG_OUTPUT;
		else
			flags |= RP1GPIO_FLAG_INPUT;
	}
	if ((pad & RP1GPIO_PAD_PUE) != 0)
		flags |= RP1GPIO_FLAG_PULLUP;
	if ((pad & RP1GPIO_PAD_PDE) != 0)
		flags |= RP1GPIO_FLAG_PULLDOWN;
	return (flags);
}

bool
rp1gpioEdgeValid(uint32_t pin, int mode)
{

	return (rp1gpioPinIsHeader(pin) && mode >= RP1GPIO_EDGE_NONE &&
	    mode <= RP1GPIO_EDGE_BOTH);
}

uint32_t
rp1gpioCtrlForEdge(uint32_t ctrl, int mode)
{

	/* Level and filtered sources off: only the plain edge latches. */
	ctrl &= ~(RP1GPIO_CTRL_IRQMASK | RP1GPIO_CTRL_IRQRESET);
	if (mode == RP1GPIO_EDGE_RISING || mode == RP1GPIO_EDGE_BOTH)
		ctrl |= RP1GPIO_CTRL_EDGE_HIGH;
	if (mode == RP1GPIO_EDGE_FALLING || mode == RP1GPIO_EDGE_BOTH)
		ctrl |= RP1GPIO_CTRL_EDGE_LOW;
	return (ctrl);
}

int
rp1gpioEdgeDecode(uint32_t ctrl)
{
	int mode = RP1GPIO_EDGE_NONE;

	if ((ctrl & RP1GPIO_CTRL_EDGE_HIGH) != 0)
		mode |= RP1GPIO_EDGE_RISING;
	if ((ctrl & RP1GPIO_CTRL_EDGE_LOW) != 0)
		mode |= RP1GPIO_EDGE_FALLING;
	return (mode);
}

uint32_t
rp1gpioIntPending(uint32_t ints, uint32_t enabled)
{

	return (ints & enabled & ((1u << RP1GPIO_HEADER_PINS) - 1));
}

void
rp1gpioPinName(uint32_t pin, char *name, size_t len)
{

	snprintf(name, len, "GPIO%u", (unsigned int)pin);
}
