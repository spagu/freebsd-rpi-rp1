# rp1iic: the I2C controllers of the RP1 chip, on the stock ig4iic core
# (BSD make, on FreeBSD with kernel sources in /usr/src or SYSDIR
# pointing at them).  Needs the rp1 bus module.
#
# rp1iic_core.c includes the unmodified sys/dev/ichiic/ig4_iic.c, so the
# kernel source needs dev/ichiic and dev/iicbus; docs/i2c.md says how the
# board gets them.  Do not load ig4.ko together with rp1iic.ko: both hold
# the core and both register the module name ig4iic.

KMOD=	rp1iic
SRCS=	rp1iic.c rp1iic_core.c rp1iic_logic.c
SRCS+=	acpi_if.h bus_if.h device_if.h iicbus_if.h pci_if.h smbus_if.h
SRCS+=	opt_acpi.h

CFLAGS+=	-I${.CURDIR}/../include

.include <bsd.kmod.mk>
