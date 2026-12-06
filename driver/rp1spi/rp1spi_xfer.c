/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * spibus_transfer for rp1spi and the interrupt that feeds it.
 *
 * A transfer is one stream of frames: the command bytes, then the data
 * bytes, 8 bits each; the receive side fills rx_cmd and rx_data the same
 * way (spibus convention: rx and tx sizes are equal).  One transfer owns
 * the controller at a time (sc->busy, under sc->mtx; others sleep).  The
 * block is programmed disabled, SER selects the chip, SSIENR enables, and
 * the first frame written to DR starts the clock.  The FIFOs are fed from
 * rp1spiPump(), from the interrupt (TX at or below half, RX above a
 * threshold that never stalls the last frames) or, when no interrupt is
 * set up or the caller says SPI_FLAG_NO_SLEEP, from a polling loop.
 * Every frame sent comes back, so at most `depth` frames are out at a
 * time: the receive FIFO cannot overflow.  How many to write is
 * rp1spiTxBudget() (rp1spi_logic.c).
 *
 * Not supported, refused with an errno: SPI_FLAG_KEEP_CS (the block
 * drops ss_n when it is disabled) and SPIBUS_CS_HIGH (ss_n is active
 * low).  The chip-select delay ivar is not used.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/limits.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/bus.h>

#include <dev/spibus/spi.h>
#include <dev/spibus/spibusvar.h>

#include "rp1_bus.h"
#include "rp1spi_reg.h"
#include "rp1spi_var.h"

/* How long BUSY may stay set after the last frame came back, in us. */
#define	RP1SPI_IDLE_US		1000

void
rp1spiHwQuiesce(struct rp1spiSoftc *sc)
{

	RP1SPI_WRITE(sc, RP1SPI_IMR, 0);
	RP1SPI_WRITE(sc, RP1SPI_SER, 0);
	RP1SPI_WRITE(sc, RP1SPI_SSIENR, 0);
	/* Back to the reset value; rp1spiStart() sets the delay again. */
	RP1SPI_WRITE(sc, RP1SPI_RX_SAMPLE_DLY, 0);
	(void)RP1SPI_READ(sc, RP1SPI_ICR);
}

/*
 * FIFO depth: the threshold registers hold only as many bits as the FIFO
 * needs, so the first value that does not read back as written is the
 * depth.  [U]; rp1spiDepth() falls back to a safe size for an odd result.
 * The block is disabled.
 */
uint32_t
rp1spiProbeDepth(struct rp1spiSoftc *sc)
{
	uint32_t i, probed = 0;

	for (i = 1; i <= RP1SPI_FIFO_MAX; i++) {
		RP1SPI_WRITE(sc, RP1SPI_TXFTLR, i);
		if (RP1SPI_READ(sc, RP1SPI_TXFTLR) != i) {
			probed = i;
			break;
		}
	}
	RP1SPI_WRITE(sc, RP1SPI_TXFTLR, 0);
	return (rp1spiDepth(probed));
}

static uint8_t
rp1spiTxByte(const struct rp1spiSoftc *sc, uint32_t idx)
{
	const uint8_t *p;
	uint32_t off;

	p = rp1spiLocate(sc->cmd->tx_cmd_sz, idx, &off) ? sc->cmd->tx_data :
	    sc->cmd->tx_cmd;
	return (p == NULL ? 0 : p[off]);
}

static void
rp1spiRxStore(const struct rp1spiSoftc *sc, uint32_t idx, uint8_t v)
{
	uint8_t *p;
	uint32_t off;

	p = rp1spiLocate(sc->cmd->rx_cmd_sz, idx, &off) ? sc->cmd->rx_data :
	    sc->cmd->rx_cmd;
	if (p != NULL)
		p[off] = v;
}

/*
 * Take what the receive FIFO holds, then give the transmit FIFO what the
 * accounting allows; with useIntr also set the receive threshold and the
 * mask for what is left.  sc->mtx held.
 */
