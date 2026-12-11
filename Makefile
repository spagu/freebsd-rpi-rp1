# Top-level targets.  `test`, `coverage` and `buildcheck` run anywhere
# with a C compiler (buildcheck: clang or Docker, and a FreeBSD tree in
# FBSD_SRC); `modules`, `install`, `load`, `unload` and `status` need
# FreeBSD.  MODS picks the function modules to load (default: all);
# rp1 is always loaded first and unloaded last.

MODS ?=		rp1gpio rp1pwm rp1eth rp1uart rp1iic rp1spi
KMODDIR ?=	/boot/modules
MANDIR ?=	/usr/local/share/man/man4

help:
	@echo "make test        host tests for the kernel-independent code"
	@echo "make coverage    host tests; fails below 98% of lines in a file"
	@echo "make buildcheck  syntax check of the kernel files, no FreeBSD needed"
	@echo "make modules     build every module under driver/ (FreeBSD)"
	@echo "make -C tools/rp1peek  read-only register dump module (FreeBSD)"
	@echo "make -C tools/spilb    SPI loop-back tool for spigen(4) (FreeBSD)"
	@echo "make install     modules to KMODDIR, man pages to MANDIR (root)"
	@echo "make load        load rp1, then MODS; show the log (root)"
	@echo "make unload      unload MODS in reverse, then rp1; the fan runs on"
	@echo "make cycle       20 load/unload cycles, machine left as found (root); CYCLEFLAGS=-x without RP1"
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

install: modules
	for m in rp1 $(MODS); do \
		install -m 0555 driver/$$m/$$m.ko $(KMODDIR)/ || exit 1; \
	done
	kldxref $(KMODDIR)
	mkdir -p $(MANDIR)
	install -m 0444 man/*.4 $(MANDIR)/

load: modules
	kldload ./driver/rp1/rp1.ko
	for m in $(MODS); do kldload ./driver/$$m/$$m.ko || exit 1; done
	dmesg | tail -20

unload:
	-for m in $$(echo $(MODS) | tr ' ' '\n' | tail -r); do \
		kldunload $$m; \
	done
	kldunload rp1

status:
	sysctl dev.rp1
	devinfo -v | grep -E 'rp1|gpio|pwm|cgem|uart|iic|spi'

cycle:
	sh tools/loadcycle.sh $(CYCLEFLAGS) driver

clean:
	cd tests && $(MAKE) clean
	-cd driver && $(MAKE) clean
	-cd tools/rp1peek && $(MAKE) clean
	-cd tools/spilb && $(MAKE) clean

.PHONY: help test coverage buildcheck modules install load unload status cycle clean
