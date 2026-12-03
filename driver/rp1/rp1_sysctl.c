/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The dev.rp1.N sysctls: what attach read from the system information
 * block, the clock generators read live (clock.G.ctrl, divint, divfrac,
 * rate) with the clock-id map (clock.map.*), and the vector registers
 * read live with rp1's per-vector counters (intr.V.cfg, count, stray).
 * Nothing here writes a register.  The tree has its own context, which
 * detach frees first, before the blocks are unmapped.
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

/* Fields of one generator; arg2 is generator * 4 + field. */
enum { RP1_SC_CTRL, RP1_SC_DIVINT, RP1_SC_DIVFRAC, RP1_SC_RATE };

static int
rp1SysctlClock(SYSCTL_HANDLER_ARGS)
{
	struct rp1Softc *sc = arg1;
	uint32_t ctrl, divInt, divFrac;
	uint64_t val;
	int gen = arg2 / 4;

	ctrl = bus_read_4(sc->clkRes, RP1_CLK_GEN_CTRL(gen));
	divInt = bus_read_4(sc->clkRes, RP1_CLK_GEN_DIV_INT(gen));
	divFrac = bus_read_4(sc->clkRes, RP1_CLK_GEN_DIV_FRAC(gen));
	switch (arg2 % 4) {
	case RP1_SC_CTRL:
		val = ctrl;
		break;
	case RP1_SC_DIVINT:
		val = divInt;
		break;
	case RP1_SC_DIVFRAC:
		val = divFrac;
		break;
	default:
		val = rp1ClkRateHz(ctrl, divInt, divFrac);
		break;
	}
	return (sysctl_handle_64(oidp, &val, 0, req));
}

/* MSIX_CFG(arg2), or with arg2 = -1 INTSTATH:INTSTATL. */
static int
rp1SysctlVector(SYSCTL_HANDLER_ARGS)
{
	struct rp1Softc *sc = arg1;
	uint64_t val;

	if (sc->pcieRes == NULL)
		return (ENXIO);
	if (arg2 < 0)
		val = (uint64_t)bus_read_4(sc->pcieRes, RP1_INTSTATH) << 32 |
		    bus_read_4(sc->pcieRes, RP1_INTSTATL);
	else
		val = bus_read_4(sc->pcieRes, RP1_MSIX_CFG(arg2));
	return (sysctl_handle_64(oidp, &val, 0, req));
}

static void
rp1SysctlClocks(struct rp1Softc *sc, struct sysctl_oid_list *top)
{
	static const char *const field[] = { "ctrl", "divint", "divfrac",
	    "rate" };
	static const char *const id[RP1_CLK_COUNT] = { "sys", "uart",
	    "pwm0", "pwm1" };
	struct sysctl_ctx_list *ctx = &sc->sysctlCtx;
	struct sysctl_oid_list *list, *genList;
	char name[8];
	int f, gen, i;

	list = SYSCTL_CHILDREN(SYSCTL_ADD_NODE(ctx, top, OID_AUTO, "clock",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "clocks_main generators"));
	genList = SYSCTL_CHILDREN(SYSCTL_ADD_NODE(ctx, list, OID_AUTO, "map",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "Generator of each clock id"));
	for (i = 0; i < RP1_CLK_COUNT; i++)
		SYSCTL_ADD_INT(ctx, genList, OID_AUTO, id[i], CTLFLAG_RD,
		    &sc->clkMap[i], 0, "Generator, -1 when unknown");
	for (gen = 0; gen < RP1_CLK_GEN_COUNT; gen++) {
		snprintf(name, sizeof(name), "%d", gen);
		genList = SYSCTL_CHILDREN(SYSCTL_ADD_NODE(ctx, list,
		    OID_AUTO, name, CTLFLAG_RD | CTLFLAG_MPSAFE, NULL,
		    "Generator registers, read live"));
		for (f = 0; f < 4; f++)
			SYSCTL_ADD_PROC(ctx, genList, OID_AUTO, field[f],
			    CTLTYPE_U64 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc,
			    gen * 4 + f, rp1SysctlClock, "QU",
			    f == RP1_SC_RATE ? "Rate in Hz, 0 when unknown" :
			    "Raw register");
	}
}

static void
rp1SysctlVectors(struct rp1Softc *sc, struct sysctl_oid_list *top)
{
	struct sysctl_ctx_list *ctx = &sc->sysctlCtx;
	struct sysctl_oid_list *list, *vecList;
	char name[8];
	int v;

	list = SYSCTL_CHILDREN(SYSCTL_ADD_NODE(ctx, top, OID_AUTO, "intr",
	    CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "RP1 vectors"));
	SYSCTL_ADD_PROC(ctx, list, OID_AUTO, "intstat",
	    CTLTYPE_U64 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, -1,
	    rp1SysctlVector, "QX", "INTSTATH:INTSTATL, read live");
	SYSCTL_ADD_U64(ctx, list, OID_AUTO, "enabled", CTLFLAG_RD,
	    &sc->intrEnabled, 0, "Vectors rp1 enabled");
	SYSCTL_ADD_BOOL(ctx, list, OID_AUTO, "iack", CTLFLAG_RD,
	    &sc->intrIack, 0, "IACK in use (hw.rp1.iack)");
	SYSCTL_ADD_BOOL(ctx, list, OID_AUTO, "callall", CTLFLAG_RD,
	    &sc->intrCallAll, 0, "All enabled vectors called (hw.rp1.callall)");
	for (v = 0; v < RP1_INT_COUNT; v++) {
		snprintf(name, sizeof(name), "%d", v);
		vecList = SYSCTL_CHILDREN(SYSCTL_ADD_NODE(ctx, list, OID_AUTO,
		    name, CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "Vector"));
		SYSCTL_ADD_PROC(ctx, vecList, OID_AUTO, "cfg",
		    CTLTYPE_U64 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, v,
		    rp1SysctlVector, "QX", "MSIX_CFG, read live");
		SYSCTL_ADD_U64(ctx, vecList, OID_AUTO, "count", CTLFLAG_RD,
		    &sc->vec[v].count, 0, "Dispatched");
		SYSCTL_ADD_U64(ctx, vecList, OID_AUTO, "stray", CTLFLAG_RD,
		    &sc->vec[v].stray, 0, "Dispatched without a handler");
	}
}

void
rp1SysctlAttach(struct rp1Softc *sc)
{
	struct sysctl_ctx_list *ctx = &sc->sysctlCtx;
	struct sysctl_oid_list *list =
	    SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev));

	SYSCTL_ADD_U32(ctx, list, OID_AUTO, "chipid", CTLFLAG_RD,
	    &sc->chipId, 0, "Chip identifier");
	SYSCTL_ADD_U64(ctx, list, OID_AUTO, "base", CTLFLAG_RD,
	    &sc->base, 0, "CPU address of the peripheral window (PBAR)");
	rp1SysctlClocks(sc, list);
	rp1SysctlVectors(sc, list);
}
