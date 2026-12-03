/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The kernel-independent part of rp1's interrupt demultiplexer: which
 * vectors a child may use, where a vector's configuration word is,
 * what is pending, and the walk over a vector mask.  Built into the
 * module and into the host tests (tests/test_rp1_intr_logic.c).
 */

#ifndef _RP1_INTR_LOGIC_H_
#define	_RP1_INTR_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

/*
 * True for a vector a child may have: below RP1_INT_COUNT and not one
 * of the USB controllers' 30-39, which the firmware and xhci own.
 */
bool		rp1IntrVectorUsable(unsigned int v);

/* Bit of vector v in a 64-bit vector mask. */
uint64_t	rp1IntrBit(unsigned int v);

/* Offset of MSIX_CFG(v) in the PCIe configuration block. */
uint32_t	rp1IntrCfgOff(unsigned int v);

/* Bits written to set or clear a vector: ENABLE, and IACK_EN if asked. */
uint32_t	rp1IntrEnableBits(bool iack);

/*
 * Vectors to dispatch: INTSTATL and INTSTATH as one mask [U: bit n is
 * vector n], limited to the enabled ones.  With callAll every enabled
 * vector, whatever the status says.
 */
uint64_t	rp1IntrPending(uint32_t lo, uint32_t hi, uint64_t enabled,
		    bool callAll);

/* The lowest vector in mask above `after` (-1 to start), or -1. */
int		rp1IntrNext(uint64_t mask, int after);

#endif /* _RP1_INTR_LOGIC_H_ */
