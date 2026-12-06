/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Kernel-independent parts of rp1spi; see rp1spi_logic.h. */

#include "rp1_bus.h"
#include "rp1spi_logic.h"
#include "rp1spi_reg.h"

/* Chip-select counts by instance, datasheet 3.6.1; 0 for the slaves. */
static const uint8_t rp1spiCs[RP1_SPI_COUNT] = {
	4, 3, 2, 2, 0, 2, 3, 0, 2
};

bool
rp1spiIsMaster(uint32_t unit)
{

	return (unit < RP1_SPI_COUNT && rp1spiCs[unit] != 0);
}

uint32_t
rp1spiCsCount(uint32_t unit)
{

	return (unit < RP1_SPI_COUNT ? rp1spiCs[unit] : 0);
}

int
rp1spiCsMask(uint32_t unit, uint32_t csWord, uint32_t *mask)
{

	if ((csWord & RP1SPI_CS_HIGH) != 0 || csWord >= rp1spiCsCount(unit))
		return (-1);
	*mask = 1u << csWord;
	return (0);
}

int
rp1spiDivider(uint64_t clkHz, uint32_t wantHz, uint32_t *div,
    uint32_t *actualHz)
{
	uint64_t d;

	if (wantHz == 0)
		return (-1);
	d = (clkHz + wantHz - 1) / wantHz;	/* round up: never too fast */
	if (d < 2)
		d = 2;
	d = (d + 1) & ~(uint64_t)1;		/* even */
	*div = d > RP1SPI_BAUDR_MAX ? RP1SPI_BAUDR_MAX : (uint32_t)d;
	*actualHz = (uint32_t)(clkHz / *div);
	return (d > RP1SPI_BAUDR_MAX ? -1 : 0);
}

int
rp1spiCtrlr0(uint32_t mode, uint32_t *ctrlr0)
{
	uint32_t v;

	if (mode > 3)
		return (-1);
	v = (RP1SPI_FRAME_BITS - 1) & RP1SPI_CTRLR0_DFS_MASK;
	v |= (uint32_t)(RP1SPI_FRAME_BITS - 1) << RP1SPI_CTRLR0_DFS32_SHIFT;
	if ((mode & 1) != 0)
		v |= RP1SPI_CTRLR0_SCPH;
	if ((mode & 2) != 0)
		v |= RP1SPI_CTRLR0_SCPOL;
	/* TMOD 0 and SSTE 0: transmit and receive, ss_n held low. */
	*ctrlr0 = v;
	return (0);
}

uint32_t
rp1spiDepth(uint32_t probed)
{

	if (probed < RP1SPI_FIFO_MIN || probed > RP1SPI_FIFO_MAX)
		return (RP1SPI_FIFO_DEFAULT);
	return (probed);
}

uint32_t
rp1spiTxBudget(uint32_t depth, uint32_t txLevel, uint32_t sent, uint32_t got,
    uint32_t total)
{
	uint32_t inFlight = sent - got, room, left;

	if (inFlight >= depth || txLevel >= depth)
		return (0);
	room = depth - txLevel;
	if (depth - inFlight < room)
		room = depth - inFlight;
	left = total - sent;
	return (left < room ? left : room);
}

uint32_t
rp1spiTxThreshold(uint32_t depth)
{

	return (depth / 2);
}

uint32_t
rp1spiRxThreshold(uint32_t depth, uint32_t outstanding)
{
	uint32_t n = depth / 2;

	if (outstanding < n)
		n = outstanding;
	return (n == 0 ? 0 : n - 1);
}

uint32_t
rp1spiImr(uint32_t sent, uint32_t total)
{
	uint32_t imr = RP1SPI_INT_RXF | RP1SPI_INT_ERRORS;

	if (sent < total)
		imr |= RP1SPI_INT_TXE;
	return (imr);
}

bool
rp1spiLocate(uint32_t cmdSz, uint32_t idx, uint32_t *off)
{

	if (idx < cmdSz) {
		*off = idx;
		return (false);
	}
	*off = idx - cmdSz;
	return (true);
}

int
rp1spiCheckSizes(uint32_t txCmd, uint32_t rxCmd, uint32_t txData,
    uint32_t rxData)
{

	if (txCmd != rxCmd || txData != rxData)
		return (-1);
	/* The frame count, command plus data, is kept in 32 bits. */
	if ((uint64_t)txCmd + txData == 0 ||
	    (uint64_t)txCmd + txData > 0xffffffffu)
		return (-1);
	return (0);
}

int
rp1spiRxDelay(uint32_t cycles, uint32_t *reg)
{

	if (cycles > RP1SPI_RX_SAMPLE_DLY_MAX)
		return (-1);
	*reg = cycles;
	return (0);
}

uint32_t
rp1spiTimeoutMs(uint32_t total, uint32_t actualHz)
{
	uint64_t bits = (uint64_t)total * RP1SPI_FRAME_BITS;
	uint64_t ms = actualHz == 0 ? 0 : (bits * 1000 + actualHz - 1) /
	    actualHz;

	ms = ms * 2 + 100;
	return (ms > 0xffffffffu ? 0xffffffffu : (uint32_t)ms);
}
