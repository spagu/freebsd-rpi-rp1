/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The pwmbus(4) methods of rp1pwm: period and duty in ns, one channel at
 * a time.  Every write is a read-modify-write of one channel's words or
 * of one GLOBAL_CTRL bit, so a channel nobody asked for is never touched;
 * on PWM1 that keeps the fan channel as rp1fan set it.  PHASE, the FIFO
 * and the interrupt registers are never written.  docs/pwm.md.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/ioccom.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>

#include <machine/bus.h>

#include <dev/pwm/pwmc.h>

#include "rp1pwm.h"
#include "rp1pwm_logic.h"
#include "rp1pwm_reg.h"
#include "rp1pwm_var.h"

CTASSERT(RP1PWM_FLAG_INVERTED == PWM_POLARITY_INVERTED);

/* Write CTRL only when it changes; true when it did. */
static bool
rp1pwmCtrlSet(struct rp1pwmSoftc *sc, u_int chan, bool inverted)
{
	uint32_t old, v;

	old = RP1PWM_READ(sc, RP1PWM_CHAN_CTRL(chan));
	v = rp1pwmCtrlValue(old, inverted);
	if (v == old)
		return (false);
	RP1PWM_WRITE(sc, RP1PWM_CHAN_CTRL(chan), v);
	return (true);
}

/* SET_UPDATE latches CTRL and the enable bits (Table 26). */
static void
rp1pwmUpdate(struct rp1pwmSoftc *sc)
{

	RP1PWM_WRITE(sc, RP1PWM_GLOBAL_CTRL,
	    RP1PWM_READ(sc, RP1PWM_GLOBAL_CTRL) | RP1PWM_GLOBAL_SET_UPDATE);
}

int
rp1pwmChannelCount(device_t dev __unused, u_int *nchannel)
{

	*nchannel = RP1PWM_CHANNELS;
	return (0);
}

int
rp1pwmChannelConfig(device_t dev, u_int chan, u_int period, u_int duty)
{
	struct rp1pwmSoftc *sc = device_get_softc(dev);
	uint32_t range, ticks;
	bool inverted;
	int error;

	if (!rp1pwmChanValid(chan))
		return (EINVAL);
	error = rp1pwmConfigTicks(sc->clockHz, period, duty, &range, &ticks);
	if (error != 0)
		return (error);
	mtx_lock(&sc->mtx);
	inverted = (RP1PWM_READ(sc, RP1PWM_CHAN_CTRL(chan)) &
	    RP1PWM_CTRL_INVERT) != 0;
	rp1pwmCtrlSet(sc, chan, inverted);
	RP1PWM_WRITE(sc, RP1PWM_CHAN_RANGE(chan), range);
	RP1PWM_WRITE(sc, RP1PWM_CHAN_DUTY(chan), ticks);
	/*
	 * RANGE and DUTY take effect at the next overflow on their own
	 * (Table 26); SET_UPDATE is written as rp1fan always did [M].
	 */
	rp1pwmUpdate(sc);
	mtx_unlock(&sc->mtx);
	return (0);
}

int
rp1pwmChannelGetConfig(device_t dev, u_int chan, u_int *period,
    u_int *duty)
{
	struct rp1pwmSoftc *sc = device_get_softc(dev);

	if (!rp1pwmChanValid(chan))
		return (EINVAL);
	mtx_lock(&sc->mtx);
	*period = rp1pwmTicksToNs(sc->clockHz,
	    RP1PWM_READ(sc, RP1PWM_CHAN_RANGE(chan)));
	*duty = rp1pwmTicksToNs(sc->clockHz,
	    RP1PWM_READ(sc, RP1PWM_CHAN_DUTY(chan)));
	mtx_unlock(&sc->mtx);
	return (0);
}

int
rp1pwmChannelSetFlags(device_t dev, u_int chan, uint32_t flags)
{
	struct rp1pwmSoftc *sc = device_get_softc(dev);

	if (!rp1pwmChanValid(chan) || (flags & ~PWM_POLARITY_INVERTED) != 0)
		return (EINVAL);
	mtx_lock(&sc->mtx);
	if (rp1pwmCtrlSet(sc, chan, (flags & PWM_POLARITY_INVERTED) != 0))
		rp1pwmUpdate(sc);
	mtx_unlock(&sc->mtx);
	return (0);
}

int
rp1pwmChannelGetFlags(device_t dev, u_int chan, uint32_t *flags)
{
	struct rp1pwmSoftc *sc = device_get_softc(dev);

	if (!rp1pwmChanValid(chan))
		return (EINVAL);
	mtx_lock(&sc->mtx);
	*flags = (RP1PWM_READ(sc, RP1PWM_CHAN_CTRL(chan)) &
	    RP1PWM_CTRL_INVERT) != 0 ? PWM_POLARITY_INVERTED : 0;
	mtx_unlock(&sc->mtx);
	return (0);
}

int
rp1pwmChannelEnable(device_t dev, u_int chan, bool enable)
{
	struct rp1pwmSoftc *sc = device_get_softc(dev);
	uint32_t g;

	if (!rp1pwmChanValid(chan))
		return (EINVAL);
	mtx_lock(&sc->mtx);
	g = RP1PWM_READ(sc, RP1PWM_GLOBAL_CTRL);
	RP1PWM_WRITE(sc, RP1PWM_GLOBAL_CTRL,
	    rp1pwmGlobalValue(g, chan, enable));
	if (enable)
		sc->ours |= RP1PWM_GLOBAL_CHAN_EN(chan);
	else
		sc->ours &= ~RP1PWM_GLOBAL_CHAN_EN(chan);
	mtx_unlock(&sc->mtx);
	return (0);
}

int
rp1pwmChannelIsEnabled(device_t dev, u_int chan, bool *enabled)
{
	struct rp1pwmSoftc *sc = device_get_softc(dev);

	if (!rp1pwmChanValid(chan))
		return (EINVAL);
	mtx_lock(&sc->mtx);
	*enabled = (RP1PWM_READ(sc, RP1PWM_GLOBAL_CTRL) &
	    RP1PWM_GLOBAL_CHAN_EN(chan)) != 0;
	mtx_unlock(&sc->mtx);
	return (0);
}

/* Mirror of every enable: off again, except the fan on PWM1. */
void
rp1pwmChannelsStop(struct rp1pwmSoftc *sc)
{
	uint32_t g, mask;

	mtx_lock(&sc->mtx);
	mask = rp1pwmDetachMask(sc->instance, sc->ours);
	if (mask != 0) {
		g = RP1PWM_READ(sc, RP1PWM_GLOBAL_CTRL);
		RP1PWM_WRITE(sc, RP1PWM_GLOBAL_CTRL,
		    (g & ~mask) | RP1PWM_GLOBAL_SET_UPDATE);
	}
	sc->ours = 0;
	mtx_unlock(&sc->mtx);
}
