/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The parts of the rp1 bus that need no kernel: whether a base address
 * and a chip identifier are acceptable and which ranges the module may
 * claim.  Built into the module and into the host tests
 * (tests/test_rp1_logic.c).
 */

#ifndef _RP1_LOGIC_H_
#define	_RP1_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

/* True for the identifier of the RP1 the board carries. */
bool	rp1ChipIdValid(uint32_t id);

/*
 * True for a base the firmware patched in: not 0, slot aligned, and
 * with the whole window below the top of the address space.
 */
bool	rp1BaseValid(uint64_t base);

/*
 * True when offsets `off` to `off + size - 1` lie inside the window and
 * miss the USB controllers.
 */
bool	rp1RangeAllowed(uint32_t off, uint32_t size);

#endif /* _RP1_LOGIC_H_ */
