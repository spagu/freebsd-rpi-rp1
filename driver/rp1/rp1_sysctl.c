/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The dev.rp1.N sysctls: what attach read from the system information
 * block and the window base.  The tree has its own context, which
 * detach frees first.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/sysctl.h>

#include "rp1_var.h"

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
}
