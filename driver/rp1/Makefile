# The rp1 bus module (BSD make, on FreeBSD with kernel sources in /usr/src
# or SYSDIR pointing at them).

KMOD=	rp1
SRCS=	rp1.c rp1_child.c rp1_logic.c rp1_sysctl.c
SRCS+=	acpi_if.h bus_if.h device_if.h opt_acpi.h

CFLAGS+= -I${.CURDIR}/../include

.include <bsd.kmod.mk>
