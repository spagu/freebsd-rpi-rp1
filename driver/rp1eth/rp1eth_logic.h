/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The parts of rp1eth that need no kernel: the device tree blob that
 * carries the one node cgem(4) probes, the PHY connection types allowed,
 * which eth_cfg bits to change and how to change them back, and whether
 * the global Open Firmware state may be borrowed.  Built into the module
 * and into the host tests (tests/test_rp1eth_logic.c).
 */

#ifndef _RP1ETH_LOGIC_H_
#define	_RP1ETH_LOGIC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

/*
 * The node cgem(4) is shown.  cgem has no generic Cadence entry in its
 * table (sys/dev/cadence/if_cgem.c:105-113); this one selects
 * HWQUIRK_NEEDNULLQS only, which parks any extra priority queue the
 * design reports in DESIGN_CFG6 and does nothing when there is none
 * (if_cgem.c:383-388).  The RP1 MAC's queue count is [U].
 */
#define	RP1ETH_NODE_NAME	"ethernet"
#define	RP1ETH_NODE_PATH	"/ethernet"
#define	RP1ETH_COMPAT		"cdns,zynqmp-gem"
#define	RP1ETH_PHY_MODE		"rgmii-id"	/* default of hw.rp1eth.phy_mode */

/* Room for the blob with the longest phy-mode allowed. */
#define	RP1ETH_FDT_MAX		256

/*
 * Write a flattened device tree, version 17, into buf: an unnamed root
 * with one node `name` holding the properties "compatible" and
 * "phy-mode".  *lenp is the blob's size.  0, EINVAL for a missing or
 * empty string, ENOMEM when size is too small.
 */
int	rp1ethFdtBuild(void *buf, size_t size, const char *name,
	    const char *compat, const char *phyMode, size_t *lenp);

/* The RGMII connection types of sys/dev/mii/mii_fdt.c; others refused. */
bool	rp1ethPhyModeValid(const char *phyMode);

/* eth_cfg registers as read before any change. */
struct rp1ethCfgRegs {
	uint32_t	control;
	uint32_t	clkgen;
	uint32_t	inte;
};

/*
 * Bits to set and bits to clear in one register, written through the SET
 * and CLR aliases.  A bit is in `set` only if it was clear and in `clr`
 * only if it was set, so swapping the two undoes the change exactly.
 */
struct rp1ethCfgChange {
	uint32_t	set;
	uint32_t	clr;
};

struct rp1ethCfgPlan {
	struct rp1ethCfgChange control;
	struct rp1ethCfgChange clkgen;
	struct rp1ethCfgChange inte;
};

/* hw.rp1eth.txclkdelay: keep CLKGEN.TXCLKDELEN, clear it, or set it. */
#define	RP1ETH_TXDELAY_KEEP	(-1)
#define	RP1ETH_TXDELAY_OFF	0
#define	RP1ETH_TXDELAY_ON	1

/*
 * What attach changes in eth_cfg so that the MAC can run: memories on
 * (CONTROL.MEM_PD 0), the RGMII transmit clock running (CLKGEN.KILL 0,
 * ENABLE 1), the MAC's interrupt passed on (INTE.ETHERNET 1), and
 * TXCLKDELEN as txDelay asks.  Everything else is left as found.
 * 0, or EINVAL for a txDelay that is none of RP1ETH_TXDELAY_*.
 */
int	rp1ethCfgPlanMake(const struct rp1ethCfgRegs *now, int txDelay,
	    struct rp1ethCfgPlan *plan);

/* The plan that puts back what `plan` changed. */
void	rp1ethCfgPlanUndo(const struct rp1ethCfgPlan *plan,
	    struct rp1ethCfgPlan *undo);

/* True when the plan changes nothing. */
bool	rp1ethCfgPlanEmpty(const struct rp1ethCfgPlan *plan);

/*
 * How attach may borrow the Open Firmware layer (docs/ethernet.md):
 * FRESH: no tree in use; install ours, uninstall it after cgem attached.
 * SWAP: the loader's tree is in use; put ours in, the loader's back.
 * NODTB: a tree is in use that cannot be found again; refuse.
 * KASSERT: the kernel has KASSERT support, and OF_init() asserts it runs
 * only before the kobj lock exists (sys/kern/subr_kobj.c:166,320); refuse.
 */
enum rp1ethOfRoute {
	RP1ETH_OF_FRESH,
	RP1ETH_OF_SWAP,
	RP1ETH_OF_NODTB,
	RP1ETH_OF_KASSERT
};

enum rp1ethOfRoute rp1ethOfRouteGet(bool ofInUse, bool loaderDtb,
	    bool kassert);

/*
 * The MAC address.  Nothing before the OS writes SPEC_ADDR on the Pi 5
 * and no firmware table on this board carries the board's address
 * (docs/ethernet.md).  rp1eth adds two sources: the loader tunable
 * hw.rp1eth.ether and, when hw.rp1eth.mailbox is 1, the firmware mailbox
 * (rp1eth_mbox.h).  Without either cgem(4) keeps what SPEC_ADDR holds
 * or picks a random address (sys/dev/cadence/if_cgem.c:244-290).
 */
#define	RP1ETH_ETHER_LEN	6
#define	RP1ETH_ETHER_STRLEN	17		/* "xx:xx:xx:xx:xx:xx" */

/*
 * Parse hw.rp1eth.ether: exactly six groups of two hexadecimal digits,
 * either case, separated by ':' and nothing else.  0 and the address in
 * mac; EINVAL for any other form; EADDRNOTAVAIL for the all-zero
 * address (cgem would take it as "no address") or a multicast one
 * (bit 0 of the first octet set), which no station may use.
 */
int	rp1ethEtherParse(const char *s, uint8_t mac[RP1ETH_ETHER_LEN]);

/* False for the all-zero and for multicast addresses. */
bool	rp1ethEtherUsable(const uint8_t mac[RP1ETH_ETHER_LEN]);

/*
 * Where the address comes from, first match wins.  TUNABLE:
 * hw.rp1eth.ether is set and parsed (tunableError 0).  MAILBOX: the
 * mailbox was asked (mboxAsked) and answered with a usable address
 * (mboxError 0).  rp1eth writes either to SPEC_ADDR before cgem's attach.
 * FOUND: anything else (unset, refused or failed, each with a message);
 * SPEC_ADDR is left alone, so cgem uses what an earlier attach left
 * there, or a random address, as without rp1eth's help.
 */
enum rp1ethEtherSource {
	RP1ETH_ETHER_TUNABLE,
	RP1ETH_ETHER_MAILBOX,
	RP1ETH_ETHER_FOUND
};

enum rp1ethEtherSource rp1ethEtherSourceGet(bool tunableSet, int tunableError,
	    bool mboxAsked, int mboxError);

/*
 * Whether to ask the mailbox: only when it is enabled (hw.rp1eth.mailbox)
 * and the tunable gave no address, so a valid tunable never touches it.
 */
bool	rp1ethEtherAskMailbox(bool tunableSet, int tunableError, bool mboxOn);

/*
 * The SPEC_ADDR register pair of the GEM for `mac`, in the byte order
 * cgem(4) reads and writes them (if_cgem.c:251-258, 281-283): octets 0-3
 * in bottom, 0 the lowest byte; octets 4-5 in the low half of top.
 */
void	rp1ethEtherToSpec(const uint8_t mac[RP1ETH_ETHER_LEN],
	    uint32_t *bottom, uint32_t *top);

#endif /* _RP1ETH_LOGIC_H_ */
