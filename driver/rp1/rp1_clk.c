/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Clocks of the rp1 bus: the clocks_main block, the map from contract
 * clock id to generator, and the functions children call (rp1_bus.h).
 * rp1 reads every generator and writes only the enable bit, through
 * the block's SET and CLR aliases, of generators a child asks for, and
 * the whole generator only in rp1ClockStart() and in the stop that
 * mirrors it (rp1ClkStop()).  It never writes generators 0 to 2 (g = 0
 * runs with CTRL 0x2 and bit 11 clear and is the clk_sys candidate, g = 1
 * and 2 have no bit 11 [M]): only hw.rp1.clock.sys may name them, and
 * clk_sys is only read; rp1ClkSwitchable() refuses them in any case.
 * Nor does it program or take over a generator that may run without bit
 * 11, one with a source in CTRL [1:0] (rp1ClkMaybeOn()).  clk_pwm1 (the
 * fan's clock) is written only with hw.rp1.pwm1=1, which hands PWM1 to
 * rp1pwm, and then only to start it: rp1ClockEnable() may set its enable
 * bit and rp1ClockStart() may program it while it is stopped, but rp1
 * keeps no use count for it (rp1ClkKept()), so no disable, error path
 * or detach ever clears its bit or writes back its words, and no
 * tunable maps another clock id onto it (rp1ClkMapValue()).  The rate
 * arithmetic and these decisions are in rp1_clk_logic.c, the sysctls in
 * rp1_sysctl.c.  docs/clocks.md.
 *
 * Why plain exported functions rather than a kobj interface: see
 * docs/bus-design.md, "Clocks and resets".
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sx.h>
#include <sys/sysctl.h>

#include <machine/bus.h>

#include "rp1_bus.h"
#include "rp1_clk_logic.h"
#include "rp1_reg.h"
#include "rp1_var.h"

/*
 * Tunables that map a clock id to a generator; clk_pwm1 is fixed [M] and
 * no tunable may name its generator, nor generators 0 to 2 except
 * hw.rp1.clock.sys (rp1ClkMapValue()).
 */
static const char *const rp1ClkTunable[RP1_CLK_COUNT] = {
	[RP1_CLK_SYS] =		"hw.rp1.clock.sys",
	[RP1_CLK_UART] =	"hw.rp1.clock.uart",
	[RP1_CLK_PWM0] =	"hw.rp1.clock.pwm0",
};

int
rp1ClkAttach(struct rp1Softc *sc)
{
	int gen, i;

	mtx_init(&sc->clkMtx, "rp1clk", NULL, MTX_DEF);
	sc->pwm1 = false;
	TUNABLE_BOOL_FETCH("hw.rp1.pwm1", &sc->pwm1);
	rp1ClkMapDefault(sc->clkMap);
	for (i = 0; i < RP1_CLK_COUNT; i++) {
		if (rp1ClkTunable[i] == NULL)
			continue;
		/* Unset keeps the default; -1 takes a default away. */
		gen = sc->clkMap[i];
		TUNABLE_INT_FETCH(rp1ClkTunable[i], &gen);
		sc->clkMap[i] = rp1ClkMapValue(i, gen);
		if (sc->clkMap[i] == RP1_CLK_GEN_NONE &&
		    gen != RP1_CLK_GEN_NONE)
			device_printf(sc->dev,
			    "%s=%d refused, no generator for this clock\n",
			    rp1ClkTunable[i], gen);
	}
	sc->clkRes = rp1Map(sc, RP1_RID_CLOCKS, RP1_CLOCKS_OFF,
	    RP1_SLOT_SIZE);
	if (sc->clkRes == NULL) {
		device_printf(sc->dev, "cannot map the clock block\n");
		return (ENXIO);
	}
	return (0);
}

/*
 * Stop generator gen (clear its enable bit) and, with restore, write back
 * the words rp1ClockStart() found before it wrote the generator: the
 * mirror of rp1ClockStart()'s writes, in reverse order.
 */
static void
rp1ClkStop(struct rp1Softc *sc, int gen, bool restore)
{
	const uint32_t *old = sc->clkUse[gen].old;

	bus_write_4(sc->clkRes, RP1_ALIAS_CLR + RP1_CLK_GEN_CTRL(gen),
	    RP1_CLK_CTRL_ENABLE);
	if (!restore)
		return;
	bus_write_4(sc->clkRes, RP1_CLK_GEN_DIV_FRAC(gen), old[2]);
	bus_write_4(sc->clkRes, RP1_CLK_GEN_DIV_INT(gen), old[1]);
	bus_write_4(sc->clkRes, RP1_CLK_GEN_CTRL(gen),
	    old[0] & ~RP1_CLK_CTRL_ENABLE);
}

/*
 * Mirror of rp1ClkAttach().  Children are gone by now; a generator a
 * child left running that rp1 had started is stopped, never clk_pwm1.
 */
void
rp1ClkDetach(struct rp1Softc *sc)
{
	int gen;

	if (sc->clkRes != NULL) {
		for (gen = 0; gen < RP1_CLK_GEN_COUNT; gen++) {
			if (rp1ClkLeftOver(&sc->clkUse[gen], gen))
				rp1ClkStop(sc, gen, sc->clkUse[gen].saved);
			memset(&sc->clkUse[gen], 0, sizeof(sc->clkUse[gen]));
		}
		bus_release_resource(sc->dev, sc->clkRes);
		sc->clkRes = NULL;
	}
	if (mtx_initialized(&sc->clkMtx))
		mtx_destroy(&sc->clkMtx);
}

/* The rp1 of a child and the generator of a clock id; 0 or an errno. */
static int
rp1ClkLookup(device_t child, u_int clock, struct rp1Softc **scp, int *gen)
{
	struct rp1Softc *sc;

	sc = rp1ChildSoftc(child);
	if (sc == NULL || sc->clkRes == NULL)
		return (EINVAL);
	*scp = sc;
	return (rp1ClkGenerator(sc->clkMap, clock, gen));
}

int
rp1ClockRate(device_t child, u_int clock, uint64_t *hz)
{
	struct rp1Softc *sc;
	uint64_t rate;
	int error, gen;

	error = rp1ClkLookup(child, clock, &sc, &gen);
	if (error != 0)
		return (error);
	rate = rp1ClkRateHz(bus_read_4(sc->clkRes, RP1_CLK_GEN_CTRL(gen)),
	    bus_read_4(sc->clkRes, RP1_CLK_GEN_DIV_INT(gen)),
	    bus_read_4(sc->clkRes, RP1_CLK_GEN_DIV_FRAC(gen)));
	if (rate == 0)
		return (ENXIO);
	*hz = rate;
	return (0);
}

int
rp1ClockEnable(device_t child, u_int clock)
{
	struct rp1Softc *sc;
	uint32_t ctrl;
	int error, gen;

	error = rp1ClkLookup(child, clock, &sc, &gen);
	if (error == 0)
		error = rp1ClkSwitchable(sc->clkMap, gen, sc->pwm1);
	if (error != 0)
		return (error);
	mtx_lock(&sc->clkMtx);
	ctrl = bus_read_4(sc->clkRes, RP1_CLK_GEN_CTRL(gen));
	if (rp1ClkEnableStep(&sc->clkUse[gen], gen, ctrl))
		bus_write_4(sc->clkRes, RP1_ALIAS_SET + RP1_CLK_GEN_CTRL(gen),
		    RP1_CLK_CTRL_ENABLE);
	mtx_unlock(&sc->clkMtx);
	return (0);
}

int
rp1ClockDisable(device_t child, u_int clock)
{
	struct rp1Softc *sc;
	bool clear, restore;
	int error, gen;

	error = rp1ClkLookup(child, clock, &sc, &gen);
	if (error == 0)
		error = rp1ClkSwitchable(sc->clkMap, gen, sc->pwm1);
	if (error != 0)
		return (error);
	mtx_lock(&sc->clkMtx);
	error = rp1ClkDisableStep(&sc->clkUse[gen], gen, &clear, &restore);
	if (error == 0 && clear)
		rp1ClkStop(sc, gen, restore);
	mtx_unlock(&sc->clkMtx);
	return (error);
}

/*
 * clk_pwm1 is not counted and never stopped by rp1 (rp1ClkKept()): it
 * drives the fan, which must keep running after every module is
 * unloaded.  Any other generator counts one user, as rp1ClockEnable()
 * does; the caller's rp1ClockDisable() stops it, or rp1's detach, if rp1
 * wrote it here.
 */
int
rp1ClockStart(device_t child, u_int clock, uint64_t hz)
{
	struct rp1Softc *sc;
	uint32_t cur[3], want[3];
	bool write;
	int error, gen;

	error = rp1ClkLookup(child, clock, &sc, &gen);
	if (error == 0)
		error = rp1ClkSwitchable(sc->clkMap, gen, sc->pwm1);
	if (error == 0)
		error = rp1ClkDivider(RP1_XOSC_HZ, hz, &want[1], &want[2]);
	if (error != 0)
		return (error);
	want[0] = RP1_CLK_AUXSRC_XOSC << RP1_CLK_CTRL_AUXSRC_SHIFT;
	mtx_lock(&sc->clkMtx);
	cur[0] = bus_read_4(sc->clkRes, RP1_CLK_GEN_CTRL(gen));
	cur[1] = bus_read_4(sc->clkRes, RP1_CLK_GEN_DIV_INT(gen));
	cur[2] = bus_read_4(sc->clkRes, RP1_CLK_GEN_DIV_FRAC(gen));
	error = rp1ClkStartStep(cur, want, &write);
	if (write) {
		/* rp1fan's order [M]: source, stopped; dividers; enable. */
		bus_write_4(sc->clkRes, RP1_CLK_GEN_CTRL(gen), want[0]);
		bus_write_4(sc->clkRes, RP1_CLK_GEN_DIV_INT(gen), want[1]);
		bus_write_4(sc->clkRes, RP1_CLK_GEN_DIV_FRAC(gen), want[2]);
		bus_write_4(sc->clkRes, RP1_CLK_GEN_CTRL(gen),
		    want[0] | RP1_CLK_CTRL_ENABLE);
	}
	if (error == 0)
		rp1ClkStartUse(&sc->clkUse[gen], gen, write, cur);
	mtx_unlock(&sc->clkMtx);
	return (error);
}
