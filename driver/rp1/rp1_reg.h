/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Offsets and register bits of the RP1 blocks the bus module reads
 * itself or hands to its children.  Block offsets are relative to PBAR,
 * the base of RP1's peripheral window that the firmware stores in the
 * ACPI container \_SB_.RP1B.
 *
 * Sources: edk2-platforms Silicon/RaspberryPi/RpiSiliconPkg/Include/Rp1.h
 * (block offsets), the RP1 peripherals datasheet (DS) and measurement
 * on the board.  docs/hardware.md marks each fact and names its source.
 *
 * Kernel-independent: host tests include it too.
 */

#ifndef _RP1_REG_H_
#define	_RP1_REG_H_

/* ACPI object of the RP1 container and its base address (bus-design.md). */
#define	RP1_ACPI_PATH		"\\_SB_.RP1B"
#define	RP1_ACPI_PBAR		"PBAR"

/*
 * Every block sits in a 16 KiB slot; blocks with atomic access have
 * their XOR, SET and CLR aliases at +0x1000, +0x2000, +0x3000 of the
 * slot (DS 2.4), so a child gets the whole slot.
 */
#define	RP1_SLOT_SIZE		0x4000

/* The window ends with the slot of its last block, EXAC (Rp1.h). */
#define	RP1_WINDOW_SIZE		0x410000

/* The USB controllers, held by xhci0 and xhci1; never allocated here. */
#define	RP1_XHCI_START		0x200000
#define	RP1_XHCI_END		0x3fffff

/* System information (Rp1.h RP1_SYSINFO_BASE). */
#define	RP1_SYSINFO_OFF		0x000000
#define	RP1_SYSINFO_SIZE	RP1_SLOT_SIZE
#define	RP1_SYSINFO_CHIP_ID	0x00
#define	RP1_CHIP_ID		0x20001927u	/* [M], hardware.md */

/* GPIO blocks, bank b at the first slot plus b slots (Rp1.h). */
#define	RP1_IO_BANK0_OFF	0x0d0000
#define	RP1_SYS_RIO0_OFF	0x0e0000
#define	RP1_PADS_BANK0_OFF	0x0f0000

#endif /* _RP1_REG_H_ */