static void
rp1spiPump(struct rp1spiSoftc *sc, bool useIntr)
{
	uint32_t n, i;

	n = RP1SPI_READ(sc, RP1SPI_RXFLR);
	if (n > sc->total - sc->got)
		n = sc->total - sc->got;
	for (i = 0; i < n; i++)
		rp1spiRxStore(sc, sc->got++, RP1SPI_READ(sc, RP1SPI_DR));
	n = rp1spiTxBudget(sc->depth, RP1SPI_READ(sc, RP1SPI_TXFLR),
	    sc->sent, sc->got, sc->total);
	for (i = 0; i < n; i++, sc->sent++)
		RP1SPI_WRITE(sc, RP1SPI_DR, rp1spiTxByte(sc, sc->sent));
	if (useIntr) {
		RP1SPI_WRITE(sc, RP1SPI_RXFTLR,
		    rp1spiRxThreshold(sc->depth, sc->sent - sc->got));
		RP1SPI_WRITE(sc, RP1SPI_IMR, rp1spiImr(sc->sent, sc->total));
	}
}

/* The interrupt: ithread handler, takes the lock. */
void
rp1spiIntr(void *arg)
{
	struct rp1spiSoftc *sc = arg;
	uint32_t isr;

	mtx_lock(&sc->mtx);
	isr = RP1SPI_READ(sc, RP1SPI_ISR);
	if (isr == 0) {
		mtx_unlock(&sc->mtx);
		return;
	}
	if (!sc->busy || sc->done) {
		/* Nobody waits for it: silence the source. */
		RP1SPI_WRITE(sc, RP1SPI_IMR, 0);
		(void)RP1SPI_READ(sc, RP1SPI_ICR);
		mtx_unlock(&sc->mtx);
		return;
	}
	if ((isr & RP1SPI_INT_ERRORS) != 0) {
		sc->error = EIO;
		sc->done = true;
	} else {
		rp1spiPump(sc, true);
		sc->done = (sc->got == sc->total);
	}
	if (sc->done) {
		RP1SPI_WRITE(sc, RP1SPI_IMR, 0);
		wakeup(sc);
	}
	mtx_unlock(&sc->mtx);
}

/* Program the block for one transfer and start it.  sc->mtx held. */
static void
rp1spiStart(struct rp1spiSoftc *sc, uint32_t ctrlr0, uint32_t div,
    uint32_t csMask, bool useIntr)
{

	RP1SPI_WRITE(sc, RP1SPI_SSIENR, 0);
	RP1SPI_WRITE(sc, RP1SPI_IMR, 0);
	RP1SPI_WRITE(sc, RP1SPI_CTRLR0, ctrlr0);
	RP1SPI_WRITE(sc, RP1SPI_BAUDR, div);
	RP1SPI_WRITE(sc, RP1SPI_RX_SAMPLE_DLY, sc->rxDelay);
	RP1SPI_WRITE(sc, RP1SPI_TXFTLR, rp1spiTxThreshold(sc->depth));
	RP1SPI_WRITE(sc, RP1SPI_RXFTLR, 0);
	RP1SPI_WRITE(sc, RP1SPI_SER, csMask);
	(void)RP1SPI_READ(sc, RP1SPI_ICR);
	RP1SPI_WRITE(sc, RP1SPI_SSIENR, 1);
	/* The first frame written starts the clock. */
	rp1spiPump(sc, useIntr);
}

/* Wait for the last frame by polling; ETIMEDOUT after `limit` ticks. */
static int
rp1spiPollDone(struct rp1spiSoftc *sc, int limit)
{
	int start = ticks;

	for (;;) {
		rp1spiPump(sc, false);
		if (sc->got == sc->total)
			return (0);
		if (ticks - start > limit)
			return (ETIMEDOUT);
		DELAY(5);
	}
}

/*
 * Wait for the interrupt handler; ETIMEDOUT after `limit` ticks.  Every
 * hz / 100 ticks without an interrupt the FIFOs are served here anyway: a
 * safety net for a missed interrupt (C1 is unverified) and for a receive
 * threshold the block ignores while enabled [U], which would leave the
 * last frames unannounced.
 */
static int
rp1spiSleepDone(struct rp1spiSoftc *sc, int limit)
{
	int start = ticks, slice = MAX(1, hz / 100);

	while (!sc->done) {
		if (mtx_sleep(sc, &sc->mtx, 0, "rp1spix", slice) !=
		    EWOULDBLOCK || sc->done)
			continue;
		rp1spiPump(sc, true);
		sc->done = (sc->got == sc->total);
		if (!sc->done && ticks - start > limit)
			return (ETIMEDOUT);
	}
	return (sc->error);
}

