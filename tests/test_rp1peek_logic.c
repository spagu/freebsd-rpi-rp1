/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for tools/rp1peek/rp1peek_logic.c. */

#include <string.h>

#include "check.h"
#include "rp1_reg.h"
#include "rp1peek_logic.h"

static void
testTable(void)
{
	int i;

	CHECK(rp1PeekRangeCount == 16);
	CHECK(strcmp(rp1PeekRanges[0].name, "sysinfo") == 0);
	CHECK(rp1PeekRanges[0].off == RP1_SYSINFO_OFF);
	for (i = 0; i < rp1PeekRangeCount; i++)
		CHECK(rp1PeekRangeValid(&rp1PeekRanges[i]));
	/* The vector registers end with INTSTATH. */
	CHECK(rp1PeekRanges[15].off + rp1PeekRanges[15].len ==
	    RP1_PCIE_OFF + RP1_INTSTATH + 4);
}

static void
testValid(void)
{
	struct rp1PeekRange r = { "x", 0x18000, 4 };

	CHECK(rp1PeekRangeValid(&r));
	r.len = 0;
	CHECK(!rp1PeekRangeValid(&r));
	r.len = RP1PEEK_LEN_MAX + 4;
	CHECK(!rp1PeekRangeValid(&r));
	r.len = RP1PEEK_LEN_MAX;
	CHECK(rp1PeekRangeValid(&r));
	r.len = 6;
	CHECK(!rp1PeekRangeValid(&r));
	r.len = 4;
	r.off = 0x18002;
	CHECK(!rp1PeekRangeValid(&r));
	/* Last word below the USB controllers, first inside, first above. */
	r.off = RP1_XHCI_START - 4;
	CHECK(rp1PeekRangeValid(&r));
	r.len = 8;
	CHECK(!rp1PeekRangeValid(&r));
	r.off = RP1_XHCI_END + 1;
	CHECK(rp1PeekRangeValid(&r));
	/* The end of the window. */
	r.off = RP1_WINDOW_SIZE - 8;
	CHECK(rp1PeekRangeValid(&r));
	r.off = RP1_WINDOW_SIZE - 4;
	CHECK(!rp1PeekRangeValid(&r));
}

static void
testFormat(void)
{
	uint32_t w[4] = { 0x20001927, 0, 0xdeadbeef, 1 };
	char buf[RP1PEEK_LINE_MAX];

	CHECK(rp1PeekFormat(buf, sizeof(buf), 0x108008, w, 4) == 46);
	CHECK(strcmp(buf,
	    "0x108008: 20001927 00000000 deadbeef 00000001\n") == 0);
	CHECK(rp1PeekFormat(buf, sizeof(buf), 0, w, 1) == 19);
	CHECK(strcmp(buf, "0x000000: 20001927\n") == 0);
	CHECK(rp1PeekFormat(buf, sizeof(buf), 0, w, 0) == -1);
	CHECK(rp1PeekFormat(buf, sizeof(buf), 0, w, 5) == -1);
	/* Too small for the offset, for a word, for the newline. */
	CHECK(rp1PeekFormat(buf, 9, 0, w, 1) == -1);
	CHECK(rp1PeekFormat(buf, 15, 0, w, 1) == -1);
	CHECK(rp1PeekFormat(buf, 19, 0, w, 1) == -1);
	CHECK(rp1PeekFormat(buf, 20, 0, w, 1) == 19);
}

/* A fake register file: the word at off reads as off + 1. */
static int reads;

static uint32_t
fakeRead(void *arg, uint32_t off)
{

	(void)arg;
	reads++;
	return (off + 1);
}

static char out[512];

static void
fakeEmit(void *arg, const char *line)
{

	(void)arg;
	strcat(out, line);
}

static void
testDump(void)
{
	struct rp1PeekRange r = { "t", 0x18000, 0x18 };

	out[0] = '\0';
	reads = 0;
	CHECK(rp1PeekDump(&r, fakeRead, NULL, fakeEmit, NULL) == 0);
	CHECK(reads == 6);
	CHECK(strcmp(out, "0x018000: 00018001 00018005 00018009 0001800d\n"
	    "0x018010: 00018011 00018015\n") == 0);
	/* A refused range reads nothing. */
	r.off = RP1_XHCI_START;
	reads = 0;
	CHECK(rp1PeekDump(&r, fakeRead, NULL, fakeEmit, NULL) == -1);
	CHECK(reads == 0);
}

int
main(void)
{

	testTable();
	testValid();
	testFormat();
	testDump();
	return (CHECK_DONE("test_rp1peek_logic"));
}
