/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* What rp1iic.c needs of the ig4iic core built in by rp1iic_core.c. */

#ifndef _RP1IIC_CORE_H_
#define	_RP1IIC_CORE_H_

/* Make the core keep the SCL counts found in the controller. */
void	rp1iicCoreKeepTimings(void);

#endif /* _RP1IIC_CORE_H_ */
