/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The board's MAC address from the VideoCore firmware mailbox, the parts
 * that need no kernel: the board check, the bus address of the message
 * buffer, the "get board MAC address" message and the register exchange.
 * Built into the module (rp1eth_mbox.c is the kernel glue) and into the
 * host tests (tests/test_rp1eth_mbox.c).
 *
 * This is a second mailbox client next to rpifreq's in the freebsd-rpi-soc
 * repository.  Neither exports an interface the other could call, and the
 * tree's bcm2835_mbox attaches on simplebus by device tree only, so it is
 * absent on the Pi 5 booted through ACPI.  The two clients share no lock,
 * so rp1eth asks only while no other client is attached (rp1eth_mbox.c).
 *
 * Board facts, all of the freebsd-rpi-soc project (driver/common/
 * rpisoc_board.c, Pi 5 profile; docs/modules.md), measured there on this
 * board with rpifreq's exchanges:
 *	mailbox block at CPU physical 0x10_7c01_3880
 *	message buffer in the first GiB of CPU physical memory, handed over
 *	at bus address 0xc000_0000 + physical (the soc bus's dma-ranges)
 *	SMBIOS product "Raspberry Pi 5 Model B"
 * Register offsets and bits are those of the tree's bcm2835_mbox.c [R]:
 * READ 0x00, STATUS 0x18 (bit 31 FULL, bit 30 EMPTY), WRITE 0x20; a word
 * is a 16-byte aligned bus address in bits 31:4 and the channel in 3:0.
 * Property channel 8, message layout of bcm2835_mbox_prop.h [R]; tag
 * 0x00010003, empty request, 6 byte reply in network byte order [R: the
 * vendor's "Mailbox property interface" page].
 */

#ifndef _RP1ETH_MBOX_H_
#define	_RP1ETH_MBOX_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

#include "rp1eth_logic.h"

#define	RP1ETH_MBOX_PRODUCT	"Raspberry Pi 5 Model B"
#define	RP1ETH_MBOX_BASE	0x107c013880UL
#define	RP1ETH_MBOX_DMA_SIZE	0x40000000UL	/* CPU 0 .. 1 GiB - 1 */
#define	RP1ETH_MBOX_DMA_BUS	0xc0000000UL	/* bus address of CPU 0 */

#define	RP1ETH_MBOX_RD		(0x00 / 4)	/* word indexes */
#define	RP1ETH_MBOX_STATUS	(0x18 / 4)
#define	RP1ETH_MBOX_WRITE	(0x20 / 4)
#define	RP1ETH_MBOX_SPAN	0x24		/* bytes from the base */
#define	RP1ETH_MBOX_FULL	0x80000000u
#define	RP1ETH_MBOX_EMPTY	0x40000000u
#define	RP1ETH_MBOX_CHAN_MASK	0x0000000fu
#define	RP1ETH_MBOX_CHAN_PROP	8u

#define	RP1ETH_MBOX_TAG_MAC	0x00010003u
#define	RP1ETH_MBOX_CODE_OK	0x80000000u
#define	RP1ETH_MBOX_TAG_RESP	0x80000000u

/* Size, code, tag, value size, length; two value words; end tag. */
#define	RP1ETH_MBOX_HDR_WORDS	5
#define	RP1ETH_MBOX_VAL_WORDS	2
#define	RP1ETH_MBOX_MSG_WORDS	\
	(RP1ETH_MBOX_HDR_WORDS + RP1ETH_MBOX_VAL_WORDS + 1)
#define	RP1ETH_MBOX_MSG_BYTES	(RP1ETH_MBOX_MSG_WORDS * 4)
#define	RP1ETH_MBOX_ALIGN	16

/* True only for the board whose mailbox facts were measured. */
bool	rp1ethMboxBoardOk(const char *product);

/*
 * The bus address the firmware is given for the `len` bytes at CPU
 * physical `phys`.  False when len is 0, when any byte is outside the
 * first GiB or when phys is not 16-byte aligned; *bus is then untouched.
 */
bool	rp1ethMboxBusAddr(uint64_t phys, uint64_t len, uint32_t *bus);

/*
 * Write the "get board MAC address" request into buf (capWords words).
 * Returns its size in bytes, or 0 when buf is NULL or too small.
 */
size_t	rp1ethMboxMacRequest(uint32_t *buf, size_t capWords);

/*
 * Check the reply in buf (capWords words) and copy the address to mac.
 *	EINVAL		NULL, a size word below the request's or beyond
 *			capWords, or a value buffer size other than 8
 *	EIO		response code not 0x80000000
 *	EPROTO		other tag, tag response bit 31 clear, length below 6
 *	EADDRNOTAVAIL	all-zero or multicast address
 * mac is written only on 0.
 */
int	rp1ethMboxMacReply(const uint32_t *buf, size_t capWords,
	    uint8_t mac[RP1ETH_ETHER_LEN]);

/* The registers as words, with the wait between two status reads. */
struct rp1ethMboxHw {
	volatile uint32_t	*regs;
	uint32_t		pollLimit;	/* status reads per step */
	void			(*delayUs)(uint32_t us);
};

/*
 * One exchange on the property channel: read and drop what MAIL0 holds
 * (at most pollLimit words), write `addr | 8` once WRITE is not full,
 * then read MAIL0 until a channel 8 word comes.  0 when that word is
 * `addr`; EINVAL for an addr with any of bits 3:0 set; ETIMEDOUT when
 * WRITE stays full or no channel 8 word comes in pollLimit status reads;
 * EIO when the channel 8 word is another buffer's.
 */
int	rp1ethMboxCall(const struct rp1ethMboxHw *hw, uint32_t addr);

#endif /* _RP1ETH_MBOX_H_ */
