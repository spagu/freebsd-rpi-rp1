/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Host tests for driver/rp1eth/rp1eth_mbox_logic.c, linked into
 * test_rp1eth_logic; returns its own failure count to main.  The
 * mailbox is an array of words; the delay hook plays the firmware.  The
 * addresses are made up (locally administered, 0x02 first octet).
 */

#include <errno.h>
#include <string.h>

#include "check.h"
#include "rp1eth_mbox.h"

int	testMbox(void);

#define	NREGS	(RP1ETH_MBOX_SPAN / 4)
#define	ADDR	0xc0001230u		/* a 16-byte aligned bus address */

static volatile uint32_t regs[NREGS];

/* What the delay hook does at each call. */
static enum { FW_NONE, FW_UNFULL, FW_REPLY } fwAction;
static uint32_t fwReply;
static unsigned fwDelays;

static void
fwDelay(uint32_t us)
{

	CHECK(us == 1);
	fwDelays++;
	switch (fwAction) {
	case FW_UNFULL:
		regs[RP1ETH_MBOX_STATUS] &= ~RP1ETH_MBOX_FULL;
		break;
	case FW_REPLY:
		regs[RP1ETH_MBOX_RD] = fwReply;
		regs[RP1ETH_MBOX_STATUS] &= ~RP1ETH_MBOX_EMPTY;
		break;
	default:
		break;
	}
}

static void
fwReset(uint32_t status, uint32_t rd, int action, uint32_t reply)
{

	size_t i;

	for (i = 0; i < NREGS; i++)
		regs[i] = 0;
	regs[RP1ETH_MBOX_STATUS] = status;
	regs[RP1ETH_MBOX_RD] = rd;
	fwAction = action;
	fwReply = reply;
	fwDelays = 0;
}

static void
testCall(void)
{
	struct rp1ethMboxHw hw = { regs, 50, fwDelay };

	/* Empty, not full: write at once, the reply comes after a wait. */
	fwReset(RP1ETH_MBOX_EMPTY, 0, FW_REPLY, ADDR | 8);
	CHECK(rp1ethMboxCall(&hw, ADDR) == 0);
	CHECK(regs[RP1ETH_MBOX_WRITE] == (ADDR | 8));
	CHECK(fwDelays == 1);

	/* Low bits set: nothing written. */
	fwReset(RP1ETH_MBOX_EMPTY, 0, FW_REPLY, ADDR | 8);
	CHECK(rp1ethMboxCall(&hw, ADDR | 4) == EINVAL);
	CHECK(regs[RP1ETH_MBOX_WRITE] == 0);

	/* Full for a while, then free. */
	fwReset(RP1ETH_MBOX_FULL | RP1ETH_MBOX_EMPTY, 0, FW_UNFULL, 0);
	CHECK(rp1ethMboxCall(&hw, ADDR) == ETIMEDOUT);
	CHECK(regs[RP1ETH_MBOX_WRITE] == (ADDR | 8));
	CHECK(fwDelays == 1 + hw.pollLimit);

	/* Full for ever: nothing written. */
	fwReset(RP1ETH_MBOX_FULL | RP1ETH_MBOX_EMPTY, 0, FW_NONE, 0);
	CHECK(rp1ethMboxCall(&hw, ADDR) == ETIMEDOUT);
	CHECK(regs[RP1ETH_MBOX_WRITE] == 0);
	CHECK(fwDelays == hw.pollLimit);

	/* A stale channel 8 word that stays: drained, then taken as ours. */
	fwReset(0, 0xc0004560u | 8, FW_NONE, 0);
	CHECK(rp1ethMboxCall(&hw, ADDR) == EIO);
	CHECK(regs[RP1ETH_MBOX_WRITE] == (ADDR | 8));

	/* Words of another channel only: dropped until the limit. */
	fwReset(0, ADDR | 1, FW_NONE, 0);
	CHECK(rp1ethMboxCall(&hw, ADDR) == ETIMEDOUT);
	CHECK(fwDelays == 0);

	/* The reply of another buffer. */
	fwReset(RP1ETH_MBOX_EMPTY, 0, FW_REPLY, 0xc0007890u | 8);
	CHECK(rp1ethMboxCall(&hw, ADDR) == EIO);

	/* No reply, no delay hook. */
	hw.delayUs = NULL;
	fwReset(RP1ETH_MBOX_EMPTY, 0, FW_NONE, 0);
	CHECK(rp1ethMboxCall(&hw, ADDR) == ETIMEDOUT);
	CHECK(regs[RP1ETH_MBOX_WRITE] == (ADDR | 8));
}

static void
testBoard(void)
{

	CHECK(rp1ethMboxBoardOk("Raspberry Pi 5 Model B"));
	CHECK(!rp1ethMboxBoardOk(NULL));
	CHECK(!rp1ethMboxBoardOk(""));
	CHECK(!rp1ethMboxBoardOk("Raspberry Pi 4 Model B"));
	CHECK(!rp1ethMboxBoardOk("Raspberry Pi 5 Model B Rev 1.0"));
	CHECK(!rp1ethMboxBoardOk("Raspberry Pi 5"));
}

