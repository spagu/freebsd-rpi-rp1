/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State of an rp1pwm device, shared by rp1pwm.c (newbus, client holds),
 * rp1pwm_clk.c (clock, sysctls) and rp1pwm_chan.c (pwmbus methods).
 * Kernel only; needs <sys/param.h>, <sys/bus.h>, <sys/lock.h>,
 * <sys/mutex.h> and <machine/bus.h> first.
 */

#ifndef _RP1PWM_VAR_H_
#define	_RP1PWM_VAR_H_

struct rp1pwmSoftc {
	device_t	dev;
	device_t	busdev;		/* pwmbus child */
	struct resource	*res;		/* the block, memory rid 0 */
	struct mtx	mtx;		/* register read-modify-write, ours */
	u_int		instance;	/* RP1PWM_PWM0 or RP1PWM_PWM1 */
	uint64_t	clockHz;	/* clk_pwm as used for ns <-> ticks */
	bool		clockKnown;	/* false: the fallback rate */
	bool		clockEnabled;	/* clk_pwm0 started: rp1ClockDisable() */
	uint32_t	ours;		/* channels this driver turned on */
	u_int		holds;		/* rp1pwmAcquire(), under the list lock */
};

#define	RP1PWM_READ(sc, off)		bus_read_4((sc)->res, (off))
#define	RP1PWM_WRITE(sc, off, v)	bus_write_4((sc)->res, (off), (v))

/*
 * Clock and sysctls (rp1pwm_clk.c).  Attach never fails: without a
 * rate from rp1 the fallback is used and clockKnown is false.
 */
void	rp1pwmClockAttach(struct rp1pwmSoftc *sc);
void	rp1pwmClockDetach(struct rp1pwmSoftc *sc);
void	rp1pwmSysctlAttach(struct rp1pwmSoftc *sc);

/* pwmbus methods (rp1pwm_chan.c). */
int	rp1pwmChannelCount(device_t dev, u_int *nchannel);
int	rp1pwmChannelConfig(device_t dev, u_int chan, u_int period,
	    u_int duty);
int	rp1pwmChannelGetConfig(device_t dev, u_int chan, u_int *period,
	    u_int *duty);
int	rp1pwmChannelSetFlags(device_t dev, u_int chan, uint32_t flags);
int	rp1pwmChannelGetFlags(device_t dev, u_int chan, uint32_t *flags);
int	rp1pwmChannelEnable(device_t dev, u_int chan, bool enable);
int	rp1pwmChannelIsEnabled(device_t dev, u_int chan, bool *enabled);

/* Channels this driver turned on, turned off again (rp1pwm_chan.c). */
void	rp1pwmChannelsStop(struct rp1pwmSoftc *sc);

#endif /* _RP1PWM_VAR_H_ */
