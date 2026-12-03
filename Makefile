# Top-level targets.  `test`, `coverage` and `buildcheck` run anywhere
# with a C compiler (buildcheck: clang or Docker, and a FreeBSD tree in
# FBSD_SRC); `modules`, `load`, `unload` and `status` need FreeBSD.

help:
	@echo "make test        host tests for the kernel-independent code"
	@echo "make coverage    host tests; fails below 98% of lines in a file"
	@echo "make buildcheck  syntax check of the kernel files, no FreeBSD needed"
	@echo "make modules     build rp1.ko and rp1gpio.ko under driver/ (FreeBSD)"
	@echo "make load        load rp1, then rp1gpio; show the log (FreeBSD, root)"
	@echo "make unload      unload rp1gpio, then rp1; the fan runs on (FreeBSD, root)"
	@echo "make status      dev.rp1 sysctls and the RP1 devices (FreeBSD)"
	@echo "make clean       remove build output"

test:
	cd tests && $(MAKE) test

coverage:
	cd tests && $(MAKE) coverage

buildcheck:
	sh tools/buildcheck.sh

modules:
	cd driver && $(MAKE)

load: modules
	kldload ./driver/rp1/rp1.ko
	kldload ./driver/rp1gpio/rp1gpio.ko
	dmesg | grep -E '^(rp1|gpio)[0-9]' | tail -10

unload:
	-kldunload rp1gpio
	kldunload rp1

status:
	sysctl dev.rp1
	devinfo -v | grep -E 'rp1|gpio'

clean:
	cd tests && $(MAKE) clean
	-cd driver && $(MAKE) clean

.PHONY: help test coverage buildcheck modules load unload status clean
