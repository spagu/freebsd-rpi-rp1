# rp1spi: SPI controllers of the RP1 chip (BSD make, on FreeBSD with kernel
# sources in /usr/src or SYSDIR pointing at them).  Needs the rp1 bus
# module and spibus.

KMOD=	rp1spi
SRCS=	rp1spi.c rp1spi_xfer.c rp1spi_logic.c
SRCS+=	device_if.h bus_if.h spibus_if.h opt_platform.h

CFLAGS+=	-I${.CURDIR}/../include

.include <bsd.kmod.mk>
