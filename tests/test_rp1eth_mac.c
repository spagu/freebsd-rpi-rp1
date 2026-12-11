/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Host tests for the hw.rp1eth.ether part of driver/rp1eth/rp1eth_logic.c,
 * linked into test_rp1eth_logic; returns its own failure count to main.
 * The addresses are made up (locally administered, 0x02 first octet).
 */

#include <errno.h>
#include <string.h>

#include "check.h"
#include "rp1eth_logic.h"

int	testEther(void);

static const uint8_t untouched[RP1ETH_ETHER_LEN] = {
	0xee, 0xee, 0xee, 0xee, 0xee, 0xee
};

/* `s` must fail with `error` and leave mac as it was. */
static void
checkRefused(const char *s, int error)
{
	uint8_t mac[RP1ETH_ETHER_LEN];

	memcpy(mac, untouched, sizeof(mac));
	CHECK(rp1ethEtherParse(s, mac) == error);
	CHECK(memcmp(mac, untouched, sizeof(mac)) == 0);
}

static void
testEtherValid(void)
{
	static const uint8_t want[RP1ETH_ETHER_LEN] = {
		0x02, 0x1a, 0xb2, 0xc3, 0xd4, 0xef
	};
	uint8_t mac[RP1ETH_ETHER_LEN];

	CHECK(rp1ethEtherParse("02:1a:b2:c3:d4:ef", mac) == 0);
	CHECK(memcmp(mac, want, sizeof(mac)) == 0);
	/* Upper and mixed case are the same address. */
	memset(mac, 0, sizeof(mac));
	CHECK(rp1ethEtherParse("02:1A:B2:C3:D4:EF", mac) == 0);
	CHECK(memcmp(mac, want, sizeof(mac)) == 0);
	memset(mac, 0, sizeof(mac));
	CHECK(rp1ethEtherParse("02:1a:B2:c3:D4:eF", mac) == 0);
	CHECK(memcmp(mac, want, sizeof(mac)) == 0);
	/* Every digit value, and the broadcast-free extremes. */
	CHECK(rp1ethEtherParse("fe:ff:ff:ff:ff:ff", mac) == 0);
	CHECK(mac[0] == 0xfe && mac[5] == 0xff);
	CHECK(rp1ethEtherParse("00:00:00:00:00:01", mac) == 0);
	CHECK(mac[0] == 0 && mac[5] == 1);
	CHECK(rp1ethEtherParse("00:23:45:67:89:ab", mac) == 0);
	CHECK(mac[1] == 0x23 && mac[2] == 0x45 && mac[3] == 0x67 &&
	    mac[4] == 0x89 && mac[5] == 0xab);
}

static void
testEtherMalformed(void)
{

	checkRefused(NULL, EINVAL);
	checkRefused("", EINVAL);
	/* One digit short, one too many, one group short or extra. */
	checkRefused("02:1a:b2:c3:d4:e", EINVAL);
	checkRefused("02:1a:b2:c3:d4:eff", EINVAL);
	checkRefused("02:1a:b2:c3:d4", EINVAL);
	checkRefused("02:1a:b2:c3:d4:ef:01", EINVAL);
	/* Single-digit groups, as ether_aton(3) takes, are refused here. */
	checkRefused("2:1a:b2:c3:d4:ef0", EINVAL);
	/* Other separators and none. */
	checkRefused("02-1a-b2-c3-d4-ef", EINVAL);
	checkRefused("02.1a.b2.c3.d4.ef", EINVAL);
	checkRefused("021ab2c3d4ef", EINVAL);
	checkRefused("02:1a:b2:c3:d4-ef", EINVAL);
	/* Non-hexadecimal digits, first and second place, each range edge. */
	checkRefused("g2:1a:b2:c3:d4:ef", EINVAL);
	checkRefused("0g:1a:b2:c3:d4:ef", EINVAL);
	checkRefused("02:1a:b2:c3:d4:e/", EINVAL);
	checkRefused("02:1a:b2:c3:d4:e:", EINVAL);
	checkRefused("02:1a:b2:c3:d4:e@", EINVAL);
	checkRefused("02:1a:b2:c3:d4:eG", EINVAL);
	checkRefused("02:1a:b2:c3:d4:e`", EINVAL);
	checkRefused("02:1a:b2:c3:d4:eg", EINVAL);
	/* Spaces around or inside, a sign, a 0x prefix. */
	checkRefused(" 02:1a:b2:c3:d4:e", EINVAL);
	checkRefused("02:1a:b2:c3:d4:e ", EINVAL);
	checkRefused("02:1a:b2: 3:d4:ef", EINVAL);
	checkRefused("02:+a:b2:c3:d4:ef", EINVAL);
	checkRefused("0x2:1a:b2:c3:d4:e", EINVAL);
}

static void
testEtherRefusedAddress(void)
{

	/* All zero: cgem reads it as "no address". */
	checkRefused("00:00:00:00:00:00", EADDRNOTAVAIL);
	/* Multicast and broadcast: bit 0 of the first octet. */
	checkRefused("01:00:5e:00:00:01", EADDRNOTAVAIL);
	checkRefused("03:1a:b2:c3:d4:ef", EADDRNOTAVAIL);
	checkRefused("ff:ff:ff:ff:ff:ff", EADDRNOTAVAIL);
	checkRefused("FF:FF:FF:FF:FF:FF", EADDRNOTAVAIL);
}

