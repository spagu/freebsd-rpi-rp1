/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rp1peek: a fixed list of RP1 register ranges and how they are read
 * and printed.  The list holds only blocks that are RP1's own and always
 * clocked (system information, resets, clocks, PLLs, pin control, RIO,
 * pads, the PCIe vector registers); no function block, whose clock may
 * be off.  Nothing here writes a register.
 *
 * Kernel-independent: tests/test_rp1peek_logic.c runs it on the host.
 */

#ifndef _RP1PEEK_LOGIC_H_
#define	_RP1PEEK_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

/* One range: name, offset from PBAR, length in bytes. */
struct rp1PeekRange {
	const char	*name;
	uint32_t	off;
	uint32_t	len;
};

#define	RP1PEEK_LEN_MAX		0x400	/* bytes per range */
#define	RP1PEEK_LINE_WORDS	4	/* words per printed line */
/* "0x123456:", four " 12345678", newline and NUL: 46 + 1, rounded up. */
#define	RP1PEEK_LINE_MAX	48

/* Reads the 32-bit word at offset off from PBAR. */
typedef uint32_t rp1PeekReadFn(void *arg, uint32_t off);
/* Takes one printed line, NUL terminated. */
typedef void rp1PeekEmitFn(void *arg, const char *line);

extern const struct rp1PeekRange rp1PeekRanges[];
extern const int rp1PeekRangeCount;

bool	rp1PeekRangeValid(const struct rp1PeekRange *range);
int	rp1PeekFormat(char *buf, size_t size, uint32_t off,
	    const uint32_t *words, int count);
int	rp1PeekDump(const struct rp1PeekRange *range, rp1PeekReadFn *read,
	    void *readArg, rp1PeekEmitFn *emit, void *emitArg);

#endif /* _RP1PEEK_LOGIC_H_ */
