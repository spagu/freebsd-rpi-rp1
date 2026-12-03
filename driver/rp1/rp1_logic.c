/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The kernel-independent parts of the rp1 bus.  See rp1_logic.h.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stdint.h>
#endif

#include "rp1_logic.h"
#include "rp1_reg.h"

bool
rp1ChipIdValid(uint32_t id)
{

	return (id == RP1_CHIP_ID);
}

bool
rp1BaseValid(uint64_t base)
{

	if (base == 0 || base % RP1_SLOT_SIZE != 0)
		return (false);
	return (base <= UINT64_MAX - RP1_WINDOW_SIZE);
}

bool
rp1RangeAllowed(uint32_t off, uint32_t size)
{
	uint32_t last;

	if (size == 0 || off >= RP1_WINDOW_SIZE ||
	    size > RP1_WINDOW_SIZE - off)
		return (false);
	last = off + size - 1;
	return (last < RP1_XHCI_START || off > RP1_XHCI_END);
}
