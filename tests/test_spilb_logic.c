/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for tools/spilb/spilb_logic.c. */

#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "spilb_logic.h"

static uint32_t
countUp(void *arg)
{
	uint32_t *n = arg;

	return ((*n)++ + 0x100);	/* high bits must be cut off */
}

static void
testParse(void)
{
	struct spilbArgs a;
	char *ok[] = { "spilb", "/dev/spigen0.0", "0", "1000000", "64", "10" };
	char *hex[] = { "spilb", "d", "0x3", "0x10", "0x40", "2", "mmap" };
	char *noDev[] = { "spilb", "d", "0", "1", "1" };
	char *badMode[] = { "spilb", "d", "4", "1", "1", "1" };
	char *textMode[] = { "spilb", "d", "x", "1", "1", "1" };
	char *negMode[] = { "spilb", "d", "-1", "1", "1", "1" };
	char *emptyMode[] = { "spilb", "d", "", "1", "1", "1" };
	char *zeroHz[] = { "spilb", "d", "0", "0", "1", "1" };
	char *bigHz[] = { "spilb", "d", "0", "4294967296", "1", "1" };
	char *textHz[] = { "spilb", "d", "0", "1k", "1", "1" };
	char *zeroSize[] = { "spilb", "d", "0", "1", "0", "1" };
	char *bigSize[] = { "spilb", "d", "0", "1", "1048577", "1" };
	char *textSize[] = { "spilb", "d", "0", "1", "z", "1" };
	char *zeroRounds[] = { "spilb", "d", "0", "1", "1", "0" };
	char *bigRounds[] = { "spilb", "d", "0", "1", "1", "2147483648" };
	char *textRounds[] = { "spilb", "d", "0", "1", "1", "q" };
	char *badFlag[] = { "spilb", "d", "0", "1", "1", "1", "mmapx" };
	char *tooMany[] = { "spilb", "d", "0", "1", "1", "1", "mmap", "x" };

	CHECK(spilbParse(&a, 6, ok) == 0);
	CHECK(strcmp(a.dev, "/dev/spigen0.0") == 0);
	CHECK(a.mode == 0 && a.hz == 1000000 && a.size == 64 &&
	    a.rounds == 10 && !a.useMmap);
	CHECK(spilbParse(&a, 7, hex) == 0);
	CHECK(a.mode == 3 && a.hz == 16 && a.size == 64 && a.rounds == 2 &&
	    a.useMmap);
	CHECK(spilbParse(&a, 5, noDev) == -1);
	CHECK(spilbParse(&a, 6, badMode) == -1);
	CHECK(spilbParse(&a, 6, textMode) == -1);
	CHECK(spilbParse(&a, 6, negMode) == -1);
	CHECK(spilbParse(&a, 6, emptyMode) == -1);
	CHECK(spilbParse(&a, 6, zeroHz) == -1);
	CHECK(spilbParse(&a, 6, bigHz) == -1);
	CHECK(spilbParse(&a, 6, textHz) == -1);
	CHECK(spilbParse(&a, 6, zeroSize) == -1);
	CHECK(spilbParse(&a, 6, bigSize) == -1);
	CHECK(spilbParse(&a, 6, textSize) == -1);
	CHECK(spilbParse(&a, 6, zeroRounds) == -1);
	CHECK(spilbParse(&a, 6, bigRounds) == -1);
	CHECK(spilbParse(&a, 6, textRounds) == -1);
	CHECK(spilbParse(&a, 7, badFlag) == -1);
	CHECK(spilbParse(&a, 8, tooMany) == -1);
}

static void
testFillAndMap(void)
{
	uint8_t buf[4] = { 9, 9, 9, 9 };
	uint32_t n = 1;

	spilbFill(buf, 3, countUp, &n);
	CHECK(buf[0] == 1 && buf[1] == 2 && buf[2] == 3 && buf[3] == 9);
	CHECK(n == 4);
	spilbFill(buf, 0, countUp, &n);
	CHECK(n == 4);
	CHECK(spilbMapLen(1) == 4096);
	CHECK(spilbMapLen(4096) == 4096);
	CHECK(spilbMapLen(4097) == 8192);
}

static void
testEqual(void)
{
	uint8_t a[3] = { 1, 2, 3 }, b[3] = { 1, 2, 3 };

	CHECK(spilbEqual(a, b, 3, true, 7, 7));
	CHECK(!spilbEqual(a, b, 3, true, 7, 8));
	CHECK(spilbEqual(a, b, 3, false, 7, 8));
	b[2] = 4;
	CHECK(!spilbEqual(a, b, 3, true, 7, 7));
	CHECK(!spilbEqual(a, b, 3, false, 7, 7));
}

static void
testDump(void)
{
	char buf[SPILB_DUMP_MAX];
	uint8_t tx[10], rx[10];
	int i, len;

	for (i = 0; i < 10; i++) {
		tx[i] = (uint8_t)(0xa0 + i);
		rx[i] = (uint8_t)i;
	}
	len = spilbDump(buf, sizeof(buf), tx, rx, 10, 0x5a, 0x00);
	CHECK(len == (int)strlen(buf));
	CHECK(strcmp(buf, "cmd tx 5a rx 00\n"
	    "tx a0 a1 a2 a3 a4 a5 a6 a7\n"
	    "rx 00 01 02 03 04 05 06 07\n") == 0);
	len = spilbDump(buf, sizeof(buf), tx, rx, 2, 1, 2);
	CHECK(strcmp(buf, "cmd tx 01 rx 02\ntx a0 a1\nrx 00 01\n") == 0);
	CHECK(len == (int)strlen(buf));
}

static void
testReport(void)
{
	struct spilbArgs a = { "d", 1, 500000, 32, 5, false };
	char buf[SPILB_REPORT_MAX];
	int len;

	len = spilbReport(buf, sizeof(buf), &a, 5, 1234);
	CHECK(strcmp(buf,
	    "mode=1 hz=500000 size=32 equal=5 of 5 usec=1234\n") == 0);
	CHECK(len == (int)strlen(buf));
	a.useMmap = true;
	spilbReport(buf, sizeof(buf), &a, 3, 7);
	CHECK(strcmp(buf,
	    "mode=1 hz=500000 size=32 mmap equal=3 of 5 usec=7\n") == 0);
}

static void
testExit(void)
{
	CHECK(spilbExitCode(5, 5) == 0);
	CHECK(spilbExitCode(4, 5) == 3);
	CHECK(spilbExitCode(0, 5) == 3);
}

static void
testFirstMismatch(void)
{
	CHECK(spilbFirstMismatch(0, 0));
	CHECK(spilbFirstMismatch(3, 3));
	CHECK(!spilbFirstMismatch(2, 3));
}

int
main(void)
{
	testParse();
	testFillAndMap();
	testEqual();
	testDump();
	testReport();
	testExit();
	testFirstMismatch();
	return (CHECK_DONE("test_spilb_logic"));
}
