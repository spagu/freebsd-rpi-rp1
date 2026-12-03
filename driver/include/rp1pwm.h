/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * What rp1pwm.ko gives to other modules: the pwmbus(4) of an RP1 PWM
 * block, held so that rp1pwm cannot detach while a client drives it.
 * A client states MODULE_DEPEND(<module>, rp1pwm, RP1PWM_VERSION,
 * RP1PWM_VERSION, RP1PWM_VERSION) and calls the pwmbus methods
 * (pwmbus_if.h) on the device it gets.  docs/pwm.md.
 */

#ifndef _RP1PWM_H_
#define	_RP1PWM_H_

#define	RP1PWM_VERSION		1

/* Instances: PWM0 (header pins), PWM1 (only with hw.rp1.pwm1=1). */
#define	RP1PWM_INSTANCES	2
#define	RP1PWM_PWM0		0
#define	RP1PWM_PWM1		1

/* PWM1 channel 3 drives the fan on GPIO45 [M] (rp1fan). */
#define	RP1PWM_FAN_CHANNEL	3

#if defined(_KERNEL) && defined(_SYS_BUS_H_)
/*
 * The pwmbus of an attached instance, held until rp1pwmRelease(); NULL
 * when the instance is not attached (yet).  Each successful acquire
 * needs one release.
 */
device_t	rp1pwmAcquire(u_int instance);
void		rp1pwmRelease(u_int instance);
#endif /* _KERNEL && _SYS_BUS_H_ */

#endif /* _RP1PWM_H_ */
