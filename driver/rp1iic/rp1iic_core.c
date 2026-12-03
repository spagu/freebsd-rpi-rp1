/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The ig4iic core, compiled into rp1iic.ko.  ig4.ko exports no symbols,
 * so a front-end cannot call into it; the core's source, unmodified, is
 * built in here instead (docs/i2c.md).  Including the file, rather than
 * listing it in SRCS, is what lets rp1iicCoreKeepTimings() reach the
 * core's `ig4_timings`, which is static.
 */

#include <sys/param.h>
#include <sys/systm.h>

#include <dev/ichiic/ig4_iic.c>

#include "rp1iic_core.h"

/*
 * ig4iic_get_config() replaces the SCL counts of the controller by ones
 * computed for a fixed ic_clk of 100 MHz (IG4_EMAG) unless `ig4_timings`
 * is 3, "do not change".  RP1's ic_clk is clk_sys, typically 200 MHz, so
 * the front-end writes the right counts into the controller before
 * ig4iic_attach() and this keeps them.
 */
void
rp1iicCoreKeepTimings(void)
{

	ig4_timings = 3;
}
