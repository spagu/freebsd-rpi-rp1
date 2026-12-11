# Host tests for the kernel-independent parts of the modules.
# Works with GNU make and BSD make; needs a C compiler and gcov.
#
#   test_rp1_logic        driver/rp1/rp1_logic.c (chip identity, ranges)
#   test_rp1_clk_logic    driver/rp1/rp1_clk_logic.c (clock rates, use)
#   test_rp1_intr_logic   driver/rp1/rp1_intr_logic.c (vectors)
#   test_rp1_child_logic  driver/rp1/rp1_child_logic.c (children table)
#   test_rp1gpio_logic    driver/rp1gpio/rp1gpio_logic.c (pins, registers,
#                         edges, functions; test_rp1gpio_edge.c is linked in)
#   test_rp1gpio_state_logic  driver/rp1gpio/rp1gpio_state_logic.c (restore
#                         plan, LED slots; rp1gpio_logic.c is linked in)
#   test_rp1spi_logic     driver/rp1spi/rp1spi_logic.c (dividers, CTRLR0, FIFO)
#   test_rp1uart_logic    driver/rp1uart/rp1uart_logic.c (instances, rclk)
#   test_rp1pwm_logic     driver/rp1pwm/rp1pwm_logic.c (ns/ticks, register words)
#   test_rp1eth_logic     driver/rp1eth/rp1eth_logic.c, rp1eth_fdt.c (eth_cfg,
#                         OF route, device tree blob; hw.rp1eth.ether in
#                         test_rp1eth_mac.c; rp1eth_mbox_logic.c in
#                         test_rp1eth_mbox.c)
#   test_rp1iic_logic     driver/rp1iic/rp1iic_logic.c (speed, SCL counts)
#   test_rp1peek_logic    tools/rp1peek/rp1peek_logic.c (ranges, dump lines)
#   test_spilb_logic      tools/spilb/spilb_logic.c (arguments, pattern, report)
#
# `make coverage` fails when a file is below 98% of its lines.

CC ?=		cc
DRIVER =	../driver
PEEK =		../tools/rp1peek
SPILB =		../tools/spilb
TESTFLAGS =	-std=c11 -Wall -Wextra -Werror -O0 -g --coverage \
		-I$(DRIVER)/include -I$(DRIVER)/rp1 -I$(DRIVER)/rp1gpio \
		-I$(DRIVER)/rp1spi -I$(DRIVER)/rp1uart -I$(DRIVER)/rp1iic \
		-I$(DRIVER)/rp1pwm -I$(DRIVER)/rp1eth -I$(PEEK) -I$(SPILB)
# Measured logic files; test_<name> is the program for each.
LOGIC =		rp1_logic rp1_clk_logic rp1_intr_logic rp1_child_logic \
		rp1gpio_logic rp1gpio_state_logic rp1spi_logic rp1uart_logic rp1iic_logic rp1pwm_logic \
		rp1eth_logic rp1peek_logic spilb_logic
TESTS =		test_rp1_logic test_rp1_clk_logic test_rp1_intr_logic \
		test_rp1_child_logic test_rp1gpio_logic \
		test_rp1gpio_state_logic test_rp1spi_logic \
		test_rp1uart_logic test_rp1iic_logic test_rp1pwm_logic \
		test_rp1eth_logic test_rp1peek_logic test_spilb_logic
RP1H =		check.h $(DRIVER)/rp1/rp1_reg.h $(DRIVER)/include/rp1_bus.h

all: test

test_rp1_logic: test_rp1_logic.c $(RP1H) $(DRIVER)/rp1/rp1_logic.c \
    $(DRIVER)/rp1/rp1_logic.h
	$(CC) $(TESTFLAGS) -o test_rp1_logic test_rp1_logic.c \
	    $(DRIVER)/rp1/rp1_logic.c

test_rp1_clk_logic: test_rp1_clk_logic.c $(RP1H) \
    $(DRIVER)/rp1/rp1_clk_logic.c $(DRIVER)/rp1/rp1_clk_logic.h
	$(CC) $(TESTFLAGS) -o test_rp1_clk_logic test_rp1_clk_logic.c \
	    $(DRIVER)/rp1/rp1_clk_logic.c

test_rp1_intr_logic: test_rp1_intr_logic.c $(RP1H) \
    $(DRIVER)/rp1/rp1_intr_logic.c $(DRIVER)/rp1/rp1_intr_logic.h
	$(CC) $(TESTFLAGS) -o test_rp1_intr_logic test_rp1_intr_logic.c \
	    $(DRIVER)/rp1/rp1_intr_logic.c

# The table is checked against the range and vector rules of the other
# two files; only rp1_child_logic.c is measured.
test_rp1_child_logic: test_rp1_child_logic.c $(RP1H) \
    $(DRIVER)/rp1/rp1_child_logic.c $(DRIVER)/rp1/rp1_child_logic.h \
    $(DRIVER)/rp1/rp1_logic.c $(DRIVER)/rp1/rp1_intr_logic.c
	$(CC) $(TESTFLAGS) -o test_rp1_child_logic test_rp1_child_logic.c \
	    $(DRIVER)/rp1/rp1_child_logic.c $(DRIVER)/rp1/rp1_logic.c \
	    $(DRIVER)/rp1/rp1_intr_logic.c

