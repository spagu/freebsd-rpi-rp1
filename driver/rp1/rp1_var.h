/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State of the rp1 bus device and the functions its files share:
 * rp1.c (device methods), rp1_clk.c (clocks), rp1_intr.c (interrupt
 * demultiplexer), rp1_child.c (children), rp1_res.c (their interrupt
 * resources) and rp1_sysctl.c (sysctls).  Kernel only; needs
 * <sys/param.h>, <sys/bus.h>, <sys/lock.h>, <sys/mutex.h>, <sys/sx.h>,
 * <sys/rman.h> and <sys/sysctl.h> first.
 */

#ifndef _RP1_VAR_H_
#define	_RP1_VAR_H_

#include "rp1_bus.h"
#include "rp1_clk_logic.h"
#include "rp1_reg.h"

struct intr_event;

/* One RP1 vector as rp1 dispatches it to a child. */
struct rp1Vector {
	struct rp1Softc	*sc;
	u_int		vector;
	struct intr_event *ie;		/* from first setup to detach */
	u_int		handlers;	/* under intrLock */
	uint64_t	count;		/* dispatched, atomic */
	uint64_t	stray;		/* dispatched without a handler */
};

struct rp1Softc {
	device_t	dev;
	uint64_t	base;		/* PBAR, CPU address of the window */
	struct resource	*sysRes;	/* system information */
	uint32_t	chipId;
	struct sysctl_ctx_list sysctlCtx;	/* freed first in detach */

	/* Clocks (rp1_clk.c). */
	struct resource	*clkRes;	/* clocks_main */
	struct mtx	clkMtx;		/* clkUse */
	int		clkMap[RP1_CLK_COUNT];	/* clock id -> generator */
	bool		pwm1;		/* hw.rp1.pwm1: PWM1 is rp1pwm's */
	struct rp1ClkUse clkUse[RP1_CLK_GEN_COUNT];

	/* Interrupts (rp1_intr.c, rp1_res.c). */
	struct resource	*pcieRes;	/* vector registers */
	struct rman	irqRman;	/* vectors 0..RP1_INT_COUNT - 1 */
	bool		irqRmanReady;
	bool		pintMapped;
	u_int		pintIrq;	/* PINT as mapped by acpi_map_intr */
	struct resource	*pintRes;
	void		*pintCookie;
	bool		intrLocks;	/* intrLock and intrSpin initialised */
	struct sx	intrLock;	/* setup and teardown */
	struct mtx	intrSpin;	/* intrEnabled and ENABLE writes */
	uint64_t	intrEnabled;	/* vectors rp1 enabled */
	u_int		intrPhase;	/* filter generation, rp1IntrBarrier() */
	u_int		intrActive[2];	/* filters running, per generation */
	bool		intrIack;	/* hw.rp1.iack */
	bool		intrCallAll;	/* hw.rp1.callall */
	struct rp1Vector vec[RP1_INT_COUNT];
};

/* Memory resource ids of the blocks rp1 maps for itself. */
#define	RP1_RID_SYSINFO		0
#define	RP1_RID_CLOCKS		1
#define	RP1_RID_PCIE		2

/* Map `size` bytes at `off` of the window for rp1 itself (rp1.c). */
struct resource *rp1Map(struct rp1Softc *sc, int rid, uint32_t off,
	    uint32_t size);

/* The softc of the rp1 a child hangs off, or NULL (rp1.c). */
struct rp1Softc *rp1ChildSoftc(device_t child);

/* Clocks (rp1_clk.c); detach is safe after any attach. */
int	rp1ClkAttach(struct rp1Softc *sc);
void	rp1ClkDetach(struct rp1Softc *sc);

/* Interrupts (rp1_intr.c); detach is safe after any attach. */
int	rp1IntrAttach(struct rp1Softc *sc);
void	rp1IntrDetach(struct rp1Softc *sc);

/*
 * Wait until every run of the filter that may have seen intrEnabled
 * before the caller changed it has returned (rp1_intr.c); intrLock held.
 */
void	rp1IntrBarrier(struct rp1Softc *sc);

/* Vector v on or off in MSIX_CFG and in intrEnabled (rp1_intr_child.c). */
void	rp1IntrVectorOn(struct rp1Softc *sc, u_int v);
void	rp1IntrVectorOff(struct rp1Softc *sc, u_int v);

/* Add every child with its resource list; 0 or an errno. */
int	rp1ChildrenAdd(struct rp1Softc *sc);

/* Create the dev.rp1.N sysctls in sc->sysctlCtx (rp1_sysctl.c). */
void	rp1SysctlAttach(struct rp1Softc *sc);

/* Bus methods for the children (rp1_child.c). */
int	rp1PrintChild(device_t dev, device_t child);
void	rp1ChildDeleted(device_t dev, device_t child);
struct resource_list *rp1GetResourceList(device_t dev, device_t child);
int	rp1ReadIvar(device_t dev, device_t child, int which,
	    uintptr_t *result);

/* Resource methods (rp1_res.c): interrupts from irqRman, the rest up. */
struct resource *rp1AllocResource(device_t dev, device_t child, int type,
	    int *rid, rman_res_t start, rman_res_t end, rman_res_t count,
	    u_int flags);
int	rp1ReleaseResource(device_t dev, device_t child, struct resource *r);
int	rp1ActivateResource(device_t dev, device_t child, struct resource *r);
int	rp1DeactivateResource(device_t dev, device_t child,
	    struct resource *r);

/* Interrupt methods (rp1_intr_child.c). */
int	rp1SetupIntr(device_t dev, device_t child, struct resource *irq,
	    int flags, driver_filter_t *filter, driver_intr_t *intr, void *arg,
	    void **cookiep);
int	rp1TeardownIntr(device_t dev, device_t child, struct resource *irq,
	    void *cookie);
int	rp1DescribeIntr(device_t dev, device_t child, struct resource *irq,
	    void *cookie, const char *descr);
int	rp1BindIntr(device_t dev, device_t child, struct resource *irq,
	    int cpu);
int	rp1IntrUnsupported(device_t dev, device_t child, struct resource *irq);

/*
 * ofw_bus_get_devinfo (rp1_ofw.c): the devinfo a module lent for its
 * child with rp1OfwSetDevinfo(), NULL for every other child.
 */
struct ofw_bus_devinfo;
const struct ofw_bus_devinfo *rp1OfwGetDevinfo(device_t dev, device_t child);

/* Drop the devinfo lent for a child that is being deleted (rp1_ofw.c). */
void	rp1OfwForget(device_t child);

#endif /* _RP1_VAR_H_ */
