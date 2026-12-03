/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rp1pwm: an RP1 PWM block as a pwmbus(4) controller, child of the rp1
 * bus.  Instance 0 is PWM0 (header pins); instance 1 is PWM1, whose
 * child rp1 creates only with hw.rp1.pwm1=1, and whose channel 3 drives
 * the fan.  Attach writes no PWM register; channels change only when a
 * consumer (pwmc(4), rp1fan) asks.
 *
 * This file holds newbus and the holds of client modules (rp1pwm.h);
 * the clock and sysctls are in rp1pwm_clk.c, the pwmbus methods in
 * rp1pwm_chan.c, the arithmetic in rp1pwm_logic.c.  docs/pwm.md.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>

#include <machine/bus.h>
#include <machine/resource.h>

#include "rp1_bus.h"
#include "rp1pwm.h"
#include "rp1pwm_logic.h"
#include "rp1pwm_reg.h"
#include "rp1pwm_var.h"

#include "pwmbus_if.h"

/* Attached instances for rp1pwmAcquire(); holds are counted here too. */
static struct mtx rp1pwmListMtx;
MTX_SYSINIT(rp1pwmList, &rp1pwmListMtx, "rp1pwm list", MTX_DEF);
static struct rp1pwmSoftc *rp1pwmUnits[RP1PWM_INSTANCES];

static int	rp1pwmDetach(device_t dev);

static int
rp1pwmProbe(device_t dev)
{

	if (rp1GetUnit(dev) >= RP1PWM_INSTANCES)
		return (ENXIO);
	device_set_desc(dev, "RP1 PWM");
	return (BUS_PROBE_DEFAULT);
}

static int
rp1pwmAttach(device_t dev)
{
	struct rp1pwmSoftc *sc = device_get_softc(dev);
	int error, rid;

	sc->dev = dev;
	sc->instance = rp1GetUnit(dev);
	mtx_init(&sc->mtx, device_get_nameunit(dev), "rp1pwm", MTX_DEF);

	rid = RP1_RID_MEM;
	sc->res = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid,
	    RF_ACTIVE);
	if (sc->res == NULL || rman_get_size(sc->res) < RP1PWM_REG_SIZE) {
		device_printf(dev, "cannot allocate registers\n");
		error = ENXIO;
		goto fail;
	}
	rp1pwmClockAttach(sc);
	rp1pwmSysctlAttach(sc);

	mtx_lock(&rp1pwmListMtx);
	if (rp1pwmUnits[sc->instance] == NULL)
		rp1pwmUnits[sc->instance] = sc;
	error = rp1pwmUnits[sc->instance] == sc ? 0 : EEXIST;
	mtx_unlock(&rp1pwmListMtx);
	if (error != 0)
		goto fail;

	sc->busdev = device_add_child(dev, "pwmbus", DEVICE_UNIT_ANY);
	if (sc->busdev == NULL) {
		device_printf(dev, "cannot add pwmbus\n");
		error = ENXIO;
		goto fail;
	}
	device_printf(dev, "PWM%u, clk_pwm %ju Hz%s\n", sc->instance,
	    (uintmax_t)sc->clockHz, sc->clockKnown ? "" : " (assumed)");
	bus_attach_children(dev);
	return (0);

fail:
	rp1pwmDetach(dev);
	return (error);
}

/* Undoes rp1pwmAttach in reverse; safe after a partial attach. */
static int
rp1pwmDetach(device_t dev)
{
	struct rp1pwmSoftc *sc = device_get_softc(dev);
	bool listed;
	int error;

	mtx_lock(&rp1pwmListMtx);
	listed = sc->instance < RP1PWM_INSTANCES &&
	    rp1pwmUnits[sc->instance] == sc;
	if (listed && sc->holds != 0) {
		mtx_unlock(&rp1pwmListMtx);
		return (EBUSY);		/* a client module drives it */
	}
	if (listed)
		rp1pwmUnits[sc->instance] = NULL;
	mtx_unlock(&rp1pwmListMtx);

	/* pwmc(4) children go with the bus; fails while one is open. */
	error = bus_generic_detach(dev);
	if (error != 0) {
		if (listed) {
			mtx_lock(&rp1pwmListMtx);
			rp1pwmUnits[sc->instance] = sc;
			mtx_unlock(&rp1pwmListMtx);
		}
		return (error);
	}
	sc->busdev = NULL;
	if (sc->res != NULL) {
		rp1pwmChannelsStop(sc);
		bus_release_resource(dev, sc->res);
		sc->res = NULL;
	}
	rp1pwmClockDetach(sc);
	if (mtx_initialized(&sc->mtx))
		mtx_destroy(&sc->mtx);
	return (0);
}

device_t
rp1pwmAcquire(u_int instance)
{
	struct rp1pwmSoftc *sc;
	device_t bus;

	if (instance >= RP1PWM_INSTANCES)
		return (NULL);
	bus = NULL;
	mtx_lock(&rp1pwmListMtx);
	sc = rp1pwmUnits[instance];
	if (sc != NULL && sc->busdev != NULL &&
	    device_is_attached(sc->busdev)) {
		sc->holds++;
		bus = sc->busdev;
	}
	mtx_unlock(&rp1pwmListMtx);
	return (bus);
}

void
rp1pwmRelease(u_int instance)
{
	struct rp1pwmSoftc *sc;

	if (instance >= RP1PWM_INSTANCES)
		return;
	mtx_lock(&rp1pwmListMtx);
	sc = rp1pwmUnits[instance];
	if (sc != NULL && sc->holds != 0)
		sc->holds--;
	mtx_unlock(&rp1pwmListMtx);
}

static device_method_t rp1pwmMethods[] = {
	DEVMETHOD(device_probe,		rp1pwmProbe),
	DEVMETHOD(device_attach,	rp1pwmAttach),
	DEVMETHOD(device_detach,	rp1pwmDetach),

	DEVMETHOD(pwmbus_channel_count,		rp1pwmChannelCount),
	DEVMETHOD(pwmbus_channel_config,	rp1pwmChannelConfig),
	DEVMETHOD(pwmbus_channel_get_config,	rp1pwmChannelGetConfig),
	DEVMETHOD(pwmbus_channel_set_flags,	rp1pwmChannelSetFlags),
	DEVMETHOD(pwmbus_channel_get_flags,	rp1pwmChannelGetFlags),
	DEVMETHOD(pwmbus_channel_enable,	rp1pwmChannelEnable),
	DEVMETHOD(pwmbus_channel_is_enabled,	rp1pwmChannelIsEnabled),

	DEVMETHOD_END
};

/* Class "pwm": the class pwmbus attaches to (pwmbus.c). */
DEFINE_CLASS_0(pwm, rp1pwmDriver, rp1pwmMethods,
    sizeof(struct rp1pwmSoftc));

DRIVER_MODULE(rp1pwm, rp1, rp1pwmDriver, NULL, NULL);
MODULE_DEPEND(rp1pwm, rp1, RP1_BUS_VERSION, RP1_BUS_VERSION,
    RP1_BUS_VERSION);
MODULE_DEPEND(rp1pwm, pwmbus, 1, 1, 1);
MODULE_VERSION(rp1pwm, RP1PWM_VERSION);
