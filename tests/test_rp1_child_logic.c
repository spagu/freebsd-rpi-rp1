/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rp1/rp1_child_logic.c and the child contract. */

#include <string.h>

#include "check.h"
#include "rp1_bus.h"
#include "rp1_child_logic.h"
#include "rp1_intr_logic.h"
#include "rp1_logic.h"
#include "rp1_reg.h"

#define	MAX_SLOTS	64

/* Every slot of every entry, in table order. */
static unsigned int
slotsOf(uint32_t *slot, int *rid, unsigned int max)
{
	const struct rp1ChildDesc *d;
	unsigned int i, n = 0, r, s;

	for (i = 0; (d = rp1ChildDescGet(i)) != NULL; i++) {
		for (r = 0; r < d->runCount; r++) {
			for (s = 0; s < d->run[r].slots && n < max; s++) {
				slot[n] = d->run[r].off + s * RP1_SLOT_SIZE;
				rid[n++] = d->run[r].rid + s;
			}
		}
	}
	return (n);
}

static unsigned int
countOf(const char *name)
{
	const struct rp1ChildDesc *d;
	unsigned int i, n = 0;

	for (i = 0; (d = rp1ChildDescGet(i)) != NULL; i++)
		n += strcmp(d->name, name) == 0;
	return (n);
}

static const struct rp1ChildDesc *
find(const char *name, uint32_t unit)
{
	const struct rp1ChildDesc *d;
	unsigned int i;

	for (i = 0; (d = rp1ChildDescGet(i)) != NULL; i++) {
		if (strcmp(d->name, name) == 0 && d->unit == unit)
			return (d);
	}
	return (NULL);
}

static void
testCounts(void)
{

	CHECK(rp1ChildDescCount() == 1 + 1 + RP1_PWM_COUNT + RP1_IIC_COUNT +
	    RP1_SPI_COUNT + RP1_UART_COUNT);
	CHECK(rp1ChildDescGet(rp1ChildDescCount()) == NULL);
	CHECK(countOf(RP1_CHILD_GPIO) == 1);
	CHECK(countOf(RP1_CHILD_ETH) == 1);
	CHECK(countOf(RP1_CHILD_PWM) == RP1_PWM_COUNT);
	CHECK(countOf(RP1_CHILD_IIC) == RP1_IIC_COUNT);
	CHECK(countOf(RP1_CHILD_SPI) == RP1_SPI_COUNT);
	CHECK(countOf(RP1_CHILD_UART) == RP1_UART_COUNT);
}

/* Slots inside the window, off USB, off rp1's own blocks, no overlap. */
static void
testSlots(void)
{
	uint32_t slot[MAX_SLOTS];
	int rid[MAX_SLOTS];
	unsigned int i, j, n;

	n = slotsOf(slot, rid, MAX_SLOTS);
	CHECK(n == RP1_GPIO_RID_COUNT + 2 + RP1_PWM_COUNT + RP1_IIC_COUNT +
	    RP1_SPI_COUNT + RP1_UART_COUNT);
	for (i = 0; i < n; i++) {
		CHECK(rp1RangeAllowed(slot[i], RP1_SLOT_SIZE));
		CHECK(slot[i] % RP1_SLOT_SIZE == 0);
		CHECK(slot[i] != RP1_SYSINFO_OFF);
		CHECK(slot[i] != RP1_CLOCKS_OFF);
		CHECK(slot[i] != RP1_PCIE_OFF);
		for (j = i + 1; j < n; j++)
			CHECK(slot[i] != slot[j]);
	}
}

static void
testEntries(void)
{
	const struct rp1ChildDesc *d;
	unsigned int i, j, u;

	for (i = 0; (d = rp1ChildDescGet(i)) != NULL; i++) {
		/* Vectors a child may have, one child each. */
		CHECK(rp1IntrVectorUsable(d->vector));
		for (j = i + 1; rp1ChildDescGet(j) != NULL; j++)
			CHECK(rp1ChildDescGet(j)->vector != d->vector);
		CHECK(d->runCount >= 1 && d->runCount <= RP1_CHILD_RUNS);
	}

	/* GPIO: the rids of rp1_bus.h, bank 0 vector. */
	d = find(RP1_CHILD_GPIO, 0);
	CHECK(d != NULL && d->vector == RP1_INT_IO_BANK0 && d->runCount == 3);
	CHECK(d->run[0].off == 0x0d0000 && d->run[0].rid == RP1_GPIO_RID_CTRL);
	CHECK(d->run[1].off == 0x0e0000 && d->run[1].rid == RP1_GPIO_RID_RIO);
	CHECK(d->run[2].off == 0x0f0000 && d->run[2].rid == RP1_GPIO_RID_PADS);

	/* Ethernet: MAC 0x100000 at rid 0, eth_cfg 0x104000 at rid 1. */
	d = find(RP1_CHILD_ETH, 0);
	CHECK(d != NULL && d->vector == 6 && d->run[0].off == 0x100000);
	CHECK(d->run[0].slots == 2 && d->run[0].rid == RP1_ETH_RID_MAC);
	CHECK(RP1_ETH_RID_CFG == RP1_ETH_RID_MAC + 1);

	/* Offsets and vectors of DS Table 2 and Rp1.h, spot checks. */
	d = find(RP1_CHILD_PWM, 0);
	CHECK(d->run[0].off == 0x098000 && d->vector == 5 && d->flags == 0);
	d = find(RP1_CHILD_PWM, 1);
	CHECK(d->run[0].off == 0x09c000 && d->vector == 41);
	CHECK(d->flags == RP1_CHILDF_PWM1);
	for (u = 0; u < RP1_IIC_COUNT; u++) {
		d = find(RP1_CHILD_IIC, u);
		CHECK(d->run[0].off == 0x070000 + u * 0x4000);
		CHECK(d->vector == (int)(7 + u));
	}
	CHECK(find(RP1_CHILD_SPI, 0)->vector == 19);
	CHECK(find(RP1_CHILD_SPI, 5)->vector == 24);
	CHECK(find(RP1_CHILD_SPI, 6)->vector == 54);
	CHECK(find(RP1_CHILD_SPI, 7)->run[0].off == 0x06c000);
	CHECK(find(RP1_CHILD_SPI, 8)->vector == 56);
	CHECK(find(RP1_CHILD_SPI, 8)->run[0].off == 0x04c000);
	CHECK(find(RP1_CHILD_UART, 0)->vector == 25);
	CHECK(find(RP1_CHILD_UART, 1)->vector == 42);
	CHECK(find(RP1_CHILD_UART, 5)->vector == 46);
	CHECK(find(RP1_CHILD_UART, 5)->run[0].off == 0x044000);
	CHECK(find(RP1_CHILD_UART, RP1_UART_COUNT) == NULL);
}

static void
testWanted(void)
{
	const struct rp1ChildDesc *pwm0, *pwm1;

	pwm0 = find(RP1_CHILD_PWM, 0);
	pwm1 = find(RP1_CHILD_PWM, 1);
	CHECK(rp1ChildWanted(pwm0, false) && rp1ChildWanted(pwm0, true));
	CHECK(!rp1ChildWanted(pwm1, false) && rp1ChildWanted(pwm1, true));
}

int
main(void)
{

	testCounts();
	testSlots();
	testEntries();
	testWanted();
	return (CHECK_DONE("test_rp1_child_logic"));
}