test_rp1gpio_logic: test_rp1gpio_logic.c test_rp1gpio_edge.c check.h \
    $(DRIVER)/rp1gpio/rp1gpio_logic.c $(DRIVER)/rp1gpio/rp1gpio_logic.h \
    $(DRIVER)/rp1gpio/rp1gpio_reg.h $(DRIVER)/rp1gpio/rp1gpio_funcs.h \
    $(DRIVER)/include/rp1_bus.h
	$(CC) $(TESTFLAGS) -o test_rp1gpio_logic test_rp1gpio_logic.c \
	    test_rp1gpio_edge.c $(DRIVER)/rp1gpio/rp1gpio_logic.c

# The plan uses the register helpers of rp1gpio_logic.c; only
# rp1gpio_state_logic.c is measured here.
test_rp1gpio_state_logic: test_rp1gpio_state_logic.c check.h \
    $(DRIVER)/rp1gpio/rp1gpio_state_logic.c \
    $(DRIVER)/rp1gpio/rp1gpio_state_logic.h \
    $(DRIVER)/rp1gpio/rp1gpio_logic.c $(DRIVER)/rp1gpio/rp1gpio_logic.h \
    $(DRIVER)/rp1gpio/rp1gpio_reg.h $(DRIVER)/rp1gpio/rp1gpio_funcs.h \
    $(DRIVER)/include/rp1_bus.h
	$(CC) $(TESTFLAGS) -o test_rp1gpio_state_logic \
	    test_rp1gpio_state_logic.c \
	    $(DRIVER)/rp1gpio/rp1gpio_state_logic.c \
	    $(DRIVER)/rp1gpio/rp1gpio_logic.c

test_rp1spi_logic: test_rp1spi_logic.c check.h \
    $(DRIVER)/rp1spi/rp1spi_logic.c $(DRIVER)/rp1spi/rp1spi_logic.h \
    $(DRIVER)/rp1spi/rp1spi_reg.h $(DRIVER)/include/rp1_bus.h
	$(CC) $(TESTFLAGS) -o test_rp1spi_logic test_rp1spi_logic.c \
	    $(DRIVER)/rp1spi/rp1spi_logic.c

test_rp1uart_logic: test_rp1uart_logic.c check.h \
    $(DRIVER)/rp1uart/rp1uart_logic.c $(DRIVER)/rp1uart/rp1uart_logic.h \
    $(DRIVER)/include/rp1_bus.h
	$(CC) $(TESTFLAGS) -o test_rp1uart_logic test_rp1uart_logic.c \
	    $(DRIVER)/rp1uart/rp1uart_logic.c

test_rp1iic_logic: test_rp1iic_logic.c check.h \
    $(DRIVER)/rp1iic/rp1iic_logic.c $(DRIVER)/rp1iic/rp1iic_logic.h \
    $(DRIVER)/include/rp1_bus.h
	$(CC) $(TESTFLAGS) -o test_rp1iic_logic test_rp1iic_logic.c \
	    $(DRIVER)/rp1iic/rp1iic_logic.c

test_rp1pwm_logic: test_rp1pwm_logic.c check.h \
    $(DRIVER)/rp1pwm/rp1pwm_logic.c $(DRIVER)/rp1pwm/rp1pwm_logic.h \
    $(DRIVER)/rp1pwm/rp1pwm_reg.h $(DRIVER)/include/rp1pwm.h
	$(CC) $(TESTFLAGS) -o test_rp1pwm_logic test_rp1pwm_logic.c \
	    $(DRIVER)/rp1pwm/rp1pwm_logic.c

test_rp1eth_logic: test_rp1eth_logic.c test_rp1eth_mac.c test_rp1eth_mbox.c \
    check.h $(DRIVER)/rp1eth/rp1eth_logic.c $(DRIVER)/rp1eth/rp1eth_fdt.c \
    $(DRIVER)/rp1eth/rp1eth_mbox_logic.c $(DRIVER)/rp1eth/rp1eth_mbox.h \
    $(DRIVER)/rp1eth/rp1eth_logic.h $(DRIVER)/rp1eth/rp1eth_reg.h
	$(CC) $(TESTFLAGS) -o test_rp1eth_logic test_rp1eth_logic.c \
	    test_rp1eth_mac.c test_rp1eth_mbox.c \
	    $(DRIVER)/rp1eth/rp1eth_logic.c $(DRIVER)/rp1eth/rp1eth_fdt.c \
	    $(DRIVER)/rp1eth/rp1eth_mbox_logic.c

test_rp1peek_logic: test_rp1peek_logic.c $(RP1H) $(PEEK)/rp1peek_logic.c \
    $(PEEK)/rp1peek_logic.h
	$(CC) $(TESTFLAGS) -o test_rp1peek_logic test_rp1peek_logic.c \
	    $(PEEK)/rp1peek_logic.c

test_spilb_logic: test_spilb_logic.c check.h $(SPILB)/spilb_logic.c \
    $(SPILB)/spilb_logic.h
	$(CC) $(TESTFLAGS) -o test_spilb_logic test_spilb_logic.c \
	    $(SPILB)/spilb_logic.c

test: $(TESTS)
	for l in $(LOGIC); do ./test_$$l || exit 1; done
	sh test_buildcheck.sh
	sh test_loadcycle.sh
	sh test_ledcheck.sh
	sh test_spisweep.sh
	sh test_iiccheck.sh
	sh test_ethcheck.sh

coverage: test
	for l in $(LOGIC); do sh coverage.sh test_$$l $$l || exit 1; done
	sh coverage.sh test_rp1eth_logic rp1eth_fdt
	sh coverage.sh test_rp1eth_logic rp1eth_mbox_logic

clean:
	rm -f $(TESTS) *.gcda *.gcno *.gcov

.PHONY: all test coverage clean
