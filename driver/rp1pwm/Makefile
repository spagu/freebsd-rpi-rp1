# rp1pwm: the PWM blocks of the RP1 chip (BSD make, on FreeBSD with
# kernel sources in /usr/src or SYSDIR pointing at them).  Needs the rp1
# bus module; pwmbus and pwmc are in GENERIC (device pwm).

KMOD=	rp1pwm
SRCS=	rp1pwm.c rp1pwm_chan.c rp1pwm_clk.c rp1pwm_logic.c
SRCS+=	device_if.h bus_if.h pwmbus_if.h

CFLAGS+=	-I${.CURDIR}/../include

.include <bsd.kmod.mk>
