/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rp1spi/rp1spi_logic.c. */

#include "check.h"
#include "rp1_bus.h"
#include "rp1spi_logic.h"
#include "rp1spi_reg.h"

static void
testInstances(void)
{
	/* Chip selects per datasheet 3.6.1. */
	static const uint32_t cs[RP1_SPI_COUNT] = { 4, 3, 2, 2, 0, 2, 3, 0, 2 };
	uint32_t u, mask = 0;

	for (u = 0; u < RP1_SPI_COUNT; u++) {
		CHECK(rp1spiCsCount(u) == cs[u]);
		CHECK(rp1spiIsMaster(u) == (cs[u] != 0));
	}
	CHECK(!rp1spiIsMaster(4) && !rp1spiIsMaster(7));
	CHECK(!rp1spiIsMaster(RP1_SPI_COUNT) && !rp1spiIsMaster(100));
	CHECK(rp1spiCsCount(RP1_SPI_COUNT) == 0);

	CHECK(rp1spiCsMask(0, 0, &mask) == 0 && mask == 1);
	CHECK(rp1spiCsMask(0, 3, &mask) == 0 && mask == 8);
	CHECK(rp1spiCsMask(0, 4, &mask) == -1);
	CHECK(rp1spiCsMask(2, 1, &mask) == 0 && mask == 2);
	CHECK(rp1spiCsMask(2, 2, &mask) == -1);
	CHECK(rp1spiCsMask(4, 0, &mask) == -1);
	CHECK(rp1spiCsMask(0, RP1SPI_CS_HIGH | 0, &mask) == -1);
	CHECK(rp1spiCsMask(0, RP1SPI_CS_HIGH | 1, &mask) == -1);
}

static void
testDivider(void)
{
	uint32_t div = 0, actual = 0;

	/* 200 MHz: 1 MHz is divider 200, exact. */
	CHECK(rp1spiDivider(200000000, 1000000, &div, &actual) == 0);
	CHECK(div == 200 && actual == 1000000);
	/* At and above the maximum rate: 2, 100 MHz. */
	CHECK(rp1spiDivider(200000000, 150000000, &div, &actual) == 0);
	CHECK(div == 2 && actual == 100000000);
	CHECK(rp1spiDivider(200000000, 100000000, &div, &actual) == 0);
	CHECK(div == 2);
	/* A clock below the request: the quotient rounds up to 1, then 2. */
	CHECK(rp1spiDivider(1000, 5000, &div, &actual) == 0);
	CHECK(div == 2 && actual == 500);
	/* Odd quotient goes up to even, never above the request. */
	CHECK(rp1spiDivider(200000000, 40000000, &div, &actual) == 0);
	CHECK(div == 6 && actual == 33333333 && actual <= 40000000);
	CHECK(rp1spiDivider(200000000, 66000000, &div, &actual) == 0);
	CHECK(div == 4 && actual == 50000000);
	/* Slow end: the last accepted request, then refusals, clamped. */
	CHECK(rp1spiDivider(200000000, 3052, &div, &actual) == 0);
	CHECK(div == 65532 && actual == 200000000 / 65532);
	CHECK(rp1spiDivider(65534000, 1000, &div, &actual) == 0);
	CHECK(div == RP1SPI_BAUDR_MAX && actual == 1000);
	CHECK(rp1spiDivider(200000000, 3051, &div, &actual) == -1);
	CHECK(div == RP1SPI_BAUDR_MAX);
	CHECK(rp1spiDivider(200000000, 1, &div, &actual) == -1);
	CHECK(rp1spiDivider(200000000, 0, &div, &actual) == -1);
	/* Another input clock. */
	CHECK(rp1spiDivider(100000000, 10000000, &div, &actual) == 0);
	CHECK(div == 10 && actual == 10000000);
}

static void
testCtrlr0(void)
{
	uint32_t v = 0;

	/* Mode 0: 8-bit frames only. */
	CHECK(rp1spiCtrlr0(0, &v) == 0);
	CHECK((v & RP1SPI_CTRLR0_DFS_MASK) == 7);
	CHECK(((v >> RP1SPI_CTRLR0_DFS32_SHIFT) & 0x1f) == 7);
	CHECK((v & (RP1SPI_CTRLR0_SCPH | RP1SPI_CTRLR0_SCPOL)) == 0);
	CHECK((v & RP1SPI_CTRLR0_SSTE) == 0);
	CHECK(((v >> RP1SPI_CTRLR0_TMOD_SHIFT) & 3) == 0);
	CHECK(rp1spiCtrlr0(1, &v) == 0 && (v & RP1SPI_CTRLR0_SCPH) != 0 &&
	    (v & RP1SPI_CTRLR0_SCPOL) == 0);
	CHECK(rp1spiCtrlr0(2, &v) == 0 && (v & RP1SPI_CTRLR0_SCPH) == 0 &&
	    (v & RP1SPI_CTRLR0_SCPOL) != 0);
	CHECK(rp1spiCtrlr0(3, &v) == 0 && (v & RP1SPI_CTRLR0_SCPH) != 0 &&
	    (v & RP1SPI_CTRLR0_SCPOL) != 0);
	CHECK(rp1spiCtrlr0(4, &v) == -1);
	CHECK(rp1spiCtrlr0(0xffffffffu, &v) == -1);
}

static void
testDepth(void)
{
	CHECK(rp1spiDepth(32) == 32);
	CHECK(rp1spiDepth(RP1SPI_FIFO_MIN) == RP1SPI_FIFO_MIN);
	CHECK(rp1spiDepth(RP1SPI_FIFO_MAX) == RP1SPI_FIFO_MAX);
	CHECK(rp1spiDepth(0) == RP1SPI_FIFO_DEFAULT);
	CHECK(rp1spiDepth(1) == RP1SPI_FIFO_DEFAULT);
	CHECK(rp1spiDepth(RP1SPI_FIFO_MAX + 1) == RP1SPI_FIFO_DEFAULT);
}

