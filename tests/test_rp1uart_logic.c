/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host test of driver/rp1uart/rp1uart_logic.c. */

#include <errno.h>

#include "check.h"
#include "rp1_bus.h"
#include "rp1uart_logic.h"

static void
testUnits(void)
{
	uint32_t u;

	for (u = 0; u < RP1_UART_COUNT; u++)
		CHECK(rp1uartUnitValid(u));
	CHECK(!rp1uartUnitValid(RP1_UART_COUNT));
	CHECK(!rp1uartUnitValid(UINT32_MAX));	/* rp1GetUnit() failure */
}

static void
testRclk(void)
{
	bool fromClock;

	/* A rate rp1 decoded is used as it is. */
	CHECK(rp1uartRclk(0, 48000000, &fromClock) == 48000000);
	CHECK(fromClock);
	CHECK(rp1uartRclk(0, 100000000, &fromClock) == 100000000);
	CHECK(fromClock);
	CHECK(rp1uartRclk(0, 0x1fffffff, &fromClock) == 0x1fffffff);
	CHECK(fromClock);

	/* No generator, undecodable rate, rate zero or too large: 48 MHz. */
	CHECK(rp1uartRclk(ENOENT, 0, &fromClock) == RP1UART_RCLK_DEFAULT);
	CHECK(!fromClock);
	CHECK(rp1uartRclk(ENXIO, 123, &fromClock) == RP1UART_RCLK_DEFAULT);
	CHECK(!fromClock);
	CHECK(rp1uartRclk(EINVAL, 0, &fromClock) == RP1UART_RCLK_DEFAULT);
	CHECK(!fromClock);
	CHECK(rp1uartRclk(0, 0, &fromClock) == RP1UART_RCLK_DEFAULT);
	CHECK(!fromClock);
	CHECK(rp1uartRclk(0, 0x20000000ull, &fromClock) ==
	    RP1UART_RCLK_DEFAULT);	/* rclk * 4 would overflow an int */
	CHECK(!fromClock);
	CHECK(rp1uartRclk(0, 0x80000000ull, &fromClock) ==
	    RP1UART_RCLK_DEFAULT);
	CHECK(!fromClock);
	CHECK(RP1UART_RCLK_DEFAULT == 48000000);
}

int
main(void)
{

	testUnits();
	testRclk();
	return (CHECK_DONE("rp1uart_logic"));
}
