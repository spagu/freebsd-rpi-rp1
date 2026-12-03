/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Kernel-independent parts of rp1uart; see rp1uart_logic.h. */

#include "rp1_bus.h"
#include "rp1uart_logic.h"

/*
 * The largest rclk uart(4) can use: the PL011 class computes
 * rclk * 4 / baud in an int (uart_dev_pl011.c), so a larger rclk
 * would overflow and give a wrong divisor.
 */
#define	RP1UART_RCLK_MAX	(0x7fffffff / 4)

bool
rp1uartUnitValid(uint32_t unit)
{

	return (unit < RP1_UART_COUNT);
}

int
rp1uartRclk(int clkError, uint64_t hz, bool *fromClock)
{

	if (clkError == 0 && hz != 0 && hz <= RP1UART_RCLK_MAX) {
		*fromClock = true;
		return ((int)hz);
	}
	*fromClock = false;
	return (RP1UART_RCLK_DEFAULT);
}
