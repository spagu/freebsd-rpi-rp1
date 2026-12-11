/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The kernel-independent part of rp1pwm: nanoseconds to clk_pwm ticks
 * and back, the register words a channel gets, and which channels a
 * detach stops.  Built into the module and into the host tests
 * (tests/test_rp1pwm_logic.c).  docs/pwm.md.
 */

#ifndef _RP1PWM_LOGIC_H_
#define	_RP1PWM_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

/* PWM_POLARITY_INVERTED of <dev/pwm/pwmc.h>; rp1pwm_chan.c checks. */
#define	RP1PWM_FLAG_INVERTED	0x1u

/*
 * clk_pwm1 as rp1pwm starts it: 50 MHz / 8.138, the rate rp1fan has
 * always set [M], so that a fan already running is not disturbed.
 */
#define	RP1PWM_PWM1_HZ		6144000u

/*
 * clk_pwm0 as rp1pwm starts it: the 50 MHz crystal (RP1 datasheet 2.5)
 * with divider 1, the source and divider clk_uart runs with [M].
 */
#define	RP1PWM_PWM0_HZ		50000000u

/*
 * Rate assumed when rp1 cannot give one (hw.rp1.clock.pwm0=-1 takes the
 * generator away): the rate rp1pwm would start it at.  That clk_pwm0
 * runs at it then is [U].
 */
#define	RP1PWM_FALLBACK_HZ	RP1PWM_PWM0_HZ

#define	RP1PWM_NS_PER_SEC	1000000000u

/* True for a channel number the block has. */
bool		rp1pwmChanValid(unsigned int chan);

/*
 * ns at hz, rounded to the nearest tick; 0, EINVAL (hz 0 or over
 * UINT32_MAX, where the product could overflow) or ERANGE.
 */
int		rp1pwmNsToTicks(uint64_t hz, uint32_t ns, uint32_t *ticks);

/* ticks at hz in ns, rounded, at most UINT32_MAX; 0 when hz is 0. */
uint32_t	rp1pwmTicksToNs(uint64_t hz, uint64_t ticks);

/*
 * In trailing-edge mode the counter runs 0..RANGE, so one period is
 * RANGE + 1 ticks [M], and the output is high while the count is below
 * DUTY: DUTY 0 is always low, DUTY RANGE + 1 always high [M].
 */

/*
 * RANGE and DUTY for a period and duty in ns: RANGE is the period in
 * ticks less one, DUTY the duty in ticks (at most RANGE + 1, which is
 * 100 %).  0, or EINVAL when the duty is longer than the period or the
 * period is under 2 ticks, ERANGE when it does not fit the 32-bit
 * counter.
 */
int		rp1pwmConfigTicks(uint64_t hz, uint32_t periodNs,
		    uint32_t dutyNs, uint32_t *range, uint32_t *duty);

/* The period in ns that RANGE gives at hz: RANGE + 1 ticks. */
uint32_t	rp1pwmRangeToNs(uint64_t hz, uint32_t range);

/*
 * CHANx_CTRL for a plain PWM output: trailing-edge mode, own RANGE and
 * DUTY (no bind, no FIFO, no sigma-delta), FIFO_POP at its reset value,
 * INVERT as asked; bits 31:9 as in old.
 */
uint32_t	rp1pwmCtrlValue(uint32_t old, bool inverted);

/* GLOBAL_CTRL with channel chan on or off and SET_UPDATE set. */
uint32_t	rp1pwmGlobalValue(uint32_t old, unsigned int chan, bool enable);

/*
 * Channels a detach stops: those this driver turned on (ours), but on
 * PWM1 never channel 3, the fan.
 */
uint32_t	rp1pwmDetachMask(unsigned int instance, uint32_t ours);

/*
 * The rate to work with: hz when rp1 gave it (error 0), otherwise the
 * fallback of the instance (PWM1: the rate rp1pwm starts it at, PWM0:
 * the crystal); *known says which.
 */
uint64_t	rp1pwmRate(unsigned int instance, int error, uint64_t hz,
		    bool *known);

#endif /* _RP1PWM_LOGIC_H_ */