static void
testBudget(void)
{
	/* Empty FIFOs, depth 16: a full FIFO of frames. */
	CHECK(rp1spiTxBudget(16, 0, 0, 0, 100) == 16);
	/* Less left than room. */
	CHECK(rp1spiTxBudget(16, 0, 0, 0, 5) == 5);
	CHECK(rp1spiTxBudget(16, 0, 5, 5, 5) == 0);
	/* TX level limits. */
	CHECK(rp1spiTxBudget(16, 10, 10, 0, 100) == 6);
	CHECK(rp1spiTxBudget(16, 16, 16, 0, 100) == 0);
	CHECK(rp1spiTxBudget(16, 17, 17, 0, 100) == 0);
	/* RX side limits: frames out may not exceed the depth. */
	CHECK(rp1spiTxBudget(16, 0, 20, 8, 100) == 4);
	CHECK(rp1spiTxBudget(16, 0, 24, 8, 100) == 0);
	CHECK(rp1spiTxBudget(16, 0, 30, 8, 100) == 0);
	/* RX limit tighter than TX room, and TX room tighter than RX. */
	CHECK(rp1spiTxBudget(16, 2, 12, 0, 100) == 4);
	CHECK(rp1spiTxBudget(16, 12, 14, 12, 100) == 4);
}

static void
testThresholds(void)
{
	CHECK(rp1spiTxThreshold(16) == 8);
	CHECK(rp1spiTxThreshold(2) == 1);
	/* RXF fires above the value, so level >= value + 1 = min(half, n). */
	CHECK(rp1spiRxThreshold(16, 100) == 7);
	CHECK(rp1spiRxThreshold(16, 8) == 7);
	CHECK(rp1spiRxThreshold(16, 3) == 2);
	CHECK(rp1spiRxThreshold(16, 1) == 0);
	CHECK(rp1spiRxThreshold(16, 0) == 0);
	CHECK(rp1spiRxThreshold(2, 5) == 0);
	CHECK((rp1spiImr(1, 5) & RP1SPI_INT_TXE) != 0);
	CHECK((rp1spiImr(5, 5) & RP1SPI_INT_TXE) == 0);
	CHECK((rp1spiImr(5, 5) & RP1SPI_INT_RXF) != 0);
	CHECK((rp1spiImr(0, 5) & RP1SPI_INT_ERRORS) == RP1SPI_INT_ERRORS);
}

static void
testLocate(void)
{
	uint32_t off = 99;

	CHECK(!rp1spiLocate(4, 0, &off) && off == 0);
	CHECK(!rp1spiLocate(4, 3, &off) && off == 3);
	CHECK(rp1spiLocate(4, 4, &off) && off == 0);
	CHECK(rp1spiLocate(4, 9, &off) && off == 5);
	CHECK(rp1spiLocate(0, 7, &off) && off == 7);
}

static void
testSizes(void)
{
	CHECK(rp1spiCheckSizes(4, 4, 8, 8) == 0);
	CHECK(rp1spiCheckSizes(0, 0, 8, 8) == 0);
	CHECK(rp1spiCheckSizes(4, 4, 0, 0) == 0);
	CHECK(rp1spiCheckSizes(4, 3, 8, 8) == -1);
	CHECK(rp1spiCheckSizes(4, 4, 8, 7) == -1);
	CHECK(rp1spiCheckSizes(0, 0, 0, 0) == -1);
	/* The frame count must not wrap. */
	CHECK(rp1spiCheckSizes(1, 1, 0xffffffffu, 0xffffffffu) == -1);
	CHECK(rp1spiCheckSizes(0, 0, 0xffffffffu, 0xffffffffu) == 0);
}

static void
testTimeout(void)
{
	/* 100 frames at 1 MHz: 0.8 ms line time, rounds to 1; 2 * 1 + 100. */
	CHECK(rp1spiTimeoutMs(100, 1000000) == 102);
	/* 1 frame at 1 kHz: 8 ms, 2 * 8 + 100. */
	CHECK(rp1spiTimeoutMs(1, 1000) == 116);
	CHECK(rp1spiTimeoutMs(0, 1000) == 100);
	CHECK(rp1spiTimeoutMs(10, 0) == 100);
	/* Saturates instead of wrapping. */
	CHECK(rp1spiTimeoutMs(0xffffffffu, 1) == 0xffffffffu);
}

static void
testRxDelay(void)
{
	uint32_t reg = 7;

	CHECK(rp1spiRxDelay(0, &reg) == 0 && reg == 0);
	CHECK(rp1spiRxDelay(1, &reg) == 0 && reg == 1);
	CHECK(rp1spiRxDelay(RP1SPI_RX_SAMPLE_DLY_MAX, &reg) == 0 &&
	    reg == RP1SPI_RX_SAMPLE_DLY_MAX);
	/* Out of range: refused, the old value stays. */
	CHECK(rp1spiRxDelay(RP1SPI_RX_SAMPLE_DLY_MAX + 1, &reg) == -1 &&
	    reg == RP1SPI_RX_SAMPLE_DLY_MAX);
	CHECK(rp1spiRxDelay(0xffffffffu, &reg) == -1);
}

int
main(void)
{

	testInstances();
	testDivider();
	testCtrlr0();
	testDepth();
	testBudget();
	testThresholds();
	testLocate();
	testSizes();
	testTimeout();
	testRxDelay();
	return (CHECK_DONE("rp1spi_logic"));
}
