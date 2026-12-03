/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Kernel-independent parts of rp1's interrupts; see rp1_intr_logic.h. */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#endif

#include "rp1_bus.h"
#include "rp1_intr_logic.h"
#include "rp1_reg.h"

bool
rp1IntrVectorUsable(unsigned int v)
{

	if (v >= RP1_INT_COUNT)
		return (false);
	return (v < RP1_INT_USBHOST0 || v > RP1_INT_USBHOST1_3);
}

uint64_t
rp1IntrBit(unsigned int v)
{

	return (v < 64 ? (uint64_t)1 << v : 0);
}

uint32_t
rp1IntrCfgOff(unsigned int v)
{

	return (RP1_MSIX_CFG(v));
}

uint32_t
rp1IntrEnableBits(bool iack)
{

	return (RP1_MSIX_CFG_ENABLE | (iack ? RP1_MSIX_CFG_IACK_EN : 0));
}

uint64_t
rp1IntrPending(uint32_t lo, uint32_t hi, uint64_t enabled, bool callAll)
{

	if (callAll)
		return (enabled);
	return ((((uint64_t)hi << 32) | lo) & enabled);
}

int
rp1IntrNext(uint64_t mask, int after)
{
	int v;

	for (v = after + 1; v < 64; v++) {
		if ((mask & ((uint64_t)1 << v)) != 0)
			return (v);
	}
	return (-1);
}
