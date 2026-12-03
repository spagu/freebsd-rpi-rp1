# The rp1 bus module (BSD make, on FreeBSD with kernel sources in /usr/src
# or SYSDIR pointing at them).

KMOD=	rp1
SRCS=	rp1.c rp1_child.c rp1_child_logic.c rp1_clk.c rp1_clk_logic.c
SRCS+=	rp1_intr.c rp1_intr_child.c rp1_intr_logic.c rp1_logic.c
SRCS+=	rp1_ofw.c rp1_res.c rp1_sysctl.c
SRCS+=	acpi_if.h bus_if.h device_if.h ofw_bus_if.h opt_acpi.h

CFLAGS+= -I${.CURDIR}/../include

# acpi_map_intr() is declared only with INTRNG, which every arm64 kernel
# has (sys/arm64/conf/DEFAULTS); a module built outside a kernel build
# gets an empty opt_global.h, so say it here.
CFLAGS+= -DINTRNG

.include <bsd.kmod.mk>
