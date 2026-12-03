# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Tested
- Phase 1 on the Pi 5: `rp1` from `f1c68d1` loaded and unloaded 20 of 20 times with `rp1fan` running; chip identifier `0x20001927` every time, fan tachometer above 5600 RPM after every unload, no `rp1fan` read errors, register dump unchanged except the fan pin's input level. `tools/rp1peek` loads and unloads cleanly.

### Added
- Repository created.
- `rp1` bus module: attaches below the ACPI container `\_SB_.RP1B`, takes the window base from `PBAR`, checks the chip identifier, publishes `dev.rp1.N.chipid` and `dev.rp1.N.base`, creates the `gpio` child with its nine register ranges. Reads RP1 registers only. Not yet run on a board.
- `rp1gpio` module: the 54 RP1 GPIO pins as a `gpio(4)` controller without interrupts; bank 0 (GPIO 0-27, the 40-pin header) can be changed; banks 1 and 2 were read only while `rp1fan` drives GPIO 45 (superseded below). Not yet run on a board.
- `rp1gpio`: writes on banks 1 and 2 (GPIO28 to 53) through `gpio(4)` (`setflags`, `set`, `toggle`, capabilities); `setflags` with IN or OUT selects FUNCSEL 5. GPIO45, the fan pin, is refused with `EPERM`, reports no capabilities and is never written or restored. Pin function and edge counting stay on bank 0; `rp1gpioPinFunc` returns `EPERM` for GPIO28 and above and `EINVAL` for a missing pin. Host tests only; not run on a board.
- `rp1gpio`: optional `led(4)` device `/dev/led/gpio<N>` on the pin named by the loader tunable `hw.rp1gpio.led.pin` (default -1, none); the pin is set low as an output at attach and restored at detach. GPIO45 and pins above 53 are refused with a message and the module still loads. `gpioled(4)` is not used: on arm64 GENERIC it attaches only to a device tree node. Active high and GPIO44 as the power LED are unverified. Host tests only; not run on a board.
- `driver/include/rp1_bus.h`: the contract between `rp1` and the function modules, version 1.
- Host tests for `rp1_logic.c` and `rp1gpio_logic.c` (100% of lines), `make coverage` gate at 98% per file.
- `tools/buildcheck.sh` and `make buildcheck`: syntax check of the kernel files against FreeBSD 15.1 headers with clang or Docker.
- [docs/bus-design.md](docs/bus-design.md), [docs/interrupts.md](docs/interrupts.md), [docs/gpio.md](docs/gpio.md), [docs/clocks.md](docs/clocks.md), [docs/freebsd.md](docs/freebsd.md): phase 0 source research and the design of the bus.
- `rp1` clocks (phase 2): the clock block is read and decoded; `rp1ClockRate`, `rp1ClockEnable`, `rp1ClockDisable` and `rp1ClockStart` for the function modules; enable and disable are counted; `hw.rp1.clock.*` tunables for values the board has not confirmed. No clock register is written at attach. Not run on a board.
- `rp1` interrupts, route A (phase 4): one filter on the shared `PINT` line, with per-vector events and `bus_setup_intr` implemented by `rp1` for its children. Not run on a board.
- `rp1` children table for Ethernet, PWM, I2C, SPI and UARTs, `ofw_bus` methods for `rp1eth`, `rp1ChildSoftc` usable while `rp1` is still attaching; `hw.rp1.pwm1=1` creates the PWM1 child.
- `rp1gpio` edge counting (phase 4): `dev.gpio.N.pin.J.edge` and `.edges` on bank 0.
- `rp1gpio` pin function: `dev.gpio.N.pin.J.func` and `.funcname` (FUNCSEL) and `rp1gpioPinFunc()` for other modules.
- `rp1pwm` (phase 6): PWM0, and PWM1 only with `hw.rp1.pwm1=1`, as `pwmbus(4)` with `pwmc(4)`; the fan channel is left alone on detach.
- `rp1eth` (phase 5): the stock `cgem(4)` attached through a class that inherits from it and a one-node OF tree lent around attach; refuses to load on kernels with INVARIANTS.
- `rp1uart` (phase 7): `uart(4)` PL011 class on the UART children.
- `rp1iic` (phase 7): the unmodified `ig4_iic.c` compiled in; cannot coexist with `ig4.ko`; needs the `dev/ichiic` sources on the build host; `hw.rp1iic.speed`.
- `rp1spi` (phase 7): DW_apb_ssi controllers as `spibus(4)` with `spigen(4)`; the register map is **[U]** because the datasheet does not print it.
- Manual pages `rp1gpio(4)`, `rp1pwm(4)`, `rp1eth(4)`, `rp1uart(4)`, `rp1iic(4)`, `rp1spi(4)`.
- Top `Makefile`: `install` (`KMODDIR`, `MANDIR`), `load`, `unload` (`MODS`), `status`.
- Host tests for the new logic files: 11 files at 100% of lines.
- [docs/ethernet.md](docs/ethernet.md), [docs/pwm.md](docs/pwm.md), [docs/uart.md](docs/uart.md), [docs/i2c.md](docs/i2c.md), [docs/spi.md](docs/spi.md).
- `rp1eth`: a clear message when no PHY answers on MDIO.
- `tools/rp1peek`: a read-only module that prints the RP1 registers the firmware leaves set (`sysctl debug.rp1peek.dump`), with host tests for its range table and output.
- Phase 0a on the board: `PBAR`, `PINT`, the shared interrupt line, the vector registers, the clock generators, the three PLLs, the resets block and the pins of all three banks as the firmware leaves them, written into [docs/hardware.md](docs/hardware.md), [docs/clocks.md](docs/clocks.md), [docs/gpio.md](docs/gpio.md) and [docs/interrupts.md](docs/interrupts.md).

