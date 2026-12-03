/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Registers of an RP1 PWM block, all [R] (RP1 datasheet, section 3.4.5,
 * Tables 25 to 34).  PWM0 at 0x098000, PWM1 at 0x09c000 of the window,
 * each in one 16 KiB slot (rp1_bus.h, memory rid RP1_RID_MEM).
 */

#ifndef _RP1PWM_REG_H_
#define	_RP1PWM_REG_H_

#define	RP1PWM_CHANNELS		4	/* section 3.4.2 */

/* GLOBAL_CTRL (Table 26). */
#define	RP1PWM_GLOBAL_CTRL	0x00
#define	RP1PWM_GLOBAL_SET_UPDATE 0x80000000u	/* self-clearing */
#define	RP1PWM_GLOBAL_CHAN_EN(c) (1u << (c))	/* bits 3:0 */
#define	RP1PWM_GLOBAL_CHAN_ALL	0x0000000fu

/*
 * Channel c: CTRL, RANGE, PHASE, DUTY at 0x14, 0x18, 0x1c, 0x20 plus
 * 0x10 * c (Table 25).  PHASE is never written: on PWM1, CHAN2_PHASE
 * (0x3c) is where rp1fan reads the fan's speed [M].
 */
#define	RP1PWM_CHAN_CTRL(c)	(0x14 + 0x10 * (c))
#define	RP1PWM_CHAN_RANGE(c)	(0x18 + 0x10 * (c))
#define	RP1PWM_CHAN_PHASE(c)	(0x1c + 0x10 * (c))
#define	RP1PWM_CHAN_DUTY(c)	(0x20 + 0x10 * (c))
#define	RP1PWM_INTS		0x60	/* last register */
#define	RP1PWM_REG_SIZE		0x64

/*
 * CHANx_CTRL (Table 31).  Bits 31:9 (sigma-delta bias and width) are
 * left as found; bits 8:0 are written as a whole.
 */
#define	RP1PWM_CTRL_LOW		0x000001ffu	/* bits 8:0 */
#define	RP1PWM_CTRL_FIFO_POP	0x00000100u	/* reset value 1 */
#define	RP1PWM_CTRL_DITHER	0x00000080u
#define	RP1PWM_CTRL_SDM		0x00000040u
#define	RP1PWM_CTRL_USEFIFO	0x00000020u
#define	RP1PWM_CTRL_BIND	0x00000010u
#define	RP1PWM_CTRL_INVERT	0x00000008u
#define	RP1PWM_CTRL_MODE	0x00000007u
#define	RP1PWM_MODE_ZERO	0	/* output 0 */
#define	RP1PWM_MODE_TRAILING	1	/* trailing-edge mark-space */

#endif /* _RP1PWM_REG_H_ */