/* Stop the block after a transfer, whatever way it ended.  mtx held. */
static void
rp1spiFinish(struct rp1spiSoftc *sc)
{
	int i;

	for (i = 0; i < RP1SPI_IDLE_US &&
	    (RP1SPI_READ(sc, RP1SPI_SR) & RP1SPI_SR_BUSY) != 0; i++)
		DELAY(1);
	rp1spiHwQuiesce(sc);
}

/*
 * Own the controller; sleeps while another transfer runs, or with
 * noSleep (SPI_FLAG_NO_SLEEP: the caller may be an ithread) says EBUSY.
 */
static int
rp1spiAcquire(struct rp1spiSoftc *sc, bool noSleep)
{

	mtx_assert(&sc->mtx, MA_OWNED);
	while (sc->busy && !sc->detaching) {
		if (noSleep)
			return (EBUSY);
		mtx_sleep(sc, &sc->mtx, 0, "rp1spib", 0);
	}
	if (sc->detaching)
		return (ENXIO);
	sc->busy = true;
	return (0);
}

static void
rp1spiRelease(struct rp1spiSoftc *sc)
{

	sc->busy = false;
	sc->cmd = NULL;
	wakeup(sc);
}

/* The child's chip select, mode and clock, checked into register values. */
static int
rp1spiChildSetup(struct rp1spiSoftc *sc, device_t child, uint32_t *ctrlr0,
    uint32_t *div, uint32_t *csMask, uint32_t *actualHz)
{
	uint32_t cs, mode, clock;
	int error;

	if ((error = spibus_get_cs(child, &cs)) != 0 ||
	    (error = spibus_get_mode(child, &mode)) != 0 ||
	    (error = spibus_get_clock(child, &clock)) != 0)
		return (error);
	if (clock == 0)
		clock = RP1SPI_DEFAULT_HZ;
	if (rp1spiCsMask(sc->unit, cs, csMask) != 0 ||
	    rp1spiCtrlr0(mode, ctrlr0) != 0 ||
	    rp1spiDivider(sc->clkHz, clock, div, actualHz) != 0)
		return (EINVAL);
	return (0);
}

int
rp1spiTransfer(device_t dev, device_t child, struct spi_command *cmd)
{
	struct rp1spiSoftc *sc = device_get_softc(dev);
	uint32_t ctrlr0, div, csMask, actualHz, ms;
	bool useIntr;
	int error, limit;

	if ((cmd->flags & SPI_FLAG_KEEP_CS) != 0)
		return (EOPNOTSUPP);
	if (rp1spiCheckSizes(cmd->tx_cmd_sz, cmd->rx_cmd_sz,
	    cmd->tx_data_sz, cmd->rx_data_sz) != 0)
		return (EINVAL);
	error = rp1spiChildSetup(sc, child, &ctrlr0, &div, &csMask,
	    &actualHz);
	if (error != 0)
		return (error);

	mtx_lock(&sc->mtx);
	error = rp1spiAcquire(sc, (cmd->flags & SPI_FLAG_NO_SLEEP) != 0);
	if (error != 0) {
		mtx_unlock(&sc->mtx);
		return (error);
	}
	sc->cmd = cmd;
	sc->total = cmd->tx_cmd_sz + cmd->tx_data_sz;
	sc->sent = sc->got = 0;
	sc->done = false;
	sc->error = 0;
	useIntr = !sc->polled && (cmd->flags & SPI_FLAG_NO_SLEEP) == 0;
	ms = rp1spiTimeoutMs(sc->total, actualHz);
	limit = (int)MIN((uint64_t)ms * hz / 1000 + 1, INT_MAX);

	rp1spiStart(sc, ctrlr0, div, csMask, useIntr);
	error = useIntr ? rp1spiSleepDone(sc, limit) :
	    rp1spiPollDone(sc, limit);
	rp1spiFinish(sc);

	sc->transfers++;
	if (error == ETIMEDOUT)
		sc->timeouts++;
	if (error != 0)
		sc->failures++;
	rp1spiRelease(sc);
	mtx_unlock(&sc->mtx);
	return (error);
}
