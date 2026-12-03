/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * rp1peek: read-only dump of the RP1 registers the firmware leaves set,
 * for comparing the board with docs/ and with what rp1 decodes.
 *
 * Reading debug.rp1peek.dump takes PBAR from \_SB_.RP1B, checks the chip
 * identifier and prints every range of rp1PeekRanges (rp1peek_logic.c),
 * each mapped Device-nGnRE for the read and unmapped after it.  No
 * register is written, no device is attached and nothing stays mapped,
 * so the module loads and unloads beside rp1fan and rp1.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/sbuf.h>
#include <sys/sysctl.h>

#include <vm/vm.h>
#include <vm/pmap.h>

#include <contrib/dev/acpica/include/acpi.h>

#include "rp1_reg.h"
#include "rp1peek_logic.h"

/* One range mapped for reading. */
struct rp1PeekMap {
	volatile uint32_t	*va;
	uint32_t		off;	/* offset of va[0] from PBAR */
};

static int
rp1PeekBase(uint64_t *base)
{
	ACPI_OBJECT obj;
	ACPI_BUFFER buf = { sizeof(obj), &obj };
	ACPI_HANDLE handle;

	if (ACPI_FAILURE(AcpiGetHandle(NULL, RP1_ACPI_PATH, &handle)) ||
	    ACPI_FAILURE(AcpiEvaluateObjectTyped(handle, RP1_ACPI_PBAR, NULL,
	    &buf, ACPI_TYPE_INTEGER)))
		return (ENXIO);
	*base = obj.Integer.Value;
	return (0);
}

static uint32_t
rp1PeekRead(void *arg, uint32_t off)
{
	struct rp1PeekMap *map = arg;

	return (le32toh(map->va[(off - map->off) / 4]));
}

static void
rp1PeekEmit(void *arg, const char *line)
{

	sbuf_cat(arg, line);
}

/* Map one range, dump it into sb, unmap it. */
static void
rp1PeekRange(struct sbuf *sb, uint64_t base, const struct rp1PeekRange *r)
{
	struct rp1PeekMap map;

	sbuf_printf(sb, "# %s\n", r->name);
	if (!rp1PeekRangeValid(r)) {
		sbuf_cat(sb, "# refused\n");
		return;
	}
	map.off = r->off;
	map.va = pmap_mapdev_attr(base + r->off, r->len, VM_MEMATTR_DEVICE);
	(void)rp1PeekDump(r, rp1PeekRead, &map, rp1PeekEmit, sb);
	pmap_unmapdev(__DEVOLATILE(void *, map.va), r->len);
}

static int
rp1PeekSysctlDump(SYSCTL_HANDLER_ARGS)
{
	struct rp1PeekMap map;
	struct sbuf *sb;
	uint64_t base;
	uint32_t id;
	int error, i;

	error = rp1PeekBase(&base);
	if (error != 0)
		return (error);
	sb = sbuf_new_for_sysctl(NULL, NULL, 4096, req);
	sbuf_printf(sb, "# PBAR 0x%jx\n", (uintmax_t)base);
	/* A wrong chip stops the dump before any other block is read. */
	map.off = RP1_SYSINFO_OFF;
	map.va = pmap_mapdev_attr(base + RP1_SYSINFO_OFF, 4, VM_MEMATTR_DEVICE);
	id = rp1PeekRead(&map, RP1_SYSINFO_OFF + RP1_SYSINFO_CHIP_ID);
	pmap_unmapdev(__DEVOLATILE(void *, map.va), 4);
	if (id != RP1_CHIP_ID)
		sbuf_printf(sb, "# chip id 0x%08x is not RP1, stopped\n", id);
	else
		for (i = 0; i < rp1PeekRangeCount; i++)
			rp1PeekRange(sb, base, &rp1PeekRanges[i]);
	error = sbuf_finish(sb);
	sbuf_delete(sb);
	return (error);
}

static SYSCTL_NODE(_debug, OID_AUTO, rp1peek, CTLFLAG_RD | CTLFLAG_MPSAFE,
    NULL, "RP1 register dump (read only)");
SYSCTL_PROC(_debug_rp1peek, OID_AUTO, dump,
    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, 0,
    rp1PeekSysctlDump, "A", "RP1 registers the firmware left, one range each");

/*
 * Load and unload have nothing to do: the sysctl comes and goes with the
 * module and nothing stays mapped.  A NULL handler would refuse unload
 * (modevent_nop, sys/kern/kern_module.c).
 */
static int
rp1PeekModevent(module_t mod __unused, int what, void *arg __unused)
{

	switch (what) {
	case MOD_LOAD:
	case MOD_UNLOAD:
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t rp1PeekMod = { "rp1peek", rp1PeekModevent, NULL };
DECLARE_MODULE(rp1peek, rp1PeekMod, SI_SUB_DRIVERS, SI_ORDER_ANY);
MODULE_VERSION(rp1peek, 1);
MODULE_DEPEND(rp1peek, acpi, 1, 1, 1);
