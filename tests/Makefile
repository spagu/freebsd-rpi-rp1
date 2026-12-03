# Host tests for the kernel-independent parts of the modules.
# Works with GNU make and BSD make; needs a C compiler and gcov.
#
#   test_rp1_logic      driver/rp1/rp1_logic.c (chip identity, clocks)
#   test_rp1gpio_logic  driver/rp1gpio/rp1gpio_logic.c (pins, registers)
#
# `make coverage` fails when a file is below 98% of its lines.

CC ?=		cc
DRIVER =	../driver
TESTFLAGS =	-std=c11 -Wall -Wextra -Werror -O0 -g --coverage \
		-I$(DRIVER)/include -I$(DRIVER)/rp1 -I$(DRIVER)/rp1gpio
TESTS =		test_rp1_logic test_rp1gpio_logic

all: test

test_rp1_logic: test_rp1_logic.c check.h $(DRIVER)/rp1/rp1_logic.c \
    $(DRIVER)/rp1/rp1_logic.h $(DRIVER)/rp1/rp1_reg.h $(DRIVER)/include/rp1_bus.h
	$(CC) $(TESTFLAGS) -o test_rp1_logic test_rp1_logic.c \
	    $(DRIVER)/rp1/rp1_logic.c

test_rp1gpio_logic: test_rp1gpio_logic.c check.h \
    $(DRIVER)/rp1gpio/rp1gpio_logic.c $(DRIVER)/rp1gpio/rp1gpio_logic.h \
    $(DRIVER)/rp1gpio/rp1gpio_reg.h $(DRIVER)/include/rp1_bus.h
	$(CC) $(TESTFLAGS) -o test_rp1gpio_logic test_rp1gpio_logic.c \
	    $(DRIVER)/rp1gpio/rp1gpio_logic.c

test: $(TESTS)
	./test_rp1_logic
	./test_rp1gpio_logic

coverage: test
	sh coverage.sh test_rp1_logic rp1_logic
	sh coverage.sh test_rp1gpio_logic rp1gpio_logic

clean:
	rm -f $(TESTS) *.gcda *.gcno *.gcov

.PHONY: all test coverage clean
