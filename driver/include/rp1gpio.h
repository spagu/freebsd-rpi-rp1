/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * What rp1gpio offers other modules: the alternate function (FUNCSEL) of
 * the 40-pin header pins, GPIO 0-27 (bank 0), and a plain output level on
 * any pin but the fan's (rp1eth drives the PHY reset, GPIO32, with it).
 * A module that calls these needs MODULE_DEPEND(<mod>, rp1gpio, 1, 1, 1).
 * Operators use gpioctl(8) and the sysctls dev.gpio.N.pin.J.func and
 * .funcname instead (docs/gpio.md).
 */

#ifndef _RP1GPIO_H_
#define	_RP1GPIO_H_

#ifdef _KERNEL
#include <sys/types.h>
#include <sys/bus.h>

/*
 * The attached rp1gpio controller (the first, there is one per rp1), or
 * NULL when rp1gpio is not loaded or not attached.  Looks the device up
 * in devclass "gpio" and keeps only a device that rp1gpio drives.
 */
device_t	rp1gpioDevice(void);

/*
 * Select function funcsel (0 to 8 for a0 to a8, RP1 datasheet table 4)
 * on header pin pin of gpioDev: the pad gets input enable on and output
 * disable off, the output and output-enable overrides go back to "from
 * the function", FUNCSEL is written; under the driver's mutex.  EINVAL
 * for a pin or function that does not exist, EPERM for pins 28 and up,
 * ENXIO when gpioDev is not an attached rp1gpio.  The pin is put back
 * as found when rp1gpio detaches.
 */
int		rp1gpioPinFunc(device_t gpioDev, u_int pin, u_int funcsel);

/* The FUNCSEL of a header pin now (0x1f is "no function"). */
int		rp1gpioPinGetFunc(device_t gpioDev, u_int pin, u_int *funcsel);

/*
 * Drive pin pin (0 to 53) of gpioDev as a plain output at level high:
 * OUT first, then the output, the order of gpioctl(8) and the LED, so a
 * pin found with OUT 1 never drives high for a moment.  The same path
 * as gpio(4) set and setflags OUTPUT (FUNCSEL 5, pulls off).  EPERM for
 * the fan pin, EINVAL for a pin that does not exist, ENXIO when gpioDev
 * is not an attached rp1gpio.  Put back as found when rp1gpio detaches.
 */
int		rp1gpioPinOut(device_t gpioDev, u_int pin, bool high);
#endif /* _KERNEL */

#endif /* _RP1GPIO_H_ */
