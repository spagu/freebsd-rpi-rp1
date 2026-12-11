/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The board's MAC address from the firmware mailbox, kernel-independent
 * part.  See rp1eth_mbox.h.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <string.h>
#endif

#include "rp1eth_mbox.h"

bool
rp1ethMboxBoardOk(const char *product)
{

	return (product != NULL && strcmp(product, RP1ETH_MBOX_PRODUCT) == 0);
}

bool
rp1ethMboxBusAddr(uint64_t phys, uint64_t len, uint32_t *bus)
{

	if (len == 0 || (phys & (RP1ETH_MBOX_ALIGN - 1)) != 0 ||
	    phys >= RP1ETH_MBOX_DMA_SIZE || len > RP1ETH_MBOX_DMA_SIZE - phys)
		return (false);
	*bus = (uint32_t)(RP1ETH_MBOX_DMA_BUS + phys);
	return (true);
}

size_t
rp1ethMboxMacRequest(uint32_t *buf, size_t capWords)
{

	if (buf == NULL || capWords < RP1ETH_MBOX_MSG_WORDS)
		return (0);
	memset(buf, 0, RP1ETH_MBOX_MSG_BYTES);
	buf[0] = RP1ETH_MBOX_MSG_BYTES;
	buf[1] = 0;				/* process request */
	buf[2] = RP1ETH_MBOX_TAG_MAC;
	buf[3] = RP1ETH_MBOX_VAL_WORDS * 4;	/* value buffer */
	buf[4] = 0;				/* request length */
	return (RP1ETH_MBOX_MSG_BYTES);
}

int
rp1ethMboxMacReply(const uint32_t *buf, size_t capWords,
    uint8_t mac[RP1ETH_ETHER_LEN])
{
	uint8_t m[RP1ETH_ETHER_LEN];

	if (buf == NULL || capWords < RP1ETH_MBOX_MSG_WORDS ||
	    buf[0] < RP1ETH_MBOX_MSG_BYTES || buf[0] > capWords * 4 ||
	    buf[3] != RP1ETH_MBOX_VAL_WORDS * 4)
		return (EINVAL);
	if (buf[1] != RP1ETH_MBOX_CODE_OK)
		return (EIO);
	if (buf[2] != RP1ETH_MBOX_TAG_MAC ||
	    (buf[4] & RP1ETH_MBOX_TAG_RESP) == 0 ||
	    (buf[4] & ~RP1ETH_MBOX_TAG_RESP) < RP1ETH_ETHER_LEN)
		return (EPROTO);
	/* Bytes in network order: octet 0 first in memory. */
	memcpy(m, &buf[RP1ETH_MBOX_HDR_WORDS], sizeof(m));
	if (!rp1ethEtherUsable(m))
		return (EADDRNOTAVAIL);
	memcpy(mac, m, sizeof(m));
	return (0);
}

static void
pause1(const struct rp1ethMboxHw *hw)
{

	if (hw->delayUs != NULL)
		hw->delayUs(1);
}

int
rp1ethMboxCall(const struct rp1ethMboxHw *hw, uint32_t addr)
{
	uint32_t i, word;

	if ((addr & RP1ETH_MBOX_CHAN_MASK) != 0)
		return (EINVAL);
	/* Stale words, e.g. a reply nobody read. */
	for (i = 0; i < hw->pollLimit &&
	    (hw->regs[RP1ETH_MBOX_STATUS] & RP1ETH_MBOX_EMPTY) == 0; i++)
		(void)hw->regs[RP1ETH_MBOX_RD];
	for (i = 0; (hw->regs[RP1ETH_MBOX_STATUS] & RP1ETH_MBOX_FULL) != 0;
	    i++) {
		if (i == hw->pollLimit)
			return (ETIMEDOUT);
		pause1(hw);
	}
	hw->regs[RP1ETH_MBOX_WRITE] = addr | RP1ETH_MBOX_CHAN_PROP;
	for (i = 0; i < hw->pollLimit; i++) {
		if ((hw->regs[RP1ETH_MBOX_STATUS] & RP1ETH_MBOX_EMPTY) != 0) {
			pause1(hw);
			continue;
		}
		word = hw->regs[RP1ETH_MBOX_RD];
		if ((word & RP1ETH_MBOX_CHAN_MASK) == RP1ETH_MBOX_CHAN_PROP)
			return ((word & ~RP1ETH_MBOX_CHAN_MASK) == addr ? 0 :
			    EIO);
	}
	return (ETIMEDOUT);
}
