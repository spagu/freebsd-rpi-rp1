/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The parts of rp1uart that need no kernel: which RP1 instances it
 * serves and which baud clock it hands to uart(4).  Built into the module
 * and into the host tests (tests/test_rp1uart_logic.c).
 */

#ifndef _RP1UART_LOGIC_H_
#define	_RP1UART_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

/*
 * Baud clock assumed when rp1 cannot say what clk_uart runs at: the
 * datasheet's "typically 48MHz" (RP1 datasheet, section 2.5.5).  [U] on
 * the board, see docs/uart.md.
 */
#define	RP1UART_RCLK_DEFAULT	48000000

/* True for an instance rp1 has a UART child for (RP1_UART_COUNT of them). */
bool	rp1uartUnitValid(uint32_t unit);

/*
 * The `rclk` argument of uart_bus_probe(): the rate rp1ClockRate() gave
 * (clkError 0, hz) when it is non-zero and fits an int, otherwise
 * RP1UART_RCLK_DEFAULT.  *fromClock tells which of the two it is.
 */
int	rp1uartRclk(int clkError, uint64_t hz, bool *fromClock);

#endif /* _RP1UART_LOGIC_H_ */
