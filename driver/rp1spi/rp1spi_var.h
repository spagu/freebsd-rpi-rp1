/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * State shared by rp1spi.c (newbus, clock, sysctls) and rp1spi_xfer.c
 * (spibus_transfer and the interrupt).  Kernel only; needs <sys/bus.h>,
 * <sys/mutex.h>, <sys/sysctl.h> and <dev/spibus/spi.h> first.
 */

#ifndef _RP1SPI_VAR_H_
#define	_RP1SPI_VAR_H_

#include "rp1spi_logic.h"

/* The register window must reach the end of the data register window. */
#define	RP1SPI_MIN_SIZE		0x100

struct rp1spiSoftc {
	device_t		dev;
	device_t		busdev;		/* spibus child */
	struct mtx		mtx;		/* the controller and xfer state */
	struct resource		*mem;
	struct resource		*irqRes;	/* RP1 vector of this SPI */
	void			*intrCookie;
	bool			polled;		/* no interrupt: poll the FIFOs */
	uint32_t		unit;		/* SPI0..SPI8 */
	uint32_t		depth;		/* FIFO depth, frames */
	uint64_t		clkHz;		/* input clock of the divider */
	bool			clkFallback;	/* clkHz is the typical rate */
	uint32_t		rxDelay;	/* RX_SAMPLE_DLY value, under mtx */

	/* One transfer at a time; all below under mtx. */
	bool			busy;		/* a transfer owns the block */
	bool			detaching;
	bool			done;		/* all frames came back, or error */
	int			error;
	struct spi_command	*cmd;
	uint32_t		total;		/* frames of this transfer */
	uint32_t		sent;
	uint32_t		got;

	/* Counters for the sysctls. */
	uint64_t		transfers;
	uint64_t		failures;
	uint64_t		timeouts;

	bool			sysctlReady;
	struct sysctl_ctx_list	sysctlCtx;	/* freed first in detach */
};

/* Newbus-independent hardware steps and spibus_transfer, rp1spi_xfer.c. */
int	rp1spiTransfer(device_t dev, device_t child, struct spi_command *cmd);
void	rp1spiIntr(void *arg);
void	rp1spiHwQuiesce(struct rp1spiSoftc *sc);
uint32_t	rp1spiProbeDepth(struct rp1spiSoftc *sc);

#define	RP1SPI_READ(sc, off)		bus_read_4((sc)->mem, (off))
#define	RP1SPI_WRITE(sc, off, val)	bus_write_4((sc)->mem, (off), (val))

#endif /* _RP1SPI_VAR_H_ */
