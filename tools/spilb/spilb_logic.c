/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* spilb: argument parsing, pattern, comparison and report lines. */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spilb_logic.h"

/* Parses a whole string as an unsigned number (base 0); false if not. */
static bool
spilbNumber(const char *text, unsigned long *value)
{
	char *end;

	if (text[0] == '\0' || text[0] == '-')
		return (false);
	*value = strtoul(text, &end, 0);
	return (*end == '\0');
}

int
spilbParse(struct spilbArgs *args, int argc, char **argv)
{
	unsigned long mode, hz, size, rounds;

	if (argc != 6 && argc != 7)
		return (-1);
	if (!spilbNumber(argv[2], &mode) || mode > SPILB_MODE_MAX)
		return (-1);
	if (!spilbNumber(argv[3], &hz) || hz == 0 || hz > UINT32_MAX)
		return (-1);
	if (!spilbNumber(argv[4], &size) || size == 0 || size > SPILB_SIZE_MAX)
		return (-1);
	if (!spilbNumber(argv[5], &rounds) || rounds == 0 || rounds > INT_MAX)
		return (-1);
	if (argc == 7 && strcmp(argv[6], "mmap") != 0)
		return (-1);
	args->dev = argv[1];
	args->mode = (uint32_t)mode;
	args->hz = (uint32_t)hz;
	args->size = size;
	args->rounds = (int)rounds;
	args->useMmap = (argc == 7);
	return (0);
}

void
spilbFill(uint8_t *buf, size_t len, spilbRandFn *rnd, void *rndArg)
{
	size_t i;

	for (i = 0; i < len; i++)
		buf[i] = (uint8_t)rnd(rndArg);
}

size_t
spilbMapLen(size_t size)
{
	return ((size + SPILB_PAGE - 1) & ~(size_t)(SPILB_PAGE - 1));
}

bool
spilbEqual(const uint8_t *tx, const uint8_t *rx, size_t size, bool checkCmd,
    uint8_t cmdTx, uint8_t cmdRx)
{
	if (checkCmd && cmdTx != cmdRx)
		return (false);
	return (memcmp(tx, rx, size) == 0);
}

/* Appends " xx" for up to SPILB_DUMP_WORDS bytes of data; returns length. */
static int
spilbHex(char *buf, size_t bufSize, const uint8_t *data, size_t size)
{
	int n, len;
	size_t i;

	len = 0;
	for (i = 0; i < size && i < SPILB_DUMP_WORDS; i++) {
		n = snprintf(buf + len, bufSize - (size_t)len, " %02x",
		    data[i]);
		len += n;
	}
	return (len);
}

int
spilbDump(char *buf, size_t bufSize, const uint8_t *tx, const uint8_t *rx,
    size_t size, uint8_t cmdTx, uint8_t cmdRx)
{
	int len;

	len = snprintf(buf, bufSize, "cmd tx %02x rx %02x\ntx", cmdTx, cmdRx);
	len += spilbHex(buf + len, bufSize - (size_t)len, tx, size);
	len += snprintf(buf + len, bufSize - (size_t)len, "\nrx");
	len += spilbHex(buf + len, bufSize - (size_t)len, rx, size);
	len += snprintf(buf + len, bufSize - (size_t)len, "\n");
	return (len);
}

int
spilbReport(char *buf, size_t bufSize, const struct spilbArgs *args,
    int equal, long usec)
{
	return (snprintf(buf, bufSize,
	    "mode=%u hz=%u size=%zu%s equal=%d of %d usec=%ld\n", args->mode,
	    args->hz, args->size, args->useMmap ? " mmap" : "", equal,
	    args->rounds, usec));
}

bool
spilbFirstMismatch(int equal, int round)
{
	return (equal == round);
}

int
spilbExitCode(int equal, int rounds)
{
	return (equal == rounds ? 0 : 3);
}