static void
testEtherToSpec(void)
{
	static const uint8_t mac[RP1ETH_ETHER_LEN] = {
		0x02, 0x1a, 0xb2, 0xc3, 0xd4, 0xef
	};
	static const uint8_t high[RP1ETH_ETHER_LEN] = {
		0xfe, 0xff, 0xff, 0xff, 0xff, 0xff
	};
	uint32_t bottom, top;

	/* The byte order cgem_get_mac() reads back. */
	rp1ethEtherToSpec(mac, &bottom, &top);
	CHECK(bottom == 0xc3b21a02u);
	CHECK(top == 0xefd4u);
	CHECK((bottom & 0xff) == mac[0] && ((bottom >> 8) & 0xff) == mac[1] &&
	    ((bottom >> 16) & 0xff) == mac[2] && (bottom >> 24) == mac[3]);
	CHECK((top & 0xff) == mac[4] && (top >> 8) == mac[5]);
	/* Top octets do not spill into bits 16-31 of top. */
	rp1ethEtherToSpec(high, &bottom, &top);
	CHECK(bottom == 0xfffffffeu && top == 0xffffu);
}

static void
testEtherSource(void)
{
	uint8_t mac[RP1ETH_ETHER_LEN];

	/* Precedence: a valid tunable, the mailbox, cgem's own choice. */
	CHECK(rp1ethEtherSourceGet(true, 0, false, 0) == RP1ETH_ETHER_TUNABLE);
	CHECK(rp1ethEtherSourceGet(true, 0, true, 0) == RP1ETH_ETHER_TUNABLE);
	CHECK(rp1ethEtherSourceGet(true, 0, true, EIO) ==
	    RP1ETH_ETHER_TUNABLE);
	CHECK(rp1ethEtherSourceGet(false, 0, false, 0) == RP1ETH_ETHER_FOUND);
	CHECK(rp1ethEtherSourceGet(true, EINVAL, false, 0) ==
	    RP1ETH_ETHER_FOUND);
	CHECK(rp1ethEtherSourceGet(true, EADDRNOTAVAIL, false, 0) ==
	    RP1ETH_ETHER_FOUND);
	CHECK(rp1ethEtherSourceGet(false, EINVAL, false, 0) ==
	    RP1ETH_ETHER_FOUND);
	CHECK(rp1ethEtherSourceGet(false, 0, true, 0) == RP1ETH_ETHER_MAILBOX);
	CHECK(rp1ethEtherSourceGet(true, EINVAL, true, 0) ==
	    RP1ETH_ETHER_MAILBOX);
	CHECK(rp1ethEtherSourceGet(false, 0, true, ETIMEDOUT) ==
	    RP1ETH_ETHER_FOUND);
	CHECK(rp1ethEtherSourceGet(true, EINVAL, true, EADDRNOTAVAIL) ==
	    RP1ETH_ETHER_FOUND);
	/* As the driver calls them: a refused value falls back. */
	CHECK(rp1ethEtherSourceGet(true, rp1ethEtherParse("ff:ff:ff:ff:ff:ff",
	    mac), false, 0) == RP1ETH_ETHER_FOUND);
	CHECK(rp1ethEtherSourceGet(true, rp1ethEtherParse("02:00:00:00:00:01",
	    mac), false, 0) == RP1ETH_ETHER_TUNABLE);

	/* The mailbox is asked only when on and the tunable gave nothing. */
	CHECK(!rp1ethEtherAskMailbox(false, 0, false));
	CHECK(!rp1ethEtherAskMailbox(true, EINVAL, false));
	CHECK(!rp1ethEtherAskMailbox(true, 0, true));
	CHECK(rp1ethEtherAskMailbox(false, 0, true));
	CHECK(rp1ethEtherAskMailbox(true, EINVAL, true));
	CHECK(rp1ethEtherAskMailbox(true, EADDRNOTAVAIL, true));
}

static void
testEtherUsable(void)
{
	static const uint8_t zero[RP1ETH_ETHER_LEN];
	static const uint8_t mcast[RP1ETH_ETHER_LEN] = { 0x01, 0, 0, 0, 0, 1 };
	static const uint8_t bcast[RP1ETH_ETHER_LEN] = {
		0xff, 0xff, 0xff, 0xff, 0xff, 0xff
	};
	static const uint8_t last[RP1ETH_ETHER_LEN] = { 0, 0, 0, 0, 0, 1 };
	static const uint8_t first[RP1ETH_ETHER_LEN] = { 0x02, 0, 0, 0, 0, 0 };

	CHECK(!rp1ethEtherUsable(zero));
	CHECK(!rp1ethEtherUsable(mcast));
	CHECK(!rp1ethEtherUsable(bcast));
	CHECK(rp1ethEtherUsable(last));
	CHECK(rp1ethEtherUsable(first));
}

int
testEther(void)
{

	testEtherSource();
	testEtherUsable();
	testEtherValid();
	testEtherMalformed();
	testEtherRefusedAddress();
	testEtherToSpec();
	return (checkFailures);
}
