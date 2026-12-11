# rp1eth: RP1's Ethernet MAC through the kernel's cgem(4) (BSD make, on
# FreeBSD with kernel sources in /usr/src or SYSDIR pointing at them).
# Needs the rp1 bus module and a kernel with cgem and FDT (GENERIC).

KMOD=	rp1eth
SRCS=	rp1eth.c rp1eth_cfg.c rp1eth_fdt.c rp1eth_logic.c rp1eth_mac.c \
	rp1eth_mbox.c rp1eth_mbox_logic.c rp1eth_of.c
SRCS+=	bus_if.h device_if.h ofw_bus_if.h

CFLAGS+=	-I${.CURDIR}/../include

.include <bsd.kmod.mk>
