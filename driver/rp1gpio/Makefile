# rp1gpio: GPIO of the RP1 chip (BSD make, on FreeBSD with kernel sources
# in /usr/src or SYSDIR pointing at them).  Needs the rp1 bus module.

KMOD=	rp1gpio
SRCS=	rp1gpio.c rp1gpio_func.c rp1gpio_intr.c rp1gpio_led.c \
	rp1gpio_logic.c rp1gpio_pin.c rp1gpio_state.c \
	rp1gpio_state_logic.c
SRCS+=	device_if.h bus_if.h gpio_if.h gpiobus_if.h ofw_bus_if.h opt_platform.h

CFLAGS+=	-I${.CURDIR}/../include

.include <bsd.kmod.mk>
