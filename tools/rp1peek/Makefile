# rp1peek: read-only RP1 register dump (BSD make, on FreeBSD with kernel
# sources in /usr/src or SYSDIR).  Not part of `make modules`: it is a
# board tool, loaded by hand and unloaded after one read.

KMOD=	rp1peek
SRCS=	rp1peek.c rp1peek_logic.c opt_acpi.h

CFLAGS+= -I${.CURDIR}/../../driver/rp1

.include <bsd.kmod.mk>
