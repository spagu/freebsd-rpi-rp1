# Host tests for the kernel-independent parts of the modules.
# Works with GNU make and BSD make; needs a C compiler and gcov.
#
#   test_rp1_logic        driver/rp1/rp1_logic.c (chip identity, ranges)
#   test_rp1_clk_logic    driver/rp1/rp1_clk_logic.c (clock rates, use)
#   test_rp1_intr_logic   driver/rp1/rp1_intr_logic.c (vectors)
#   test_rp1_child_logic  driver/rp1/rp1_child_logic.c (children table)
#   test_rp1gpio_logic    driver/rp1gpio/rp1gpio_logic.c (pins, registers,
#                         edges; test_rp1gpio_edge.c is linked in)
#
# `make coverage` fails when a file is below 98% of its lines.

CC ?=		cc
DRIVER =	../driver
TESTFLAGS =	-std=c11 -Wall -Wextra -Werror -O0 -g --coverage \
		-I$(DRIVER)/include -I$(DRIVER)/rp1 -I$(DRIVER)/rp1gpio
TESTS =		test_rp1_logic test_rp1_clk_logic test_rp1_intr_logic \
		test_rp1_child_logic test_rp1gpio_logic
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
    $(DRIVER)/rp1gpio/rp1gpio_reg.h $(DRIVER)/include/rp1_bus.h
	$(CC) $(TESTFLAGS) -o test_rp1gpio_logic test_rp1gpio_logic.c \
	    test_rp1gpio_edge.c $(DRIVER)/rp1gpio/rp1gpio_logic.c

test: $(TESTS)
	./test_rp1_logic
	./test_rp1_clk_logic
	./test_rp1_intr_logic
	./test_rp1_child_logic
	./test_rp1gpio_logic

coverage: test
	sh coverage.sh test_rp1_logic rp1_logic
	sh coverage.sh test_rp1_clk_logic rp1_clk_logic
	sh coverage.sh test_rp1_intr_logic rp1_intr_logic
	sh coverage.sh test_rp1_child_logic rp1_child_logic
	sh coverage.sh test_rp1gpio_logic rp1gpio_logic

clean:
	rm -f $(TESTS) *.gcda *.gcno *.gcov

.PHONY: all test coverage clean
