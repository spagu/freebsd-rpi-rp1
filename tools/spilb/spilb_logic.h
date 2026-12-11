/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * spilb: argument parsing, test pattern, comparison and report lines of
 * the SPI loop-back tool (MOSI jumpered to MISO).  Nothing here opens a
 * device or calls an ioctl; tools/spilb/spilb.c does that.
 *
 * Kernel-independent: tests/test_spilb_logic.c runs it on the host.
 */

#ifndef _SPILB_LOGIC_H_
#define	_SPILB_LOGIC_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define	SPILB_MODE_MAX		3U		/* SPI modes 0 to 3 */
#define	SPILB_SIZE_MAX		(1U << 20)	/* bytes per transfer */
#define	SPILB_PAGE		4096U		/* mmap area granularity */
#define	SPILB_DUMP_WORDS	8		/* bytes shown by a dump */
/* "cmd tx 00 rx 00\ntx" and "\nrx", eight " 00" each, a newline, NUL. */
#define	SPILB_DUMP_MAX		128
#define	SPILB_REPORT_MAX	128

struct spilbArgs {
	const char	*dev;
	uint32_t	mode;
	uint32_t	hz;
	size_t		size;
	int		rounds;
	bool		useMmap;
};

/* Returns a random 32-bit value. */
typedef uint32_t spilbRandFn(void *arg);

/* Parses argv (argv[0] is the program); 0 on success, -1 on bad input. */
int	spilbParse(struct spilbArgs *args, int argc, char **argv);
/* Fills buf with len bytes taken from rnd. */
void	spilbFill(uint8_t *buf, size_t len, spilbRandFn *rnd, void *rndArg);
/* Length of the mmap area for size bytes: size rounded up to a page. */
size_t	spilbMapLen(size_t size);
/* True when the data and (unless checkCmd is false) the command match. */
bool	spilbEqual(const uint8_t *tx, const uint8_t *rx, size_t size,
	    bool checkCmd, uint8_t cmdTx, uint8_t cmdRx);
/* Writes the first-mismatch dump into buf; returns its length. */
int	spilbDump(char *buf, size_t bufSize, const uint8_t *tx,
	    const uint8_t *rx, size_t size, uint8_t cmdTx, uint8_t cmdRx);
/* Writes the final result line into buf; returns its length. */
int	spilbReport(char *buf, size_t bufSize, const struct spilbArgs *args,
	    int equal, long usec);
/* True when the round just found unequal is the first one: all earlier
 * rounds (equal counts them) matched. */
bool	spilbFirstMismatch(int equal, int round);
/* Process exit status: 0 when every round matched, 3 otherwise. */
int	spilbExitCode(int equal, int rounds);

#endif /* _SPILB_LOGIC_H_ */
