/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The parts of rp1spi that need no kernel: which instances are masters,
 * chip-select and mode checks, the baud divider, CTRLR0, FIFO accounting
 * and the transfer timeout.  Built into the module and into the host
 * tests (tests/test_rp1spi_logic.c).  Functions that can refuse return 0
 * or -1; the module turns -1 into EINVAL.
 */

#ifndef _RP1SPI_LOGIC_H_
#define	_RP1SPI_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

/* The chip-select flag of spibus(4): SPIBUS_CS_HIGH in spibusvar.h. */
#define	RP1SPI_CS_HIGH		(1u << 31)

/* clk_sys typical rate (datasheet 2.5.5) [R]; on this board [U]. */
#define	RP1SPI_CLK_SYS_HZ	200000000u

/* Frame size of this driver: 8 bits. */
#define	RP1SPI_FRAME_BITS	8

/* FIFO depth: probed at attach, clamped to this range, else the default. */
#define	RP1SPI_FIFO_MIN		2
#define	RP1SPI_FIFO_MAX		256
#define	RP1SPI_FIFO_DEFAULT	8	/* the smallest the IP allows is 2; 8 is safe */

/* Clock to use when the child states none. */
#define	RP1SPI_DEFAULT_HZ	1000000u

/* True for the master instances (SPI4 and SPI7 are slaves). */
bool		rp1spiIsMaster(uint32_t unit);

/* Chip-select lines of a master instance (datasheet 3.6.1); 0 otherwise. */
uint32_t	rp1spiCsCount(uint32_t unit);

/*
 * SER mask for the child's chip-select word.  -1 for the high-active
 * flag (the controller's ss_n is active low) or a line the instance does
 * not have.
 */
int		rp1spiCsMask(uint32_t unit, uint32_t csWord, uint32_t *mask);

/*
 * BAUDR for the highest rate not above wantHz: an even divider of clkHz,
 * at least 2.  -1 for wantHz 0 or a rate below clkHz / 65534 (the
 * divider is clamped to the maximum then, and *actualHz says what the
 * line would run at).
 */
int		rp1spiDivider(uint64_t clkHz, uint32_t wantHz, uint32_t *div,
		    uint32_t *actualHz);

/* CTRLR0 for SPI mode 0-3, 8-bit frames, transmit and receive. */
int		rp1spiCtrlr0(uint32_t mode, uint32_t *ctrlr0);

/* FIFO depth from the probe result: probed if sensible, else default. */
uint32_t	rp1spiDepth(uint32_t probed);

/*
 * FIFO accounting.  total frames are to go; sent are in the transmit
 * FIFO or gone, got are taken out of the receive FIFO.  Every frame sent
 * comes back, so sent - got frames sit in the two FIFOs and the receive
 * FIFO overflows if more than depth are out.
 */

/* Frames the driver may write now, given the transmit FIFO level. */
uint32_t	rp1spiTxBudget(uint32_t depth, uint32_t txLevel, uint32_t sent,
		    uint32_t got, uint32_t total);

/* TXFTLR: interrupt when the transmit FIFO is at or below this. */
uint32_t	rp1spiTxThreshold(uint32_t depth);

/* RXFTLR: interrupt when the receive level is above this, never stalls. */
uint32_t	rp1spiRxThreshold(uint32_t depth, uint32_t outstanding);

/* IMR for a transfer in progress: the TX interrupt only while frames wait. */
uint32_t	rp1spiImr(uint32_t sent, uint32_t total);

/*
 * Frame idx of a transfer made of cmdSz command bytes and then data:
 * returns true when it is in the data part, *off is its offset in that
 * part.
 */
bool		rp1spiLocate(uint32_t cmdSz, uint32_t idx, uint32_t *off);

/*
 * spibus_transfer sizes: command and data have equal tx and rx sizes,
 * not all zero, and their frames together fit 32 bits.  0 or -1.
 */
int		rp1spiCheckSizes(uint32_t txCmd, uint32_t rxCmd,
		    uint32_t txData, uint32_t rxData);

/*
 * RX_SAMPLE_DLY for a delay of `cycles` clk_sys cycles: how long after
 * its own sampling edge the controller samples MISO.  -1 above the
 * field's maximum.
 */
int		rp1spiRxDelay(uint32_t cycles, uint32_t *reg);

/* Milliseconds to wait for total frames at actualHz: twice the line time + 100. */
uint32_t	rp1spiTimeoutMs(uint32_t total, uint32_t actualHz);

#endif /* _RP1SPI_LOGIC_H_ */
