<h1 align="center">freebsd-rpi-rp1</h1>

<p align="center">FreeBSD 15.1 loadable modules for the RP1 I/O chip of the Raspberry Pi 5: GPIO, Ethernet, PWM, UARTs, I2C, SPI. <b>Release 0.1.0, host-tested and run on a Pi 5: GPIO, edge interrupts, Ethernet at 1000 Mbit/s and PWM1 pass their board tests; UART, I2C and SPI pass their loop-back and device tests on the header (SPI up to 50 MHz); PWM0 runs from `clk_pwm0`, generator 6.</b></p>

<p align="center">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
  <img alt="FreeBSD 15.1 arm64" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Version 0.1.0" src="https://img.shields.io/badge/version-0.1.0-0550AE?style=flat-square&labelColor=1f2328">
  <img alt="Host test line coverage 100%" src="https://img.shields.io/badge/host%20tests-100%25%20lines-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Board: phases 1 to 7" src="https://img.shields.io/badge/board-phases%201--7-1A7F37?style=flat-square&labelColor=1f2328">
</p>

On a Raspberry Pi 5 most of the board's I/O sits behind the RP1 chip. FreeBSD 15.1 GENERIC, started through UEFI firmware, drives only its USB controllers. This repository adds the rest as loadable modules for stock GENERIC, with no kernel rebuild: one bus module, `rp1`, that owns the chip, and one module per function on top of it. How the board looks without them: [docs/background.md](docs/background.md).

## Modules

All function modules depend on `rp1` (contract `RP1_BUS_VERSION` 3, one version for the whole repository). Pin functions are set through `rp1gpio`; `rp1eth` requires it for the PHY reset line.

| Module | Gives | Also depends on | Manual | Document |
| --- | --- | --- | --- | --- |
| `rp1` | bus: ACPI `\_SB_.RP1B`, chip id, clocks, interrupts over the shared line, child devices | `acpi` | none (see the design) | [bus-design](docs/bus-design.md), [clocks](docs/clocks.md), [interrupts](docs/interrupts.md) |
| `rp1gpio` | 54 pins as `gpio(4)`, all writable except the fan pin; edge counting and pin function on bank 0; optional `led(4)` devices (`hw.rp1gpio.led.pin`, named `pwr` and `act` with `hw.rp1gpio.led.<name>.pin` and `.invert`) | `gpiobus` | [rp1gpio(4)](man/rp1gpio.4) | [gpio](docs/gpio.md) |
| `rp1pwm` | PWM1 with `hw.rp1.pwm1=1` as `pwmbus(4)`; PWM0 on GPIO 12 to 15 as `pwmbus(4)` | `pwmbus` | [rp1pwm(4)](man/rp1pwm.4) | [pwm](docs/pwm.md) |
| `rp1eth` | Ethernet through the stock `cgem(4)`; takes the PHY out of reset (GPIO32); MAC address from `hw.rp1eth.ether` or, with `hw.rp1eth.mailbox=1`, from the firmware; refuses on kernels with INVARIANTS | `rp1gpio` | [rp1eth(4)](man/rp1eth.4) | [ethernet](docs/ethernet.md) |
| `rp1uart` | header UARTs as `uart(4)` PL011 | none | [rp1uart(4)](man/rp1uart.4) | [uart](docs/uart.md) |
| `rp1iic` | I2C through the unmodified `ig4_iic.c`; cannot coexist with `ig4.ko`; needs the `dev/ichiic` sources on the build host | none | [rp1iic(4)](man/rp1iic.4) | [i2c](docs/i2c.md) |
| `rp1spi` | DW_apb_ssi controllers as `spibus(4)`, `spigen(4)`; register map confirmed on SPI0 and SPI8 by write and read-back (the datasheet prints none) | `spibus` | [rp1spi(4)](man/rp1spi.4) | [spi](docs/spi.md) |

## Build, install, load

On FreeBSD 15.1 arm64 with `/usr/src/sys`:

```
make modules
make install            # KMODDIR=/boot/modules, MANDIR=/usr/local/share/man/man4
make load               # rp1, then MODS (default: all); make load MODS="rp1gpio rp1pwm"
make unload             # reverse order, rp1 last
make status
```

Loading changes nothing in the fan's PWM channel; after any unload the fan keeps running (`rp1fan` is separate, see [docs/plan.md](docs/plan.md)).

## Test

| Command | Needs | Does |
| --- | --- | --- |
| `make test` | a C compiler | host tests of the 11 `driver/*/*_logic.c` files, `tools/rp1peek`, `tools/spilb`, the `SRCS` parser of `tools/buildcheck.sh` and `tools/loadcycle.sh`, `tools/ledcheck.sh`, `tools/spisweep.sh`, `tools/iiccheck.sh` and `tools/ethcheck.sh` against stubbed commands (`tests/test_<script>.sh`) |
| `make coverage` | a C compiler, gcov | the same, fails below 98% of lines in a file (now 100%) |
| `make buildcheck` | clang or Docker, FreeBSD 15.1 sources in `FBSD_SRC` | syntax check of the 38 kernel files against the 15.1 headers, each module with only the `*_if.h` headers of its own `SRCS` |
| `make cycle` | FreeBSD, root, built modules | `tools/loadcycle.sh`: 20 load and unload cycles of all seven modules; passes when every step succeeds, no module stays loaded, `devinfo` is as before and the kernel printed no panic, fault or error line. `make cycle CYCLEFLAGS=-x` on a board without RP1 also fails if `rp1` attaches. Only the seven modules of this repository are counted, by whole name; kernel lines are compared as saved text, so a wrapped message buffer does not hide them |
| `sh tools/ledcheck.sh [-p pin] [driver-dir]` | FreeBSD, root, built modules, nothing of `rp1` loaded | named `led(4)` devices of `rp1gpio` on pin 30: `pwr` and `act`, `invert` 0 and 1, the refusals, unload while flashing, pin back as found ([gpio](docs/gpio.md)). Not yet run on a board |
| `sh tools/spisweep.sh` | FreeBSD, root, `rp1spi` and `spigen` loaded, MOSI wired to MISO | `dev.spi.0.rxSampleDelay` 0 to 6 at 100 MHz in modes 0 and 3 through `tools/spilb`, the lowest passing value, then 1 to 50 MHz with it; the delay is put back at exit ([spi](docs/spi.md)). Not yet run on a board |
| `sh tools/iiccheck.sh -a addr [driver-dir]` | FreeBSD, root, a device on I2C1 | scan, register reads, a timed long read and the interrupt count at 100 and 400 kHz; pins and modules put back ([i2c](docs/i2c.md)). Not yet run on a board |
| `sh tools/ethcheck.sh [-e mac] [-m] [driver-dir]` | FreeBSD, root, a cable in the Ethernet port | `cgem0`, PHY, link, MAC address, interrupt count and reload cycles; runs no DHCP client, leaves the default route alone and refuses when the login or the default route is on `cgem0` ([ethernet](docs/ethernet.md)). Not yet run on a board |

## Status

Board results, Pi 5 with FreeBSD 15.1 GENERIC and the fan module running (each document has a "Board results" section):

