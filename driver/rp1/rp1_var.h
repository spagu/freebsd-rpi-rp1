/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State of the rp1 bus device and the functions its files share:
 * rp1.c (device methods), rp1_sysctl.c (sysctls) and rp1_child.c
 * (children and their resources).
 */

#ifndef _RP1_VAR_H_
#define	_RP1_VAR_H_

struct rp1Softc {
	device_t	dev;
	uint64_t	base;		/* PBAR, CPU address of the window */
	struct resource	*sysRes;	/* system information */
	uint32_t	chipId;
	struct sysctl_ctx_list sysctlCtx;	/* freed first in detach */
};

/* Resource ids of the blocks rp1 maps for itself. */
#define	RP1_RID_SYSINFO		0

/* Add every child with its resource list; 0 or an errno. */
int	rp1ChildrenAdd(struct rp1Softc *sc);

/* Create the dev.rp1.N sysctls in sc->sysctlCtx (rp1_sysctl.c). */
void	rp1SysctlAttach(struct rp1Softc *sc);

/* Bus methods for the children (rp1_child.c). */
int	rp1PrintChild(device_t dev, device_t child);
void	rp1ChildDeleted(device_t dev, device_t child);
struct resource_list *rp1GetResourceList(device_t dev, device_t child);
int	rp1SetupIntr(device_t dev, device_t child, struct resource *irq,
	    int flags, driver_filter_t *filter, driver_intr_t *intr, void *arg,
	    void **cookiep);
int	rp1TeardownIntr(device_t dev, device_t child, struct resource *irq,
	    void *cookie);

#endif /* _RP1_VAR_H_ */
