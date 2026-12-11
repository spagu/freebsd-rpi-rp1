/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The kernel-independent part of rp1's clocks: what rate a generator's
 * registers give, which generator a contract clock id is, which may be
 * switched, and when an enable or disable has to touch the hardware.
 * Built into the module and into the host tests
 * (tests/test_rp1_clk_logic.c).  docs/clocks.md marks what is [M] and
 * what is [U].
 */

#ifndef _RP1_CLK_LOGIC_H_
#define	_RP1_CLK_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

/* No generator known for a clock id. */
#define	RP1_CLK_GEN_NONE	(-1)

/*
 * Generators below this one are never written [M]: g = 0 reads CTRL 0x2
 * without bit 11 and is the leading clk_sys candidate, g = 1 and 2 do not
 * take bit 11 (docs/clocks.md).
 */
#define	RP1_CLK_GEN_FIXED	3

/* CTRL [1:0]: 0x2 on g = 0 only; a glitch-free source select [U]. */
#define	RP1_CLK_CTRL_GLMUX	0x00000003u

/*
 * Use count of one generator; rp1 stops it only if it started it, and
 * puts back the words rp1ClockStart() found when it wrote the generator.
 */
struct rp1ClkUse {
	uint32_t	refs;
	bool		ours;	/* off when first enabled, so rp1 started it */
	bool		saved;	/* old holds the words before rp1ClockStart() */
	uint32_t	old[3];	/* CTRL, DIV_INT, DIV_FRAC */
};

/* True when CTRL has the enable bit set. */
bool		rp1ClkEnabled(uint32_t ctrl);

/*
 * True when a generator reading ctrl may be running, so rp1 must not
 * program it nor take it over: the enable bit set, or a source selected
 * in CTRL [1:0] (g = 0 runs with 0x2 and bit 11 clear [M]).
 */
bool		rp1ClkMaybeOn(uint32_t ctrl);

/* Rate of the generator's source in Hz; 0 when the source is unknown. */
uint64_t	rp1ClkParentHz(uint32_t ctrl);

/*
 * Rate in Hz of a generator: parent / (divInt + frac / 65536), the
 * fraction in DIV_FRAC [31:16].  0 when the parent or the divider is
 * unknown (divInt 0 is [U] and decoded as unknown).
 */
uint64_t	rp1ClkRateHz(uint32_t ctrl, uint32_t divInt, uint32_t divFrac);

/* The map from clock id to generator before any tunable. */
void		rp1ClkMapDefault(int map[]);

/*
 * The generator a tunable gives clock id clock: gen if it is a generator,
 * otherwise RP1_CLK_GEN_NONE.  clk_pwm1's generator is refused for every
 * id but RP1_CLK_PWM1: no other clock may be counted on the fan's clock.
 * Generators below RP1_CLK_GEN_FIXED are refused for every id but
 * RP1_CLK_SYS, which is only read (rp1ClockRate()) and never switched.
 */
int		rp1ClkMapValue(unsigned int clock, int gen);

/*
 * The generator of a clock id: 0 and *gen set, EINVAL for an unknown id,
 * ENOENT when no generator is known for it.
 */
int		rp1ClkGenerator(const int map[], unsigned int clock, int *gen);

/*
 * 0 when a generator may be switched on or off, EPERM for generators
 * below RP1_CLK_GEN_FIXED, for the generator clk_sys is mapped to and
 * for clk_pwm1 unless pwm1 (hw.rp1.pwm1=1: the PWM1 block and its clock
 * are handed to rp1pwm instead of rp1fan).
 */
int		rp1ClkSwitchable(const int map[], int gen, bool pwm1);

/*
 * The DIV_INT and DIV_FRAC words that give hz from parentHz, the divider
 * rounded to the nearest 1/65536.  0, or EINVAL when hz is 0, above the
 * parent or so low that DIV_INT would pass RP1_CLK_DIV_INT_MAX.
 */
int		rp1ClkDivider(uint64_t parentHz, uint64_t hz, uint32_t *divInt,
		    uint32_t *divFrac);

/*
 * What rp1ClockStart() does with a generator that reads ctrl, divInt,
 * divFrac when it wants the words want*: 0 and *write false when it
 * already runs with them, 0 and *write true when it is stopped, EBUSY
 * when it runs with other words (someone else set it up) or may run
 * without bit 11 (rp1ClkMaybeOn()).  CTRL bit 28, which the chip sets on
 * a running generator, is left out of the match.
 */
int		rp1ClkStartStep(const uint32_t cur[3], const uint32_t want[3],
		    bool *write);

/*
 * True for a generator rp1 never stops and never counts: clk_pwm1, which
 * drives the fan after every module is unloaded.  The use functions below
 * take the generator and leave use untouched for a kept one, so no
 * sequence of enable, start, disable and detach can make rp1 clear its
 * enable bit or write back its words.
 */
bool		rp1ClkKept(int gen);

/*
 * One more user of generator gen after rp1ClockStart() returned 0: wrote
 * says it wrote the generator, cur the words it found then.  The first
 * user decides, as in rp1ClkEnableStep(): rp1 stops the generator at the
 * last disable only when it wrote it, and then puts cur back.  Nothing
 * for a kept generator.
 */
void		rp1ClkStartUse(struct rp1ClkUse *use, int gen, bool wrote,
		    const uint32_t cur[3]);

/*
 * One more user of generator gen reading ctrl; true when the caller must
 * set the enable bit.  Only a generator that is not rp1ClkMaybeOn() is
 * set, and only then does rp1 stop it at the last disable.  A kept
 * generator is not counted: true when it is off, and nothing will clear
 * the bit again.
 */
bool		rp1ClkEnableStep(struct rp1ClkUse *use, int gen, uint32_t ctrl);

/*
 * One user less of generator gen: EINVAL without a user, otherwise 0,
 * *clear true when the caller must clear the enable bit and *restore
 * true when it must then write back use->old (only with *clear).  For a
 * kept generator always 0 with *clear and *restore false.
 */
int		rp1ClkDisableStep(struct rp1ClkUse *use, int gen, bool *clear,
		    bool *restore);

/*
 * At detach, with the children gone: true when rp1 must stop generator
 * gen because a user is left over and rp1 started it; never for a kept
 * generator.  The caller restores use->old when use->saved.
 */
bool		rp1ClkLeftOver(const struct rp1ClkUse *use, int gen);

#endif /* _RP1_CLK_LOGIC_H_ */
