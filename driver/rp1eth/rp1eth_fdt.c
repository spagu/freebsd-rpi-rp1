/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The device tree blob of rp1eth (rp1eth_logic.h): the Devicetree
 * Specification's flattened format, version 17, as sys/contrib/libfdt
 * reads it (fdt.h there names the same fields).  Kernel-independent.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <string.h>
#endif

#include "rp1eth_logic.h"

/* Flattened device tree constants (libfdt fdt.h). */
#define	FDT_MAGIC_VALUE		0xd00dfeedu
#define	FDT_VERSION		17
#define	FDT_LAST_COMP		16
#define	FDT_HEADER_SIZE		40
#define	FDT_RSVMAP_SIZE		16	/* the terminating empty entry */
#define	FDT_TOKEN_BEGIN_NODE	1
#define	FDT_TOKEN_END_NODE	2
#define	FDT_TOKEN_PROP		3
#define	FDT_TOKEN_END		9

#define	PROP_COMPAT		"compatible"
#define	PROP_PHY_MODE		"phy-mode"

/* Offsets of the two names inside the strings block. */
#define	STR_OFF_COMPAT		0
#define	STR_OFF_PHY_MODE	(sizeof(PROP_COMPAT))
#define	STRINGS_SIZE		(sizeof(PROP_COMPAT) + sizeof(PROP_PHY_MODE))

static size_t
align4(size_t n)
{

	return ((n + 3) & ~(size_t)3);
}

static void
put32(uint8_t *p, uint32_t v)
{

	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

/* A token and a NUL-terminated string padded to 4; returns the new end. */
static size_t
putName(uint8_t *p, size_t off, const char *name)
{
	size_t len = strlen(name) + 1;

	put32(p + off, FDT_TOKEN_BEGIN_NODE);
	memcpy(p + off + 4, name, len);
	return (off + 4 + align4(len));
}

static size_t
putProp(uint8_t *p, size_t off, uint32_t nameOff, const char *value)
{
	size_t len = strlen(value) + 1;

	put32(p + off, FDT_TOKEN_PROP);
	put32(p + off + 4, (uint32_t)len);
	put32(p + off + 8, nameOff);
	memcpy(p + off + 12, value, len);
	return (off + 12 + align4(len));
}

static size_t
putToken(uint8_t *p, size_t off, uint32_t token)
{

	put32(p + off, token);
	return (off + 4);
}

int
rp1ethFdtBuild(void *buf, size_t size, const char *name, const char *compat,
    const char *phyMode, size_t *lenp)
{
	uint8_t *p = buf;
	size_t structOff, structSize, stringsOff, total, off;

	if (buf == NULL || lenp == NULL || name == NULL || compat == NULL ||
	    phyMode == NULL || name[0] == '\0' || compat[0] == '\0' ||
	    phyMode[0] == '\0')
		return (EINVAL);

	/* root "" + node + two props + two END_NODE + END */
	structSize = (4 + 4) + (4 + align4(strlen(name) + 1)) +
	    (12 + align4(strlen(compat) + 1)) +
	    (12 + align4(strlen(phyMode) + 1)) + 4 + 4 + 4;
	structOff = FDT_HEADER_SIZE + FDT_RSVMAP_SIZE;
	stringsOff = structOff + structSize;
	total = stringsOff + STRINGS_SIZE;
	if (total > size)
		return (ENOMEM);
	memset(p, 0, total);

	put32(p + 0, FDT_MAGIC_VALUE);
	put32(p + 4, (uint32_t)total);
	put32(p + 8, (uint32_t)structOff);
	put32(p + 12, (uint32_t)stringsOff);
	put32(p + 16, FDT_HEADER_SIZE);		/* memory reservation map */
	put32(p + 20, FDT_VERSION);
	put32(p + 24, FDT_LAST_COMP);
	put32(p + 28, 0);			/* boot CPU */
	put32(p + 32, (uint32_t)STRINGS_SIZE);
	put32(p + 36, (uint32_t)structSize);
	/* The reservation map is one empty entry, already zero. */

	off = putName(p, structOff, "");
	off = putName(p, off, name);
	off = putProp(p, off, STR_OFF_COMPAT, compat);
	off = putProp(p, off, STR_OFF_PHY_MODE, phyMode);
	off = putToken(p, off, FDT_TOKEN_END_NODE);
	off = putToken(p, off, FDT_TOKEN_END_NODE);
	(void)putToken(p, off, FDT_TOKEN_END);

	memcpy(p + stringsOff, PROP_COMPAT, sizeof(PROP_COMPAT));
	memcpy(p + stringsOff + STR_OFF_PHY_MODE, PROP_PHY_MODE,
	    sizeof(PROP_PHY_MODE));
	*lenp = total;
	return (0);
}
