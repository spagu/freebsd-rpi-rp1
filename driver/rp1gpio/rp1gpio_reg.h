/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Registers of the RP1 GPIO blocks, as offsets inside one bank's slot of
 * each kind (pin control, RIO, pads).  The rp1 bus hands out one 0x4000
 * slot per bank and kind (driver/include/rp1_bus.h).  Facts are from the
 * RP1 Peripherals datasheet (DS) [R], from rp1fan running on the board
 * [M], or marked [U] with the board check (docs/gpio.md).
 */

#ifndef _RP1GPIO_REG_H_
#define	_RP1GPIO_REG_H_

/*
 * First pin of each bank.  Bank 0 is GPIO 0-27 (DS 3.1); DS calls banks 1
 * and 2 internal and gives no pin count.  28-33 and 34-53 are [U]: read
 * every CTRL entry of banks 1 and 2 on the board (docs/gpio.md).
 */
#define	RP1GPIO_BANK1_FIRST	28
#define	RP1GPIO_BANK2_FIRST	34

/* Size of one bank's slot of each kind, aliases included. */
#define	RP1GPIO_SLOT_SIZE	0x4000

/*
 * Atomic aliases of every register in a slot (DS 2.4; RIO has them too,
 * DS 3.3): a write to reg + XOR/SET/CLR flips/sets/clears only the bits
 * written as 1.
 */
#define	RP1GPIO_ALIAS_XOR	0x1000
#define	RP1GPIO_ALIAS_SET	0x2000
#define	RP1GPIO_ALIAS_CLR	0x3000

/* Pin control (io_bank): STATUS and CTRL per pin, stride 8 (DS tables 6-8). */
#define	RP1GPIO_STATUS(j)	((j) * 8)
#define	RP1GPIO_CTRL(j)		((j) * 8 + 4)

#define	RP1GPIO_CTRL_FUNCSEL	0x0000001fu	/* function, reset 0x1f */
#define	RP1GPIO_CTRL_OUTOVER	0x00003000u	/* 0 = from function */
#define	RP1GPIO_CTRL_OEOVER	0x0000c000u	/* 0 = from function */
#define	RP1GPIO_FUNC_SYS_RIO	5u		/* a5: SYS_RIO, plain GPIO (DS table 4) */

/*
 * RIO, one bit per pin of the bank (DS 3.3).  DS names OUT, OE,
 * NOSYNC_IN and SYNC_IN but gives no offsets; 0x00, 0x04, 0x08 assume that
 * order at 4-byte steps and are [U]: drive a jumpered header pin through
 * OUT and OE and read the other pin at 0x08 and 0x0c (docs/gpio.md).
 */
#define	RP1GPIO_RIO_OUT		0x00
#define	RP1GPIO_RIO_OE		0x04
#define	RP1GPIO_RIO_IN		0x08

/* Pads: VOLTAGE_SELECT at 0, then one register per pin (DS tables 19-21). */
#define	RP1GPIO_PAD(j)		(0x04 + (j) * 4)

#define	RP1GPIO_PAD_SLEWFAST	0x01u
#define	RP1GPIO_PAD_SCHMITT	0x02u
#define	RP1GPIO_PAD_PDE		0x04u	/* pull down */
#define	RP1GPIO_PAD_PUE		0x08u	/* pull up */
#define	RP1GPIO_PAD_DRIVE	0x30u
#define	RP1GPIO_PAD_IE		0x40u	/* input enable, reset 0 */
#define	RP1GPIO_PAD_OD		0x80u	/* output disable, reset 1 */

#endif /* _RP1GPIO_REG_H_ */
