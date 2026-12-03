# rp1uart: the UARTs of the RP1 chip, attached to the stock uart(4) PL011
# class (BSD make, on FreeBSD with kernel sources in /usr/src or SYSDIR
# pointing at them).  Needs the rp1 bus module and a kernel with uart and
# pl011, which GENERIC arm64 has.

KMOD=	rp1uart
SRCS=	rp1uart.c rp1uart_logic.c
SRCS+=	bus_if.h device_if.h

CFLAGS+=	-I${.CURDIR}/../include

.include <bsd.kmod.mk>
