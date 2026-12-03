/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State shared by rp1gpio.c (newbus), rp1gpio_pin.c (gpio methods) and
 * rp1gpio_intr.c (edge counting).  Kernel only; needs <sys/sysctl.h>.
 */

#ifndef _RP1GPIO_VAR_H_
#define	_RP1GPIO_VAR_H_

#include "rp1gpio_logic.h"

struct rp1gpioSoftc {
	device_t		dev;
	device_t		busdev;		/* gpiobus child */
	struct mtx		mtx;		/* CTRL and pad read-modify-write */
	struct resource		*res[RP1_GPIO_RID_COUNT];	/* by rid */

	/* Bank 0 interrupt, rp1gpio_intr.c. */
	struct resource		*irqRes;	/* RP1 vector 0 */
	void			*intrCookie;
	uint32_t		edgePins;	/* PCIE_INTE bits we set */
	uint64_t		edges[RP1GPIO_WRITABLE_PINS];

	/* Alternate functions, rp1gpio_func.c: bank 0 as found at attach. */
	uint32_t		savedCtrl[RP1GPIO_WRITABLE_PINS];
	uint32_t		savedPad[RP1GPIO_WRITABLE_PINS];
	uint32_t		savedOe;	/* RIO OE bits at attach */
	uint32_t		funcPins;	/* pins whose CTRL or pad we set */

	bool			sysctlReady;
	struct sysctl_ctx_list	sysctlCtx;	/* freed first in detach */
};

/* The register slot of pin p's bank, one per kind. */
#define	RP1GPIO_CTRL_RES(sc, p)	((sc)->res[RP1_GPIO_RID_CTRL + (p)->bank])
#define	RP1GPIO_RIO_RES(sc, p)	((sc)->res[RP1_GPIO_RID_RIO + (p)->bank])
#define	RP1GPIO_PADS_RES(sc, p)	((sc)->res[RP1_GPIO_RID_PADS + (p)->bank])

/* Bank 0 interrupt and its sysctls; detach is safe after any attach. */
void		rp1gpioIntrAttach(struct rp1gpioSoftc *sc);
void		rp1gpioIntrDetach(struct rp1gpioSoftc *sc);

/*
 * Alternate functions of bank 0 (rp1gpio_func.c).  Attach records the
 * pins, detach puts back those whose function was set; the sysctls func
 * and funcname of pin j go into pinList, in the context of the intr file.
 */
void		rp1gpioFuncAttach(struct rp1gpioSoftc *sc);
void		rp1gpioFuncDetach(struct rp1gpioSoftc *sc);
void		rp1gpioFuncSysctl(struct rp1gpioSoftc *sc,
		    struct sysctl_oid_list *pinList, int j);

/* The driver of rp1gpio.c, to tell our device from other "gpio" ones. */
extern struct kobj_class rp1gpioDriver;

/* gpio_if methods, rp1gpio_pin.c. */
device_t	rp1gpioGetBus(device_t dev);
int		rp1gpioPinMax(device_t dev, int *maxpin);
int		rp1gpioPinGetname(device_t dev, uint32_t pin, char *name);
int		rp1gpioPinGetcaps(device_t dev, uint32_t pin, uint32_t *caps);
int		rp1gpioPinGetflags(device_t dev, uint32_t pin, uint32_t *flags);
int		rp1gpioPinSetflags(device_t dev, uint32_t pin, uint32_t flags);
int		rp1gpioPinGet(device_t dev, uint32_t pin, uint32_t *value);
int		rp1gpioPinSet(device_t dev, uint32_t pin, uint32_t value);
int		rp1gpioPinToggle(device_t dev, uint32_t pin);

#endif /* _RP1GPIO_VAR_H_ */