static void
testBusAddr(void)
{
	uint32_t bus;

	bus = 0x55;
	CHECK(rp1ethMboxBusAddr(0, 32, &bus) && bus == 0xc0000000u);
	CHECK(rp1ethMboxBusAddr(0x1230, 32, &bus) && bus == 0xc0001230u);
	CHECK(rp1ethMboxBusAddr(0x3fffffe0, 32, &bus) &&
	    bus == 0xffffffe0u);
	bus = 0x55;
	CHECK(!rp1ethMboxBusAddr(0x3ffffff0, 32, &bus));	/* runs over */
	CHECK(!rp1ethMboxBusAddr(0x40000000, 32, &bus));	/* past 1 GiB */
	CHECK(!rp1ethMboxBusAddr(0x1000000000ULL, 32, &bus));
	CHECK(!rp1ethMboxBusAddr(0x1238, 32, &bus));	/* not aligned */
	CHECK(!rp1ethMboxBusAddr(0x1230, 0, &bus));
	CHECK(!rp1ethMboxBusAddr(0, 0x40000001ULL, &bus));
	CHECK(bus == 0x55);
}

static void
testRequest(void)
{
	uint32_t buf[RP1ETH_MBOX_MSG_WORDS + 1];
	size_t i;

	memset(buf, 0xa5, sizeof(buf));
	CHECK(rp1ethMboxMacRequest(buf, RP1ETH_MBOX_MSG_WORDS) == 32);
	CHECK(buf[0] == 32 && buf[1] == 0 && buf[2] == 0x00010003u &&
	    buf[3] == 8 && buf[4] == 0);
	for (i = 5; i < RP1ETH_MBOX_MSG_WORDS; i++)
		CHECK(buf[i] == 0);		/* values and end tag */
	CHECK(buf[RP1ETH_MBOX_MSG_WORDS] == 0xa5a5a5a5u);

	memset(buf, 0xa5, sizeof(buf));
	CHECK(rp1ethMboxMacRequest(buf, RP1ETH_MBOX_MSG_WORDS - 1) == 0);
	CHECK(buf[0] == 0xa5a5a5a5u);
	CHECK(rp1ethMboxMacRequest(NULL, RP1ETH_MBOX_MSG_WORDS) == 0);
}

/* A reply as the firmware should leave it, for 02:1a:b2:c3:d4:ef. */
static void
goodReply(uint32_t *buf)
{
	static const uint8_t mac[RP1ETH_ETHER_LEN] = {
		0x02, 0x1a, 0xb2, 0xc3, 0xd4, 0xef
	};

	rp1ethMboxMacRequest(buf, RP1ETH_MBOX_MSG_WORDS);
	buf[1] = 0x80000000u;
	buf[4] = 0x80000000u | 6;
	memcpy(&buf[5], mac, sizeof(mac));
}

static void
checkReply(const uint32_t *buf, size_t cap, int error)
{
	static const uint8_t untouched[RP1ETH_ETHER_LEN] = {
		0xee, 0xee, 0xee, 0xee, 0xee, 0xee
	};
	uint8_t mac[RP1ETH_ETHER_LEN];

	memcpy(mac, untouched, sizeof(mac));
	CHECK(rp1ethMboxMacReply(buf, cap, mac) == error);
	CHECK(memcmp(mac, untouched, sizeof(mac)) == 0);
}

static void
testReply(void)
{
	static const uint8_t want[RP1ETH_ETHER_LEN] = {
		0x02, 0x1a, 0xb2, 0xc3, 0xd4, 0xef
	};
	uint32_t buf[RP1ETH_MBOX_MSG_WORDS + 2];
	uint8_t mac[RP1ETH_ETHER_LEN];
	uint8_t *val = (uint8_t *)&buf[5];

	goodReply(buf);
	CHECK(rp1ethMboxMacReply(buf, RP1ETH_MBOX_MSG_WORDS, mac) == 0);
	CHECK(memcmp(mac, want, sizeof(mac)) == 0);
	/* A longer length (8, the whole value buffer) is fine. */
	goodReply(buf);
	buf[4] = 0x80000000u | 8;
	CHECK(rp1ethMboxMacReply(buf, RP1ETH_MBOX_MSG_WORDS, mac) == 0);
	/* A larger size word, inside a larger buffer, is fine. */
	goodReply(buf);
	buf[0] = 40;
	CHECK(rp1ethMboxMacReply(buf, RP1ETH_MBOX_MSG_WORDS + 2, mac) == 0);

	goodReply(buf);
	checkReply(NULL, RP1ETH_MBOX_MSG_WORDS, EINVAL);
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS - 1, EINVAL);
	buf[0] = 28;
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EINVAL);
	buf[0] = 36;
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EINVAL);
	goodReply(buf);
	buf[3] = 4;
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EINVAL);

	goodReply(buf);
	buf[1] = 0;				/* not processed */
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EIO);
	buf[1] = 0x80000001u;			/* parse error */
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EIO);

	goodReply(buf);
	buf[2] = 0x00010002u;
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EPROTO);
	goodReply(buf);
	buf[4] = 6;				/* response bit clear */
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EPROTO);
	buf[4] = 0x80000000u | 5;		/* too short */
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EPROTO);

	goodReply(buf);
	memset(val, 0, RP1ETH_ETHER_LEN);
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EADDRNOTAVAIL);
	val[0] = 0x01;				/* multicast */
	checkReply(buf, RP1ETH_MBOX_MSG_WORDS, EADDRNOTAVAIL);
}

int
testMbox(void)
{

	testCall();
	testBoard();
	testBusAddr();
	testRequest();
	testReply();
	return (checkFailures);
}
