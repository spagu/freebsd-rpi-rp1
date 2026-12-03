/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The kernel-independent part of rp1's clocks: what rate a generator's
 * registers give, which generator a contract clock id is, which may be
 * switched, and when an enable or disable has to touch the hardware.
 * Built into the module and into the host tests
 * (tests/test_rp1_clk_logic.c).  docs/clocks.md marks what is [M] and
 * what is [U].
 */

#ifndef _RP1_CLK_LOGIC_H_
#define	_RP1_CLK_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

/* No generator known for a clock id. */
#define	RP1_CLK_GEN_NONE	(-1)

/* Use count of one generator; rp1 stops it only if it started it. */
struct rp1ClkUse {
	uint32_t	refs;
	bool		ours;	/* off when first enabled, so rp1 started it */
};

/* True when CTRL has the enable bit set. */
bool		rp1ClkEnabled(uint32_t ctrl);

/* Rate of the generator's source in Hz; 0 when the source is unknown. */
uint64_t	rp1ClkParentHz(uint32_t ctrl);

/*
 * Rate in Hz of a generator: parent / (divInt + frac / 65536), the
 * fraction in DIV_FRAC [31:16].  0 when the parent or the divider is
 * unknown (divInt 0 is [U] and decoded as unknown).
 */
uint64_t	rp1ClkRateHz(uint32_t ctrl, uint32_t divInt, uint32_t divFrac);

/* The map from clock id to generator before any tunable. */
void		rp1ClkMapDefault(int map[]);

/* A tunable's generator if it is one, otherwise RP1_CLK_GEN_NONE. */
int		rp1ClkMapValue(int gen);

/*
 * The generator of a clock id: 0 and *gen set, EINVAL for an unknown id,
 * ENOENT when no generator is known for it.
 */
int		rp1ClkGenerator(const int map[], unsigned int clock, int *gen);

/*
 * 0 when a generator may be switched on or off, EPERM for the generator
 * clk_sys is mapped to and for clk_pwm1 unless pwm1 (hw.rp1.pwm1=1: the
 * PWM1 block and its clock are handed to rp1pwm instead of rp1fan).
 */
int		rp1ClkSwitchable(const int map[], int gen, bool pwm1);

/*
 * The DIV_INT and DIV_FRAC words that give hz from parentHz, the divider
 * rounded to the nearest 1/65536.  0, or EINVAL when hz is 0, above the
 * parent or so low that DIV_INT would pass RP1_CLK_DIV_INT_MAX.
 */
int		rp1ClkDivider(uint64_t parentHz, uint64_t hz, uint32_t *divInt,
		    uint32_t *divFrac);

/*
 * What rp1ClockStart() does with a generator that reads ctrl, divInt,
 * divFrac when it wants the words want*: 0 and *write false when it
 * already runs with them, 0 and *write true when it is stopped, EBUSY
 * when it runs with other words (someone else set it up).  CTRL bit 28,
 * which the chip sets on a running generator, is left out of the match.
 */
int		rp1ClkStartStep(const uint32_t cur[3], const uint32_t want[3],
		    bool *write);

/* One more user; true when the caller must set the enable bit. */
bool		rp1ClkEnableStep(struct rp1ClkUse *use, bool hwOn);

/*
 * One user less: EINVAL without a user, otherwise 0 and *clear true
 * when the caller must clear the enable bit.
 */
int		rp1ClkDisableStep(struct rp1ClkUse *use, bool *clear);

#endif /* _RP1_CLK_LOGIC_H_ */
