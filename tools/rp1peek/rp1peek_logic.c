/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The kernel-independent parts of rp1peek.  See rp1peek_logic.h.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <stdio.h>
#endif

#include "rp1peek_logic.h"
#include "rp1_reg.h"

/*
 * Offsets from docs/hardware.md (RP1 datasheet Table 2, Rp1.h); what
 * each range answers is in docs/hardware.md, "Reading registers".
 */
const struct rp1PeekRange rp1PeekRanges[] = {
	{ "sysinfo",	RP1_SYSINFO_OFF,		0x20 },
	{ "resets",	0x014000,			0x14 },
	{ "clocks",	RP1_CLOCKS_OFF,			0x1d0 },
	{ "pll_sys",	0x020000,			0x20 },
	{ "pll_audio",	0x024000,			0x20 },
	{ "pll_video",	0x028000,			0x20 },
	{ "io_bank0",	RP1_IO_BANK0_OFF,		28 * 8 },
	{ "io_bank1",	RP1_IO_BANK0_OFF + RP1_SLOT_SIZE, 6 * 8 },
	{ "io_bank2",	RP1_IO_BANK0_OFF + 2 * RP1_SLOT_SIZE, 20 * 8 },
	{ "rio0",	RP1_SYS_RIO0_OFF,		0x10 },
	{ "rio1",	RP1_SYS_RIO0_OFF + RP1_SLOT_SIZE, 0x10 },
	{ "rio2",	RP1_SYS_RIO0_OFF + 2 * RP1_SLOT_SIZE, 0x10 },
	{ "pads0",	RP1_PADS_BANK0_OFF,		0x74 },
	{ "pads1",	RP1_PADS_BANK0_OFF + RP1_SLOT_SIZE, 0x1c },
	{ "pads2",	RP1_PADS_BANK0_OFF + 2 * RP1_SLOT_SIZE, 0x54 },
	{ "pcie",	RP1_PCIE_OFF,			RP1_INTSTATH + 4 },
};
const int rp1PeekRangeCount =
    sizeof(rp1PeekRanges) / sizeof(rp1PeekRanges[0]);

/*
 * A range is read only when it is word aligned, not empty, at most
 * RP1PEEK_LEN_MAX long, inside the window and clear of the USB
 * controllers.
 */
bool
rp1PeekRangeValid(const struct rp1PeekRange *range)
{
	uint32_t end;

	if (range->len == 0 || range->len > RP1PEEK_LEN_MAX ||
	    (range->off & 3) != 0 || (range->len & 3) != 0)
		return (false);
	end = range->off + range->len - 1;
	if (end >= RP1_WINDOW_SIZE)
		return (false);
	return (end < RP1_XHCI_START || range->off > RP1_XHCI_END);
}

/*
 * Print count words read at off as one line into buf; return the length
 * without the NUL, or -1 when count is out of 1..RP1PEEK_LINE_WORDS or
 * the line does not fit.
 */
int
rp1PeekFormat(char *buf, size_t size, uint32_t off, const uint32_t *words,
    int count)
{
	size_t used;
	int i, n;

	if (count < 1 || count > RP1PEEK_LINE_WORDS)
		return (-1);
	n = snprintf(buf, size, "0x%06x:", off);
	if (n < 0 || (size_t)n >= size)
		return (-1);
	used = n;
	for (i = 0; i < count; i++) {
		n = snprintf(buf + used, size - used, " %08x", words[i]);
		if (n < 0 || (size_t)n >= size - used)
			return (-1);
		used += n;
	}
	if (used + 1 >= size)
		return (-1);
	buf[used++] = '\n';
	buf[used] = '\0';
	return ((int)used);
}

/*
 * Read range word by word through read and hand each line to emit.
 * Return 0, or -1 for a range that fails rp1PeekRangeValid (nothing is
 * read then).
 */
int
rp1PeekDump(const struct rp1PeekRange *range, rp1PeekReadFn *read,
    void *readArg, rp1PeekEmitFn *emit, void *emitArg)
{
	char line[RP1PEEK_LINE_MAX];
	uint32_t words[RP1PEEK_LINE_WORDS];
	uint32_t off, end;
	int n;

	if (!rp1PeekRangeValid(range))
		return (-1);
	end = range->off + range->len;
	for (off = range->off; off < end; off += 4 * n) {
		for (n = 0; n < RP1PEEK_LINE_WORDS && off + 4 * n < end; n++)
			words[n] = read(readArg, off + 4 * n);
		rp1PeekFormat(line, sizeof(line), off, words, n);
		emit(emitArg, line);
	}
	return (0);
}
