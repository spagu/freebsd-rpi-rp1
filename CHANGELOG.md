# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Tested
- `rp1gpio` bank 1 on the Pi 5: the raw interrupt word, `PCIE_INTE` and `PCIE_INTS` sit at bank 0's offsets (`+0x100`, `+0x11c`, `+0x124`). An edge on GPIO30 with its enable bit set shows in `PCIE_INTS` and raises RP1 vector 1 in the status word; delivery to FreeBSD was not tried, and bank 2 was not measured. The word at `+0x104` of bank 1 is an enable and not a status; `+0x128` holds `iob0`, `iob1`, `iob2`.
- `rp1gpio` named LEDs on the Pi 5, pin 30, with `tools/ledcheck.sh`: 47 of 47 checks. `/dev/led/pwr` and `/dev/led/act` switch and flash the pin; with `invert` 1 the pin reads 1 before any write and follows the inverse of the written state; pins 45 and 54, `invert` 2 and a pin an earlier LED has are refused with their console lines and the module loads; unloading while the LED flashes removes the device; level and `gpioctl` line of the pin end as at the start (#1).
- The 0.2.0 tree on the Pi 5: seven modules build without a warning; `tools/loadcycle.sh` passes 20 of 20 cycles, `devinfo` unchanged, no kernel message; `rp1fan` stays loaded with its mode unchanged.

## [0.2.0]

PWM0 works, clock guards, the MAC address for `cgem0`, named LEDs in `rp1gpio` and scripts for the board procedures. The named LEDs and the four new board scripts have passed the host tests and the syntax check only; they have not run on a board.

### Added
- Board scripts with host tests against stubbed commands, none run on a board yet: `tools/ledcheck.sh` (named LEDs of `rp1gpio` on pin 30: `pwr`, `act`, `invert`, refusals, unload while flashing; #1), `tools/spisweep.sh` (`rxSampleDelay` 0 to 6 at 100 MHz, modes 0 and 3, then 1 to 50 MHz with the lowest passing value; flags a run more than 4 times slower than the others at its rate), `tools/iiccheck.sh` (I2C1 scan, reads, timed long read and interrupt count at 100 and 400 kHz) and `tools/ethcheck.sh` (`cgem0`, PHY, link, MAC address, interrupt count, reload cycles; no DHCP client, the default route is checked to stay as found). Each puts back what it changed, also after a failure. What each assumes about command output on the board is listed in its header and is settled by the first run.
- `rp1gpio`: named `led(4)` devices `/dev/led/pwr` and `/dev/led/act` beside `/dev/led/gpio<N>` (#1). Loader tunables `hw.rp1gpio.led.pwr.pin` and `hw.rp1gpio.led.act.pin` (default -1, none) and `hw.rp1gpio.led.<name>.invert` (0 active high, 1 active low). A named LED does not change its pin's level at attach: a pin the firmware drove keeps its level, any other starts off. The fan pin, a value that is no pin, an invert other than 0 or 1 and a pin an earlier LED has are refused with a message and the module still loads. `hw.rp1gpio.led.pin` behaves as before. No default pins: which pins drive the Pi 5's PWR and ACT LEDs is not established (docs/gpio.md). Host tests and the syntax check only; not run on a board.
- `rp1eth`: loader tunable `hw.rp1eth.ether` sets `cgem0`'s MAC address (the Pi 5 firmware hands over none); strictly parsed, zero and multicast refused with a message, the previous `SPEC_ADDR` restored at detach. Measured stable over 5 reload cycles; link with it not yet shown (no carrier during the test); check in docs/ethernet.md, Open points.
- `rp1spi`: sysctl and loader tunable `dev.spi.N.rxSampleDelay` (DW_apb_ssi RX_SAMPLE_DLY at `0xf0`, 0 to 255 `clk_sys` cycles, default 0) for the one-bit receive shift at 100 MHz. The register and its width are confirmed on the board; whether a value fixes the 100 MHz loop-back is not yet measured.
- `tools/spilb`: SPI loop-back tool for spigen(4) (MOSI wired to MISO), with argument checks and a host-tested logic file. It builds on FreeBSD 15.1; a transfer through it has not run on the board yet.
- `tools/loadcycle.sh` and `make cycle`: load and unload all seven modules a number of times and check that the machine is left as found (every step succeeds, no module left, `devinfo` unchanged, no panic, fault or error line); `-x` also fails when `rp1` attaches, for boards without the chip.
- `rp1eth`: loader tunable `hw.rp1eth.mailbox=1` (default 0) reads the board's MAC address from the VideoCore firmware mailbox (tag `0x00010003`, channel 8) when `hw.rp1eth.ether` is not set. Only on a Raspberry Pi 5 Model B and only while no `rpifreq` or `mbox` device is attached; the mailbox client is private to `rp1eth` until the freebsd-rpi-soc project exports one.
- `tests/test_loadcycle.sh`: host test of `tools/loadcycle.sh` against stubbed `kldload`, `kldunload`, `kldstat`, `devinfo`, `dmesg` and `sysctl`.

### Fixed
- `rp1`: no clock call can stop the fan's clock or write generators 0 to 2. Generator 7 is never counted or stopped, also with `hw.rp1.pwm1=1`; generators 0 to 2 (no enable bit at 11, generator 0 the likely `clk_sys`) are refused with `EPERM`; a generator that may run without an enable bit is not started over (`EBUSY`); the tunables `hw.rp1.clock.*` may not name generator 7 or 0 to 2 for a clock that is not theirs and are refused with a console line.
- `rp1pwm`: a period is RANGE + 1 ticks (measured), so RANGE is written as ticks - 1, a period below 2 ticks is refused, and a period reads back as set. Before, every period was one tick long (100 kHz gave 99800 Hz). For `rp1fan` as a client the period becomes 255 ticks and speed 255 the full duty; not run on PWM1.
- `tools/loadcycle.sh`: counts only this repository's seven modules, by whole name (`rp1fan.ko` made it fail on a Pi 5), and finds new kernel lines by comparing saved `dmesg` text, so a wrapped message buffer cannot hide them.
- `tools/spilb`: prints the first mismatching round, not the last, and times with the monotonic clock.

### Changed
- `rp1`: `clk_pwm0` is clock generator 6 (measured: 1 kHz on GPIO12 counts 10000 edges in 10 s) and `RP1_CLK_PWM0` maps to it by default. `rp1ClockStart` counts users for every clock except `clk_pwm1`; the last `rp1ClockDisable` (or detach) stops a generator it started and restores its previous words. `rp1pwm` starts `clk_pwm0` from the crystal at 50 MHz, so the PWM0 outputs work.
- `tools/buildcheck.sh`: each module is compiled with only the `*_if.h` headers listed in its `SRCS`, and with `FDT` defined as in GENERIC, so a missing interface header is caught on the host; `--headers` lists them; `tests/test_buildcheck.sh` covers the `SRCS` parser.

### Tested
- `rp1pwm` PWM0 on the Pi 5: 9999 and 10000 edges in 10 s at 1 kHz, 200 of 400 reads high at 50 %, 100 of 400 at 25 %, 298 of 400 inverted, 1000 edges in 10 s at 100 Hz; generator 6 restored exactly at unload, fan unchanged.
- `rp1spi`: the DW_apb_ssi register map confirmed by write and read-back on SPI0 and SPI8; `CTRLR0` resets with SSTE set, which the driver clears; 384 transfers at 1 to 100 MHz with `rxSampleDelay` 0 and 2 complete without failures or timeouts; 10 of 10 reload cycles.
- `rp1uart`: the PL011 peripheral id reads `0x11`, `0x10`, `0x34`, `0x00`, cell id `0xb105f00d`.
- `rp1iic`: scans at 100 and 400 kHz take 129 and 60 us per probe, in line with the set rates to about 10 %.
- `rp1gpio`: GPIO29 is the fan's tach line: 111.5, 191.6, 266.5 and 340.9 Hz at four fan speeds, times 30 each 0.95 to 0.97 of `hw.rp1fan.rpm`, and no change with the fan stopped. Pins set through `func` are back exactly after unload.
- `rp1pwm` PWM0 with the RANGE + 1 change: 999872 to 999890 edges in 10 s at 100 kHz, 499947 at 50 kHz, 199979 at 20 kHz, 99989 at 10 kHz, 9999 at 1 kHz (all about 110 ppm low against the system clock); DUTY = RANGE + 1 reads high 1000 of 1000 times.
- `rp1eth` with `hw.rp1eth.mailbox=1` on the Pi 5: the board's address (prefix `2c:cf:67`), the same on 6 of 6 loads, `SPEC_ADDR` put back at every unload; `hw.rp1eth.ether` wins when both are set.
- `tools/loadcycle.sh` on the Pi 5 with `rp1fan` loaded: 20 of 20 cycles, `rp1` attached 20 of 20 times, `devinfo` unchanged, no bad kernel line.
- The whole tree on the Pi 5 after these changes: seven modules and `tools/spilb` build without a warning; `hw.rp1.clock.uart=7` and `hw.rp1.clock.pwm0=0` are refused with their console lines; PWM0 at 1 kHz counts 10002 edges in 10.002 s from generator 6, which reads its previous words after unload; generator 7 unchanged and the fan running throughout.
- `tools/spilb` on the Pi 5 without the jumper: 0 of 16 rounds equal, exit status 3, as it must.
- Raspberry Pi 3 Model B (no RP1, device tree boot): the seven modules and both tools build from the same sources; `tools/loadcycle.sh -x` passes 20 of 20 cycles with `rp1` attaching 0 times, `devinfo` unchanged and no kernel message.
- Banks 1 and 2 of `rp1gpio` end where documented: entries past 5 and 19 read zero without a bus fault, as do entries 28 to 31 of bank 0.
- Phase 7 on the Pi 5 with wires on the header. `rp1uart`: UART0 loop-back (pin 8 to 10) at 115200 baud, 100 of 100 rounds of 4096 bytes equal, no overruns, receive on interrupts, 409600 bytes within 0.04% of the wire time, 20 of 20 reload cycles. `rp1spi`: SPI0 loop-back (pin 19 to 21), 32 of 32 sizes and modes plus 8 of 8 through mmap, 1 to 50 MHz hold, CS0 and CS1 each fall once per transfer and only when selected, `cs` 4 gives `EINVAL`, 20 of 20 reload cycles. `rp1iic`: one device (an I2C port expander driving a character LCD) found at `0x27` in 100 of 100 scans, written and read back, also at 400 kHz.

### Known limitations
- `rp1gpio`: the named LEDs `pwr` and `act` have not run on a board, and which pins drive the Pi 5's power and activity LEDs is not established (#1); there are no default pins.
- `tools/ledcheck.sh`, `tools/spisweep.sh`, `tools/iiccheck.sh`, `tools/ethcheck.sh`: not run on a board; what each assumes about command output there is listed in its header.
- `rp1eth`: link with the address from `hw.rp1eth.ether` or the mailbox is not shown (no carrier during the test).
- Reading physical address `0x1f0000` through `/dev/mem` hangs the Pi 5 (seen once, while looking for the firmware's device tree); nothing in this repository does that.
- `rp1spi`: 100 MHz (divider 2) does not hold with the default `rxSampleDelay` of 0: each received byte arrives one bit late. The delay value that fixes it is not measured; 50 MHz is the highest rate shown to work.
- `rp1iic`: the SCL period is not measured directly (only scan times), and a read longer than one byte is not tried.

## [0.1.0]

First release. Seven modules for stock FreeBSD 15.1 GENERIC on a Raspberry Pi 5; every one of them was built, loaded and unloaded on the board with the fan running.

### Known limitations
- `rp1uart`, `rp1spi`: receive is not tested. The board tests ran without wires on the header, so the loop-backs of [docs/uart.md](docs/uart.md) and [docs/spi.md](docs/spi.md) are not done; transmit, clocks and interrupts are measured.
- `rp1iic`: no device was on the bus. A scan drives SCL and interrupts; a read from a device and the 400 kHz setting are not tested.
- `rp1pwm`: PWM0 attaches but does not run, its clock generator is not known. PWM1 works.
- `rp1spi`: the DW_apb_ssi register map is not printed in the RP1 datasheet; the offsets a transfer needs are confirmed by transmit on the board, the rest is unverified.
- `rp1eth`: the firmware sets no station address, so the address is random at each load and a DHCP server hands out a new lease.
- `rp1eth` refuses to load on kernels with INVARIANTS.
- `rp1gpio`: GPIO44 as the power LED and its polarity are unverified.

### Tested
- Phase 2 on the Pi 5: `dev.rp1.0.clock` equals the raw clock registers for 28 of 28 generators; `rp1ClockEnable`/`rp1ClockDisable` set and clear bit 11 on 15 stopped generators and restore their CTRL word exactly; bit 28 reads as "running"; generators 1 and 2 have no enable bit at 11.
- Phase 3 on the Pi 5: `rp1gpio` lists 54 pins, refuses the fan pin, reads back 100 of 100 levels on a header pin through its own pad, restores every pin exactly at unload; RIO OUT is at `0x00` and OE at `0x04`; the `led(4)` device switches and flashes pin 30.
- Phase 4 on the Pi 5: 250 of 250 GPIO edges counted with one shared-line interrupt each, with and without `hw.rp1.iack`; USB unaffected.
- Phase 5 on the Pi 5: `rp1eth` with a BCM54213PE PHY at MDIO address 1, link at 1000 Mbit/s full duplex, DHCP, 100 MiB transferred both ways with equal SHA-256, 20 of 20 load and unload cycles each with a lease.
- Phase 6 on the Pi 5: PWM1 through `rp1pwm` with `rp1fan` from branch `rp1pwm-client` as its client, loaded without a reboot; the duty on the fan pin matches 1 - speed/255 within the sampling error at four speeds, as with `rp1fan` 0.1.0; `rp1pwm` refuses to unload while the client holds it; the fan runs on at full speed after every unload. PWM0 does not run: its clock generator is not known.
- Phase 7 on the Pi 5, without wires on the header: all UARTs, I2C and SPI controllers attach; UART0 sends 9600 bytes with every edge counted; SPI0 clocks 8192 of 8192 bits at the requested rate with one interrupt per transfer; an I2C1 scan drives SCL and interrupts; all seven modules load and unload together 20 of 20 times with the fan running. The loop-backs and an I2C device are not done.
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
- `rp1eth` takes the Ethernet PHY out of reset: RP1 GPIO32, active low, driven through `rp1gpio` before `cgem`'s attach and put back in reset after its detach. `rp1eth` now depends on `rp1gpio`. Without it no PHY answers on MDIO.
- `rp1gpio` exports `rp1gpioPinOut()`, a plain output level on any pin but the fan's for other modules, gated against detach like `rp1gpioPinFunc()`.
- `rp1` maps `RP1_CLK_UART` to clock generator 4 by default (50 MHz, measured); before, `rp1uart` assumed 48 MHz and the UARTs ran 4% fast. An unset `hw.rp1.clock.*` tunable keeps the default, -1 removes it.
- Documents and manual pages carry the board results of phases 2 to 7; `clk_sys` is 200 MHz as measured, its generator still unknown.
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
