/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Kernel-independent parts of rp1pwm; see rp1pwm_logic.h. */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#else
#include <errno.h>
#endif

#include "rp1pwm.h"
#include "rp1pwm_logic.h"
#include "rp1pwm_reg.h"

bool
rp1pwmChanValid(unsigned int chan)
{

	return (chan < RP1PWM_CHANNELS);
}

int
rp1pwmNsToTicks(uint64_t hz, uint32_t ns, uint32_t *ticks)
{
	uint64_t t;

	/* ns and hz below 2^32: the product fits in 64 bits. */
	if (hz == 0 || hz > UINT32_MAX)
		return (EINVAL);
	t = ((uint64_t)ns * hz + RP1PWM_NS_PER_SEC / 2) / RP1PWM_NS_PER_SEC;
	if (t > UINT32_MAX)
		return (ERANGE);
	*ticks = (uint32_t)t;
	return (0);
}

uint32_t
rp1pwmTicksToNs(uint64_t hz, uint64_t ticks)
{
	uint64_t ns;

	/* Callers give ticks of at most 2^32: the product fits. */
	if (hz == 0)
		return (0);
	ns = (ticks * RP1PWM_NS_PER_SEC + hz / 2) / hz;
	return (ns > UINT32_MAX ? UINT32_MAX : (uint32_t)ns);
}

int
rp1pwmConfigTicks(uint64_t hz, uint32_t periodNs, uint32_t dutyNs,
    uint32_t *range, uint32_t *duty)
{
	uint32_t r, d;
	int error;

	if (dutyNs > periodNs)
		return (EINVAL);
	error = rp1pwmNsToTicks(hz, periodNs, &r);
	if (error == 0)
		error = rp1pwmNsToTicks(hz, dutyNs, &d);
	if (error != 0)
		return (error);
	/* RANGE 0 would be a 1-tick period; d <= r as dutyNs <= periodNs. */
	if (r < 2)
		return (EINVAL);
	*range = r - 1;
	*duty = d;
	return (0);
}

uint32_t
rp1pwmRangeToNs(uint64_t hz, uint32_t range)
{

	return (rp1pwmTicksToNs(hz, (uint64_t)range + 1));
}

uint32_t
rp1pwmCtrlValue(uint32_t old, bool inverted)
{
	uint32_t v;

	v = (old & ~RP1PWM_CTRL_LOW) | RP1PWM_CTRL_FIFO_POP |
	    RP1PWM_MODE_TRAILING;
	return (inverted ? v | RP1PWM_CTRL_INVERT : v);
}

uint32_t
rp1pwmGlobalValue(uint32_t old, unsigned int chan, bool enable)
{
	uint32_t v;

	if (enable)
		v = old | RP1PWM_GLOBAL_CHAN_EN(chan);
	else
		v = old & ~RP1PWM_GLOBAL_CHAN_EN(chan);
	return (v | RP1PWM_GLOBAL_SET_UPDATE);
}

uint32_t
rp1pwmDetachMask(unsigned int instance, uint32_t ours)
{
	uint32_t mask;

	mask = ours & RP1PWM_GLOBAL_CHAN_ALL;
	if (instance == RP1PWM_PWM1)
		mask &= ~RP1PWM_GLOBAL_CHAN_EN(RP1PWM_FAN_CHANNEL);
	return (mask);
}

uint64_t
rp1pwmRate(unsigned int instance, int error, uint64_t hz, bool *known)
{

	*known = error == 0 && hz != 0;
	if (*known)
		return (hz);
	return (instance == RP1PWM_PWM1 ? RP1PWM_PWM1_HZ :
	    RP1PWM_FALLBACK_HZ);
}
