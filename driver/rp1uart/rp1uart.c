/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rp1uart: front-end that attaches the stock uart(4) PL011 class to the
 * UART children of the rp1 bus.  RP1's six UARTs are ARM PL011 r1p5
 * (RP1 datasheet, section 3.2); uart(4) does all the work, this file
 * gives it the register window (memory rid 0), the baud clock and the
 * vector (SYS_RES_IRQ rid 0, allocated by uart_bus_attach() itself, which
 * falls back to polling when the interrupt cannot be set up).
 *
 * The PL011 class is not exported by name, since uart_dev_pl011.c keeps it
 * static; it is found by name in the kernel's `uart_class_set` linker set.
 * The header pins must be set to the UART function before use; this
 * module does not touch GPIO (docs/uart.md).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/linker.h>
#include <sys/module.h>
#include <sys/rman.h>

#include <machine/bus.h>
#include <machine/resource.h>

#include <dev/uart/uart.h>
#include <dev/uart/uart_bus.h>

#include "rp1_bus.h"
#include "rp1uart_logic.h"

/* Name of the stock class: struct uart_class.name in uart_dev_pl011.c. */
#define	RP1UART_CLASS_NAME	"pl011"

/* Register layout of the PL011: 32-bit registers, index shifted by 2. */
#define	RP1UART_REGSHIFT	2
#define	RP1UART_REGIOWIDTH	4

/*
 * Whether this module's rp1ClockEnable() of clk_uart took, per instance;
 * the mirror rp1ClockDisable() is owed only then.  The softc is replaced
 * by uart_bus_attach() with the class's own, so the flag cannot live in it.
 */
static bool rp1uartClockOn[RP1_UART_COUNT];

/* The PL011 class from the kernel's linker set, or NULL without pl011. */
static struct uart_class *
rp1uartClassFind(void)
{
	struct uart_class **start, **stop, **cls;

	if (linker_file_lookup_set(linker_kernel_file, "uart_class_set",
	    &start, &stop, NULL) != 0)
		return (NULL);
	for (cls = start; cls < stop; cls++) {
		if (strcmp((*cls)->name, RP1UART_CLASS_NAME) == 0)
			return (*cls);
	}
	return (NULL);
}

static int
rp1uartProbe(device_t dev)
{
	struct uart_softc *sc = device_get_softc(dev);
	uint32_t unit;
	uint64_t hz;
	bool fromClock;
	int error, rclk;

	/* The rp1 bus creates one child of class "uart" per instance. */
	unit = rp1GetUnit(dev);
	if (!rp1uartUnitValid(unit))
		return (ENXIO);
	sc->sc_class = rp1uartClassFind();
	if (sc->sc_class == NULL)
		return (ENXIO);

	hz = 0;
	error = rp1ClockRate(dev, RP1_CLK_UART, &hz);
	rclk = rp1uartRclk(error, hz, &fromClock);
	if (!fromClock)
		device_printf(dev, "clk_uart rate unknown (%d), "
		    "assuming %d Hz\n", error, rclk);

	error = uart_bus_probe(dev, RP1UART_REGSHIFT, RP1UART_REGIOWIDTH,
	    rclk, RP1_RID_MEM, 0, 0);
	if (error != 0)
		return (error);

	/* A system console or debug port at these registers is not ours. */
	if (uart_bus_sysdev(dev) != 0)
		return (ENXIO);
	/* After the class's probe, which sets a description of its own. */
	device_set_descf(dev, "RP1 UART%u (PL011)", unit);
	return (BUS_PROBE_DEFAULT);
}

static int
rp1uartAttach(device_t dev)
{
	uint32_t unit = rp1GetUnit(dev);
	int error;

	/*
	 * ENOENT or EPERM: no generator is known for clk_uart or rp1 may
	 * not switch it, and the clock stays as the firmware left it.
	 */
	if (rp1ClockEnable(dev, RP1_CLK_UART) == 0)
		rp1uartClockOn[unit] = true;
	error = uart_bus_attach(dev);
	if (error != 0 && rp1uartClockOn[unit]) {
		rp1ClockDisable(dev, RP1_CLK_UART);
		rp1uartClockOn[unit] = false;
	}
	return (error);
}

static int
rp1uartDetach(device_t dev)
{
	uint32_t unit = rp1GetUnit(dev);
	int error;

	error = uart_bus_detach(dev);
	if (error != 0)
		return (error);
	if (rp1uartClockOn[unit]) {
		rp1ClockDisable(dev, RP1_CLK_UART);
		rp1uartClockOn[unit] = false;
	}
	return (0);
}

static device_method_t rp1uartMethods[] = {
	DEVMETHOD(device_probe,		rp1uartProbe),
	DEVMETHOD(device_attach,	rp1uartAttach),
	DEVMETHOD(device_detach,	rp1uartDetach),
	DEVMETHOD(device_resume,	uart_bus_resume),

	DEVMETHOD_END
};

/* Class "uart", as every uart(4) front-end names its driver. */
static driver_t rp1uartDriver = {
	uart_driver_name,
	rp1uartMethods,
	sizeof(struct uart_softc),
};

DRIVER_MODULE(rp1uart, rp1, rp1uartDriver, NULL, NULL);
MODULE_DEPEND(rp1uart, rp1, RP1_BUS_VERSION, RP1_BUS_VERSION,
    RP1_BUS_VERSION);
MODULE_VERSION(rp1uart, 1);
