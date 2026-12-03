/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rp1/rp1_logic.c. */

#include "check.h"
#include "rp1_bus.h"
#include "rp1_logic.h"
#include "rp1_reg.h"

static void
testChipId(void)
{

	CHECK(rp1ChipIdValid(0x20001927));
	CHECK(!rp1ChipIdValid(0));
	CHECK(!rp1ChipIdValid(0x20001926));
}

static void
testBase(void)
{

	CHECK(rp1BaseValid(0x1f00000000ULL));
	CHECK(!rp1BaseValid(0));
	CHECK(!rp1BaseValid(0x1f00001000ULL));		/* not slot aligned */
	/* The highest base whose window still fits, and the next slot. */
	CHECK(rp1BaseValid(0xffffffffffbec000ULL));
	CHECK(!rp1BaseValid(0xffffffffffbf0000ULL));
}

static void
testRange(void)
{

	CHECK(rp1RangeAllowed(RP1_SYSINFO_OFF, RP1_SYSINFO_SIZE));
	/* The last slot below the USB controllers, the first above. */
	CHECK(rp1RangeAllowed(0x1fc000, RP1_SLOT_SIZE));
	CHECK(rp1RangeAllowed(0x400000, RP1_SLOT_SIZE));
	CHECK(!rp1RangeAllowed(0x1fc000, RP1_SLOT_SIZE + 1));
	CHECK(!rp1RangeAllowed(0x200000, RP1_SLOT_SIZE));
	CHECK(!rp1RangeAllowed(0x3fc000, RP1_SLOT_SIZE));
	CHECK(!rp1RangeAllowed(0x100000, 0x400000));	/* spans xHCI */
	CHECK(!rp1RangeAllowed(0, 0));
	CHECK(!rp1RangeAllowed(RP1_WINDOW_SIZE, 4));
	CHECK(!rp1RangeAllowed(0x40c000, RP1_SLOT_SIZE + 4));
	CHECK(!rp1RangeAllowed(4, 0xfffffffcu));	/* would wrap */
}

/* Every gpio child range of the contract is allowed. */
static void
testGpioRanges(void)
{
	int b;

	for (b = 0; b < RP1_GPIO_BANKS; b++) {
		CHECK(rp1RangeAllowed(RP1_IO_BANK0_OFF + b * RP1_SLOT_SIZE,
		    RP1_SLOT_SIZE));
		CHECK(rp1RangeAllowed(RP1_SYS_RIO0_OFF + b * RP1_SLOT_SIZE,
		    RP1_SLOT_SIZE));
		CHECK(rp1RangeAllowed(RP1_PADS_BANK0_OFF + b * RP1_SLOT_SIZE,
		    RP1_SLOT_SIZE));
	}
	CHECK(RP1_GPIO_RID_COUNT == 3 * RP1_GPIO_BANKS);
}

int
main(void)
{

	testChipId();
	testBase();
	testRange();
	testGpioRanges();
	return (CHECK_DONE("test_rp1_logic"));
}
