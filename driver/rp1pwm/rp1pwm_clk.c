/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The clock of an rp1pwm device, through the functions of rp1.ko
 * (rp1_bus.h), and its sysctls.  docs/pwm.md, docs/clocks.md.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include <machine/bus.h>

#include "rp1_bus.h"
#include "rp1pwm.h"
#include "rp1pwm_logic.h"
#include "rp1pwm_var.h"

/*
 * PWM0: start clk_pwm0 from the crystal at RP1PWM_PWM0_HZ if rp1 knows
 * its generator; rp1 counts it, and rp1pwmClockDetach() stops it.  PWM1:
 * set clk_pwm1 to the rate rp1fan always used and leave it running for
 * good, the fan needs it; rp1 allows it because hw.rp1.pwm1=1 made this
 * child.  A generator already running with other words is kept.  Then
 * the rate, or the fallback when rp1 cannot give one.
 */
void
rp1pwmClockAttach(struct rp1pwmSoftc *sc)
{
	uint64_t hz;
	u_int clk;
	int error;

	hz = 0;
	if (sc->instance == RP1PWM_PWM0) {
		clk = RP1_CLK_PWM0;
		error = rp1ClockStart(sc->dev, clk, RP1PWM_PWM0_HZ);
		sc->clockEnabled = error == 0;
	} else {
		clk = RP1_CLK_PWM1;
		error = rp1ClockStart(sc->dev, clk, RP1PWM_PWM1_HZ);
	}
	if (error == EBUSY)
		device_printf(sc->dev, "clk_pwm%u already runs with other "
		    "settings; kept\n", sc->instance);
	else if (error != 0 && error != ENOENT)
		device_printf(sc->dev, "clock not started: %d\n", error);
	error = rp1ClockRate(sc->dev, clk, &hz);
	sc->clockHz = rp1pwmRate(sc->instance, error, hz,
	    &sc->clockKnown);
	if (!sc->clockKnown)
		device_printf(sc->dev, "clock rate unknown (%d), assuming "
		    "%ju Hz\n", error, (uintmax_t)sc->clockHz);
}

void
rp1pwmSysctlAttach(struct rp1pwmSoftc *sc)
{
	struct sysctl_ctx_list *ctx = device_get_sysctl_ctx(sc->dev);
	struct sysctl_oid_list *list =
	    SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev));

	SYSCTL_ADD_U64(ctx, list, OID_AUTO, "clock_hz", CTLFLAG_RD,
	    &sc->clockHz, 0, "clk_pwm rate used for ns to ticks (Hz)");
	SYSCTL_ADD_BOOL(ctx, list, OID_AUTO, "clock_known", CTLFLAG_RD,
	    &sc->clockKnown, 0, "Rate read from rp1, not the fallback");
	SYSCTL_ADD_UINT(ctx, list, OID_AUTO, "instance", CTLFLAG_RD,
	    &sc->instance, 0, "RP1 PWM block (0 or 1)");
}

/*
 * Mirror of rp1pwmClockAttach(): clk_pwm0's user goes, so rp1 stops it
 * if it started it; clk_pwm1 is left running.
 */
void
rp1pwmClockDetach(struct rp1pwmSoftc *sc)
{

	if (sc->clockEnabled) {
		rp1ClockDisable(sc->dev, RP1_CLK_PWM0);
		sc->clockEnabled = false;
	}
}
