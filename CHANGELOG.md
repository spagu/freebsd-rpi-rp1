# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Added
- Repository created.
- `rp1` bus module: attaches below the ACPI container `\_SB_.RP1B`, takes the window base from `PBAR`, checks the chip identifier, publishes `dev.rp1.N.chipid` and `dev.rp1.N.base`, creates the `gpio` child with its nine register ranges. Reads RP1 registers only. Not yet run on a board.
- `rp1gpio` module: the 54 RP1 GPIO pins as a `gpio(4)` controller without interrupts; only bank 0 (GPIO 0-27, the 40-pin header) can be changed, banks 1 and 2 are read only while `rp1fan` drives GPIO 45. Not yet run on a board.
- `driver/include/rp1_bus.h`: the contract between `rp1` and the function modules, version 1.
- Host tests for `rp1_logic.c` and `rp1gpio_logic.c` (100% of lines), `make coverage` gate at 98% per file.
- `tools/buildcheck.sh` and `make buildcheck`: syntax check of the kernel files against FreeBSD 15.1 headers with clang or Docker.
- [docs/bus-design.md](docs/bus-design.md), [docs/interrupts.md](docs/interrupts.md), [docs/gpio.md](docs/gpio.md), [docs/clocks.md](docs/clocks.md), [docs/freebsd.md](docs/freebsd.md): phase 0 source research and the design of the bus.

### Changed
- [docs/hardware.md](docs/hardware.md) and [docs/plan.md](docs/plan.md): facts re-sourced to the RP1 datasheet, the UEFI firmware and the FreeBSD tree; the working assumptions carry the outcome of phase 0.
- [docs/background.md](docs/background.md): what FreeBSD 15.1 GENERIC attaches on a Raspberry Pi 5 and what it leaves without a driver, measured on a board.
- [docs/hardware.md](docs/hardware.md): what is known about the RP1 chip, each item marked measured, read in a source or unverified.
- [docs/plan.md](docs/plan.md): modules, their order, constraints, working assumptions.