| Phase | Module | Result |
| --- | --- | --- |
| 1 | `rp1` | 20 of 20 load and unload cycles |
| 2 | `rp1` clocks | dump equal to the registers, 28 of 28 generators; on and off on 15; `clk_uart` = generator 4 at 50 MHz |
| 3 | `rp1gpio` | 54 pins, fan pin refused, 100 of 100 read-backs, restore exact, `led(4)` |
| 4 | `rp1gpio` + `rp1` | 250 of 250 GPIO edges counted, one interrupt each, USB unaffected |
| 5 | `rp1eth` | 1000BASE-T, DHCP, 100 MiB both ways with equal SHA-256, 20 of 20 cycles with a lease |
| 6 | `rp1pwm` | PWM1 duty measured on the fan pin; `rp1fan` runs as its client; PWM0 at 1 kHz counts 10000 edges in 10 s on GPIO12, duty and inversion as set; `clk_pwm0` is generator 6; a period is RANGE + 1 ticks, 100 kHz counts 999872 to 999890 edges in 10 s |
| 7 | `rp1uart`, `rp1iic`, `rp1spi` | attach; 20 of 20 cycles of all modules; with wires: UART0 loop-back 100 of 100 at 115200, SPI0 loop-back 32 of 32 sizes and modes at 1 MHz, 1 to 50 MHz in modes 0 and 3 (100 MHz fails, one bit late), I2C1 device at `0x27` written and read at 100 and 400 kHz |

Boards without RP1: the chip exists only on the Raspberry Pi 5, so on any other board the modules have nothing to drive. On a Raspberry Pi 3 Model B (BCM2837, FreeBSD 15.1 GENERIC, device tree boot, no ACPI devices and no PCI) all seven modules and both tools build from the same sources, `tools/loadcycle.sh -x` passes 20 of 20 cycles, `rp1` attaches 0 of 20 times, `devinfo` stays the same and the kernel prints nothing **[M]**. That is the whole result there: the board's own GPIO, UART, SPI and I2C belong to the base system's drivers for its SoC, not to this repository.

What is not covered is listed under "Known limitations" in [CHANGELOG.md](CHANGELOG.md): SPI at 100 MHz, a direct measurement of the I2C clock.

The firmware's register state was read with `tools/rp1peek` (a read-only module, `make -C tools/rp1peek`, then `kldload ./rp1peek.ko; sysctl -n debug.rp1peek.dump; kldunload rp1peek`); what the board settled is marked **[M]**, the rest **[U]**. Each document carries its own board procedure:

- [docs/hardware.md](docs/hardware.md), [docs/clocks.md](docs/clocks.md), [docs/interrupts.md](docs/interrupts.md): reads and checks (phase 0a, clocks, C1/C2).
- [docs/gpio.md](docs/gpio.md): jumper test and edge counting.
- [docs/ethernet.md](docs/ethernet.md): link, DHCP, transfer, load/unload cycles.
- [docs/pwm.md](docs/pwm.md), [docs/uart.md](docs/uart.md), [docs/i2c.md](docs/i2c.md), [docs/spi.md](docs/spi.md): per-block checks.
- [docs/plan.md](docs/plan.md): order of the phases and open questions.

Source marks used everywhere: **[M]** measured, **[R]** read in a named file, **[U]** unverified with the check that settles it.

## Related

`rp1fan` (repository `rpi5-fan`) runs the Pi 5 fan from one RP1 PWM channel and maps its registers itself. A branch there, `rp1pwm-client`, makes it a client of `rp1pwm` (needs `rp1`, `rp1pwm`, `hw.rp1.pwm1=1`); it passes the board test of phase 6 and is unmerged, waiting for the owner's decision.

## Install from the freebsd-rpi package repository

The modules of this repository are also built as the package `freebsd-rpi-rp1-kmod` in the signed pkg repository of [freebsd-rpi](https://github.com/spagu/freebsd-rpi), for `FreeBSD:15:aarch64` (`kmods_<minor>` per FreeBSD minor release). On a freebsd-rpi image the repository is already configured; update the drivers, and only them, with:

```sh
freebsd-rpi-update -n    # dry run
freebsd-rpi-update       # upgrade, kldxref, names loaded modules that need a reload
```

On another system, copy `freebsd-rpi.conf` and the public key from the freebsd-rpi repository (`files/pkg/`, `files/keys/`; see docs/BUILD.md there), then `pkg install freebsd-rpi-rp1-kmod`. The package kernel must match the release the modules were built for.

## Licence

BSD-2-Clause, see [LICENSE](LICENSE).
