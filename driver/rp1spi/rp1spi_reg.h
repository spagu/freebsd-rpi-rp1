/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Registers of the RP1 SPI controller, a Synopsys DW_apb_ssi v4.02a
 * configured as master (RP1 datasheet 3.6).
 *
 * What the datasheet gives [R]: the IP name and version, the instances
 * and their chip-select counts (3.6.1), that pclk and sclk come from
 * clk_sys (3.6.1.1) and the base addresses (3.6.2, Table 52).  It does
 * NOT print the register map: it refers to the IP's own documentation,
 * which is not in this repository.  The offsets and fields below follow
 * the DW_apb_ssi map; those marked [M] were confirmed on the board by
 * writing all ones, then zero, and reading back with the block disabled,
 * and by the transfers of docs/spi.md.  The rest stays [U].
 *
 * The blocks have no atomic aliases (datasheet Table 52, "N"), so every
 * register is read-modify-written under the driver's lock.
 */

#ifndef _RP1SPI_REG_H_
#define	_RP1SPI_REG_H_

/* Register offsets: [M] where noted, else [U]. */
#define	RP1SPI_CTRLR0		0x00	/* control 0: frame, mode, TMOD [M] */
#define	RP1SPI_CTRLR1		0x04	/* receive frame count, 16 bits [M] */
#define	RP1SPI_SSIENR		0x08	/* SSI enable [M] */
#define	RP1SPI_SER		0x10	/* chip selects, a bit each [M] */
#define	RP1SPI_BAUDR		0x14	/* baud divider, bits 15:1 [M] */
#define	RP1SPI_TXFTLR		0x18	/* transmit FIFO threshold */
#define	RP1SPI_RXFTLR		0x1c	/* receive FIFO threshold */
#define	RP1SPI_TXFLR		0x20	/* transmit FIFO level [M] */
#define	RP1SPI_RXFLR		0x24	/* receive FIFO level */
#define	RP1SPI_SR		0x28	/* status [M] */
#define	RP1SPI_IMR		0x2c	/* interrupt mask, 6 bits [M] */
#define	RP1SPI_ISR		0x30	/* interrupt status, masked */
#define	RP1SPI_RISR		0x34	/* interrupt status, raw */
#define	RP1SPI_TXOICR		0x38	/* clear TX overflow (read) */
#define	RP1SPI_RXOICR		0x3c	/* clear RX overflow (read) */
#define	RP1SPI_RXUICR		0x40	/* clear RX underflow (read) */
#define	RP1SPI_ICR		0x48	/* clear all (read) */
#define	RP1SPI_VERSION_REG	0x5c	/* SSI_VERSION_ID [M] */
#define	RP1SPI_DR		0x60	/* data window 0x60-0xec [M] */
#define	RP1SPI_RX_SAMPLE_DLY	0xf0	/* RX sample delay, clk_sys [M] */

/* SSI_VERSION_ID of v4.02a: the ASCII of "402*" [M]. */
#define	RP1SPI_VERSION_ID	0x3430322au

/*
 * CTRLR0 fields.  Writable bits [M]: 15:6, 20:16 and 24; bits 3:0 read
 * as 0 (DFS unused, DFS_32 sets the frame).  Reset value 0x01070000:
 * 8-bit frames with SSTE set, so the driver clears SSTE.
 */
#define	RP1SPI_CTRLR0_DFS_MASK	0x0000000fu	/* frame size - 1, ignored */
#define	RP1SPI_CTRLR0_SCPH	(1u << 6)	/* clock phase: CPHA */
#define	RP1SPI_CTRLR0_SCPOL	(1u << 7)	/* clock polarity: CPOL */
#define	RP1SPI_CTRLR0_TMOD_SHIFT	8	/* 0 = transmit and receive */
#define	RP1SPI_CTRLR0_DFS32_SHIFT	16	/* frame size - 1, 5 bits */
#define	RP1SPI_CTRLR0_SSTE	(1u << 24)	/* ss_n toggles between frames */

/* SR bits [U]. */
#define	RP1SPI_SR_BUSY		(1u << 0)
#define	RP1SPI_SR_TFNF		(1u << 1)	/* transmit FIFO not full */
#define	RP1SPI_SR_TFE		(1u << 2)	/* transmit FIFO empty */
#define	RP1SPI_SR_RFNE		(1u << 3)	/* receive FIFO not empty */

/* IMR, ISR and RISR bits [U]. */
#define	RP1SPI_INT_TXE		(1u << 0)	/* TX level <= threshold */
#define	RP1SPI_INT_TXO		(1u << 1)	/* TX overflow */
#define	RP1SPI_INT_RXU		(1u << 2)	/* RX underflow */
#define	RP1SPI_INT_RXO		(1u << 3)	/* RX overflow */
#define	RP1SPI_INT_RXF		(1u << 4)	/* RX level > threshold */
#define	RP1SPI_INT_ERRORS	(RP1SPI_INT_TXO | RP1SPI_INT_RXU | \
				    RP1SPI_INT_RXO)

/*
 * RX_SAMPLE_DLY: the delay field, bits 7:0 [M] (0x100 and bit 16 read
 * back as 0).  Like CTRLR0 and BAUDR it ignores writes while SSIENR is 1
 * [M]: it is programmed with the block disabled.
 */
#define	RP1SPI_RX_SAMPLE_DLY_MAX	0xffu

/* Highest even BAUDR value: the field is 16 bits, bit 0 reads 0 [M]. */
#define	RP1SPI_BAUDR_MAX	0xfffeu

#endif /* _RP1SPI_REG_H_ */
