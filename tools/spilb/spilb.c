/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * spilb: SPI loop-back check through spigen(4), MOSI jumpered to MISO.
 *
 *   spilb dev mode hz size rounds [mmap]
 *
 * Each round sends a random command byte and size random data bytes and
 * compares what came back.  Prints "mode=M hz=H size=S [mmap] equal=E of
 * R usec=T" (T = total time of the transfers); exits 0 when all rounds
 * were equal, 3 when not, 1 on a system error, 2 on bad arguments.
 * SPILB_DUMP in the environment prints the first mismatching round.
 *
 * Only the spigen(4) calls are here; the rest is in spilb_logic.c.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/spigenio.h>
#include <sys/time.h>
#include <sys/uio.h>

#include <err.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "spilb_logic.h"

static uint32_t
spilbRandom(void *arg __unused)
{
	return (arc4random());
}

/* One transfer; returns the command byte as received. */
static uint8_t
spilbTransfer(int fd, const struct spilbArgs *args, uint8_t cmdTx,
    const uint8_t *tx, uint8_t *rx, uint8_t *map)
{
	struct spigen_transfer st;
	struct spigen_transfer_mmapped stm;
	uint8_t cmd;

	if (args->useMmap) {
		/* No command phase: the data goes through the mapping. */
		memcpy(map, tx, args->size);
		stm.stm_command_length = 0;
		stm.stm_data_length = args->size;
		if (ioctl(fd, SPIGENIOC_TRANSFER_MMAPPED, &stm) != 0)
			err(1, "transfer mmapped");
		memcpy(rx, map, args->size);
		return (cmdTx);
	}
	cmd = cmdTx;
	memcpy(rx, tx, args->size);
	st.st_command.iov_base = &cmd;
	st.st_command.iov_len = 1;
	st.st_data.iov_base = rx;
	st.st_data.iov_len = args->size;
	if (ioctl(fd, SPIGENIOC_TRANSFER, &st) != 0)
		err(1, "transfer");
	return (cmd);
}

int
main(int argc, char **argv)
{
	struct spilbArgs args;
	struct timespec t0, t1;
	char line[SPILB_DUMP_MAX + SPILB_REPORT_MAX];
	uint8_t *tx, *rx, *map, cmdTx, cmdRx;
	long usec;
	int fd, i, equal;

	if (spilbParse(&args, argc, argv) != 0)
		errx(2, "usage: spilb dev mode hz size rounds [mmap]");
	if ((fd = open(args.dev, O_RDWR)) < 0)
		err(1, "open %s", args.dev);
	if (ioctl(fd, SPIGENIOC_SET_SPI_MODE, &args.mode) != 0)
		err(1, "set mode");
	if (ioctl(fd, SPIGENIOC_SET_CLOCK_SPEED, &args.hz) != 0)
		err(1, "set clock");
	tx = malloc(args.size);
	rx = malloc(args.size);
	if (tx == NULL || rx == NULL)
		err(1, "malloc");
	map = NULL;
	if (args.useMmap) {
		map = mmap(NULL, spilbMapLen(args.size),
		    PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		if (map == MAP_FAILED)
			err(1, "mmap");
	}
	equal = 0;
	usec = 0;
	for (i = 0; i < args.rounds; i++) {
		spilbFill(tx, args.size, spilbRandom, NULL);
		cmdTx = (uint8_t)arc4random();
		clock_gettime(CLOCK_MONOTONIC, &t0);
		cmdRx = spilbTransfer(fd, &args, cmdTx, tx, rx, map);
		clock_gettime(CLOCK_MONOTONIC, &t1);
		usec += (t1.tv_sec - t0.tv_sec) * 1000000L +
		    (t1.tv_nsec - t0.tv_nsec) / 1000L;
		if (spilbEqual(tx, rx, args.size, true, cmdTx, cmdRx))
			equal++;
		else if (getenv("SPILB_DUMP") != NULL &&
		    spilbFirstMismatch(equal, i)) {
			spilbDump(line, sizeof(line), tx, rx, args.size, cmdTx,
			    cmdRx);
			fputs(line, stdout);
		}
	}
	spilbReport(line, sizeof(line), &args, equal, usec);
	fputs(line, stdout);
	return (spilbExitCode(equal, args.rounds));
}
