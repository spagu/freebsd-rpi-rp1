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
#define	RP1_ALIAS_SET		0x2000
#define	RP1_ALIAS_CLR		0x3000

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

/*
 * clocks_main (DS Table 2, atomic aliases: Y).  The datasheet lists no
 * clock register; the generator layout is [M] for clk_pwm1 (by rp1fan), clk_uart and clk_pwm0
 * and [U] for every other generator (docs/clocks.md).  Generator g has
 * CTRL at 0x14 + 0x10 * g, DIV_INT at +4, DIV_FRAC at +8; clk_pwm1 is
 * g = 7 (CTRL 0x84).  clk_uart is g = 4, 50 MHz from the crystal [M]:
 * a header UART at 9600 baud sends 9600 bytes in 9.99 s with rclk 50 MHz
 * and in 9.59 s with 48 MHz.  clk_pwm0 is g = 6 [M]: started from the
 * crystal it clocks PWM0 (1 kHz asked, 10000 edges on GPIO12 in 10 s);
 * g = 8 and 9 started the same way give none.  28 generators end at
 * 0x1c4 [M] (dump equals the registers, 28 of 28).
 */
#define	RP1_CLOCKS_OFF		0x018000
#define	RP1_CLK_GEN_FIRST	0x14
#define	RP1_CLK_GEN_STRIDE	0x10
#define	RP1_CLK_GEN_COUNT	28
#define	RP1_CLK_GEN_CTRL(g)	(RP1_CLK_GEN_FIRST + RP1_CLK_GEN_STRIDE * (g))
#define	RP1_CLK_GEN_DIV_INT(g)	(RP1_CLK_GEN_CTRL(g) + 4)
#define	RP1_CLK_GEN_DIV_FRAC(g)	(RP1_CLK_GEN_CTRL(g) + 8)
#define	RP1_CLK_GEN_PWM1	7	/* [M]; rp1fan's unless hw.rp1.pwm1=1 */
#define	RP1_CLK_GEN_UART	4	/* [M], baud rate timed on the board */
#define	RP1_CLK_GEN_PWM0	6	/* [M], PWM0 output counted on GPIO12 */
#define	RP1_CLK_CTRL_ENABLE	0x00000800u	/* bit 11 [M] */
/* Set by the chip on every enabled generator, never written [M]. */
#define	RP1_CLK_CTRL_RUNNING	0x10000000u	/* bit 28, meaning [U] */
#define	RP1_CLK_CTRL_AUXSRC	0x000003e0u	/* [9:5], a reading of 0x40 [U] */
#define	RP1_CLK_CTRL_AUXSRC_SHIFT 5
#define	RP1_CLK_AUXSRC_XOSC	2u		/* 0x40 [M] = crystal */
#define	RP1_CLK_FRAC_SHIFT	16		/* fraction of 65536 in [31:16] [M] */
#define	RP1_XOSC_HZ		50000000u	/* DS 2.5 */
#define	RP1_CLK_DIV_INT_MAX	0xffffu		/* width of DIV_INT [U] */

/* GPIO blocks, bank b at the first slot plus b slots (Rp1.h). */
#define	RP1_IO_BANK0_OFF	0x0d0000
#define	RP1_SYS_RIO0_OFF	0x0e0000
#define	RP1_PADS_BANK0_OFF	0x0f0000

/* Function blocks handed to children (DS Table 2; Rp1.h). */
#define	RP1_UART0_OFF		0x030000	/* UART n at + n slots */
#define	RP1_SPI8_OFF		0x04c000
#define	RP1_SPI0_OFF		0x050000	/* SPI n < 8 at + n slots */
#define	RP1_I2C0_OFF		0x070000	/* I2C n at + n slots */
#define	RP1_PWM0_OFF		0x098000
#define	RP1_PWM1_OFF		0x09c000	/* rp1fan's until phase 6 */
#define	RP1_ETH_OFF		0x100000	/* MAC, then eth_cfg one slot up */

/*
 * PCIe endpoint configuration block with the vector registers
 * (DS Table 2, section 6.2, Tables 86 and 89-91; Rp1.h:77,184-194).
 * Its SET and CLR aliases are at +0x800 and +0xc00, not those of DS 2.4.
 */
#define	RP1_PCIE_OFF		0x108000
#define	RP1_PCIE_SET		0x800
#define	RP1_PCIE_CLR		0xc00
#define	RP1_MSIX_CFG(n)		(0x008 + 4 * (n))
#define	RP1_MSIX_CFG_ENABLE	0x1u
#define	RP1_MSIX_CFG_TEST	0x2u
#define	RP1_MSIX_CFG_IACK	0x4u	/* write 1, self clearing */
#define	RP1_MSIX_CFG_IACK_EN	0x8u
#define	RP1_INTSTATL		0x108	/* vectors 0-31 [U] bit n = vector n */
#define	RP1_INTSTATH		0x10c	/* vectors 32-63 */

/* ACPI name of the interrupt line all RP1 vectors share (Dsdt.asl). */
#define	RP1_ACPI_PINT		"PINT"

#endif /* _RP1_REG_H_ */
