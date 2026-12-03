/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The table of rp1's children: driver class, instance, memory slots
 * with their rids, and RP1 vector, as driver/include/rp1_bus.h fixes
 * them.  rp1_child.c turns each entry into a device with a resource
 * list.  Kernel-independent; host tests in tests/test_rp1_child_logic.c.
 */

#ifndef _RP1_CHILD_LOGIC_H_
#define	_RP1_CHILD_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

#define	RP1_CHILD_RUNS		3

/*
 * `slots` consecutive 16 KiB slots from offset `off`, given memory rids
 * `rid`, `rid` + 1, ...
 */
struct rp1ChildRun {
	uint32_t	off;
	uint8_t		slots;
	uint8_t		rid;
};

/* Created only with the tunable hw.rp1.pwm1=1 (PWM1 is rp1fan's). */
#define	RP1_CHILDF_PWM1		0x01

struct rp1ChildDesc {
	const char	*name;		/* driver class, RP1_CHILD_* */
	uint32_t	unit;		/* RP1_IVAR_UNIT: instance of its kind */
	int		vector;		/* SYS_RES_IRQ rid 0 */
	uint32_t	flags;		/* RP1_CHILDF_* */
	uint32_t	runCount;
	struct rp1ChildRun run[RP1_CHILD_RUNS];
};

/* Number of entries in the table. */
unsigned int	rp1ChildDescCount(void);

/* Entry i, or NULL past the end. */
const struct rp1ChildDesc *rp1ChildDescGet(unsigned int i);

/* True when the entry is to be created; pwm1 is hw.rp1.pwm1. */
bool		rp1ChildWanted(const struct rp1ChildDesc *d, bool pwm1);

#endif /* _RP1_CHILD_LOGIC_H_ */