### Changed
- [docs/hardware.md](docs/hardware.md) and [docs/plan.md](docs/plan.md): facts re-sourced to the RP1 datasheet, the UEFI firmware and the FreeBSD tree; the working assumptions carry the outcome of phase 0.
- [docs/background.md](docs/background.md): what FreeBSD 15.1 GENERIC attaches on a Raspberry Pi 5 and what it leaves without a driver, measured on a board.
- [docs/hardware.md](docs/hardware.md): what is known about the RP1 chip, each item marked measured, read in a source or unverified.
- [docs/plan.md](docs/plan.md): modules, their order, constraints, working assumptions.
- `driver/include/rp1_bus.h`: contract version 3 (2 added children, interrupts and clocks; 3 adds `rp1ClockStart` and `rp1OfwSetDevinfo`).
- `make buildcheck` also generates `pci_if`, `smbus_if`, `ofw_bus_if` and `miibus_if`; it checks 34 kernel files.
- [docs/plan.md](docs/plan.md): state, outcomes of the working assumptions (`cgem`: option 1 by class inheritance, option 2 as a FreeBSD patch; `rp1eth` depends on `rp1` only; interrupts route A), phases 2 to 7 written and waiting for the board.
- `rp1uart` description corrected.
- README rewritten: module table, build, test and status.

### Fixed
- `rp1gpio`: did not build on the board, `ofw_bus_if.h` was missing from SRCS. `make buildcheck` generates every interface header for all modules and missed it. All eight modules (`rp1`, `rp1gpio`, `rp1pwm`, `rp1eth`, `rp1uart`, `rp1iic`, `rp1spi`, `rp1peek`) now build on the Pi 5 under 15.1 with `-Werror` and no warnings [M].
- `rp1gpio`: a pin changed with `gpioctl -c` kept its new function, direction and pulls after unload; detach now restores OE, CTRL, pad and pulls, and the firmware's IRQMASK bits, which the edge teardown used to clear.
- `rp1`: a child that borrowed the OF devinfo and was deleted without returning it blocked every later borrower with `EBUSY`; the interrupt-enable mask is published with release semantics, so a filter on another CPU never sees a vector before its event.
- `rp1pwm`: without a known rate PWM1 assumed 50 MHz instead of the 6144000 Hz it is started at; rates above `UINT32_MAX` are refused; a failed `pwmbus` child fails the attach.
- `rp1uart`: `rclk` above 536870911 Hz falls back to 48 MHz, since PL011 computes `rclk * 4` in an int.
- `rp1iic`: no interrupt (`rp1` without `PINT`) no longer fails the attach; transfers poll.
- `rp1spi`: a block that reads all ones is refused at attach.
- `rp1ClockStart` would have refused PWM1 with `EBUSY` while `rp1fan` runs it: the chip sets CTRL bit 28 on a running generator, which the match now leaves out.
- `rp1gpio`: the restore at detach works per bank; the pin mask used to be applied to every bank's registers. Banks 1 and 2 could not be written yet, so nothing changed on a pin. Pins are restored in an order that never drives a level the firmware had not set (OE clear then OUT for a saved OE of 0, OUT then OE set for 1; pad, then CTRL; CTRL before RIO when the saved CTRL has OEOVER or OUTOVER). Host tests only.
- Interrupt teardown: a barrier so no filter runs while a vector is removed.
- `rp1spi`: a transfer in a no-sleep context returns `EBUSY` instead of sleeping.
- `rp1spi`: frame count overflow.
- `rp1gpio`: `rp1gpioPinFunc` and `rp1gpioPinGetFunc` from another module could take the softc mutex after `devctl detach rp1gpio` had destroyed it, since they checked only `device_is_attached`. The exported calls now find the controller on a list of attached `rp1gpio` softcs and hold a module-wide `sx(9)` lock shared for the whole call; detach takes it exclusive to take the softc off the list, which waits for calls in flight. `rp1gpioDevice()` reads the same list instead of walking devclass `gpio`. Checked with `make buildcheck` only; not run on a board.
