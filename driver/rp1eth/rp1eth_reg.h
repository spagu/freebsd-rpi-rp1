/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Registers of eth_cfg, the wrapper around RP1's Ethernet MAC, as
 * offsets inside its slot (memory rid RP1_ETH_RID_CFG of the cgem
 * child).  All [R] from the RP1 Peripherals datasheet (DS), chapter 7,
 * Tables 132 to 144.  The MAC's own registers belong to cgem(4), but for
 * the address pair at the end.
 */

#ifndef _RP1ETH_REG_H_
#define	_RP1ETH_REG_H_

/* One slot, aliases included (DS Table 132: eth_cfg is "Atomic Y"). */
#define	RP1ETH_CFG_SIZE		0x4000

/* Atomic aliases of every register (DS 2.4). */
#define	RP1ETH_ALIAS_SET	0x2000
#define	RP1ETH_ALIAS_CLR	0x3000

/* CONTROL (DS Table 134). */
#define	RP1ETH_CFG_CONTROL	0x00
#define	RP1ETH_CONTROL_MEM_PD	(1u << 4)	/* memory power down; reset 0 */

/* STATUS, read only (DS Table 135); printed at attach for the board. */
#define	RP1ETH_CFG_STATUS	0x04

/* CLKGEN, the RGMII transmit clock (DS Table 139). */
#define	RP1ETH_CFG_CLKGEN	0x14
#define	RP1ETH_CLKGEN_TXCLKDELEN (1u << 9)	/* delay on rgmii_tx_clk; 0 */
#define	RP1ETH_CLKGEN_ENABLE	(1u << 7)	/* clean start/stop; reset 1 */
#define	RP1ETH_CLKGEN_KILL	(1u << 6)	/* asynchronous stop; reset 0 */

/* INTE, interrupt enable of the wrapper (DS Table 142). */
#define	RP1ETH_CFG_INTE		0x20
#define	RP1ETH_INT_ETHERNET	(1u << 0)	/* top-level IP interrupt; 0 */

/*
 * The one MAC register pair rp1eth touches, in memory rid 0 (the GEM,
 * otherwise cgem(4)'s): specific address 1, bottom and top, as
 * CGEM_SPEC_ADDR_LOW(0) and CGEM_SPEC_ADDR_HI(0) of
 * sys/dev/cadence/if_cgem_hw.h:209-210 [R].  Writing it before cgem's
 * attach hands cgem the address hw.rp1eth.ether names
 * (if_cgem.c:249-262 takes the first non-zero pair).
 */
#define	RP1ETH_MAC_SPEC_BOTTOM	0x088
#define	RP1ETH_MAC_SPEC_TOP	0x08c
#define	RP1ETH_MAC_SPEC_END	0x090		/* bytes rid 0 must have */

#endif /* _RP1ETH_REG_H_ */
