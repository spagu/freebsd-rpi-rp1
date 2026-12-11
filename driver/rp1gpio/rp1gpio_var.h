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
#include "rp1gpio_state_logic.h"

struct cdev;

struct rp1gpioSoftc;

/* One LED slot; sc is NULL while the slot is unused, cdev while no LED. */
struct rp1gpioLed {
	struct rp1gpioSoftc	*sc;
	struct cdev		*cdev;
	struct rp1gpioPin	pin;
	uint32_t		pinNumber;
	bool			inverted;
};

struct rp1gpioSoftc {
	device_t		dev;
	device_t		busdev;		/* gpiobus child */
	struct mtx		mtx;		/* CTRL and pad read-modify-write */
	struct resource		*res[RP1_GPIO_RID_COUNT];	/* by rid */

	/* Bank 0 interrupt, rp1gpio_intr.c. */
	struct resource		*irqRes;	/* RP1 vector 0 */
	void			*intrCookie;
	uint32_t		edgePins;	/* PCIE_INTE bits we set */
	uint64_t		edges[RP1GPIO_HEADER_PINS];

	/* Pin state, rp1gpio_state.c: every pin as found at attach. */
	struct rp1gpioPinState	saved[RP1_GPIO_PINS];	/* by pin number */
	uint32_t		touched[RP1_GPIO_BANKS];	/* bank bits we changed */

	/* LEDs, rp1gpio_led.c: one per slot of rp1gpio_state_logic.h. */
	struct rp1gpioLed	leds[RP1GPIO_LED_SLOTS];

	bool			sysctlReady;
	struct sysctl_ctx_list	sysctlCtx;	/* freed first in detach */

	/* Exported API, rp1gpio_func.c: on its list while true. */
	bool			funcListed;
	LIST_ENTRY(rp1gpioSoftc) funcLink;
};

/* The register slot of pin p's bank, one per kind. */
#define	RP1GPIO_CTRL_RES(sc, p)	((sc)->res[RP1_GPIO_RID_CTRL + (p)->bank])
#define	RP1GPIO_RIO_RES(sc, p)	((sc)->res[RP1_GPIO_RID_RIO + (p)->bank])
#define	RP1GPIO_PADS_RES(sc, p)	((sc)->res[RP1_GPIO_RID_PADS + (p)->bank])

/* Bank 0 interrupt and its sysctls; detach is safe after any attach. */
void		rp1gpioIntrAttach(struct rp1gpioSoftc *sc);
void		rp1gpioIntrDetach(struct rp1gpioSoftc *sc);

/*
 * Pin state (rp1gpio_state.c).  Save records every pin as the firmware
 * left it; Restore puts back the pins marked with rp1gpioTouch(), never
 * the fan pin.  Touch is atomic and needs no lock.
 */
void		rp1gpioStateSave(struct rp1gpioSoftc *sc);
void		rp1gpioStateRestore(struct rp1gpioSoftc *sc);
void		rp1gpioTouch(struct rp1gpioSoftc *sc,
		    const struct rp1gpioPin *p);

/* The optional LEDs (rp1gpio_led.c); detach is safe after any attach. */
void		rp1gpioLedAttach(struct rp1gpioSoftc *sc);
void		rp1gpioLedDetach(struct rp1gpioSoftc *sc);

/*
 * Alternate functions of bank 0 (rp1gpio_func.c): the sysctls func and
 * funcname of pin j go into pinList, in the context of the intr file.
 * FuncAttach opens the exported API (driver/include/rp1gpio.h) to sc;
 * FuncDetach closes it and returns once no call is still in it.  Detach
 * is safe after any attach.
 */
void		rp1gpioFuncAttach(struct rp1gpioSoftc *sc);
void		rp1gpioFuncDetach(struct rp1gpioSoftc *sc);
void		rp1gpioFuncSysctl(struct rp1gpioSoftc *sc,
		    struct sysctl_oid_list *pinList, int j);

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
