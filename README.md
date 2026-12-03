<h1 align="center">freebsd-rpi-rp1</h1>

<p align="center">FreeBSD 15.1 loadable modules for the RP1 I/O chip of the Raspberry Pi 5: GPIO, Ethernet, PWM, UARTs, I2C, SPI. <b>Written and host-tested; the bus module <code>rp1</code> passes its board test, the function modules have not run on a board yet.</b></p>

<p align="center">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
  <img alt="FreeBSD 15.1 arm64" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Version 0.1.0-dev, unreleased" src="https://img.shields.io/badge/version-0.1.0--dev%20(unreleased)-6E7781?style=flat-square&labelColor=1f2328">
  <img alt="Host test line coverage 100%" src="https://img.shields.io/badge/host%20tests-100%25%20lines-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Board: phase 1 of 7" src="https://img.shields.io/badge/board-phase%201%20of%207-9A6700?style=flat-square&labelColor=1f2328">
</p>

On a Raspberry Pi 5 most of the board's I/O sits behind the RP1 chip. FreeBSD 15.1 GENERIC, started through UEFI firmware, drives only its USB controllers. This repository adds the rest as loadable modules for stock GENERIC, with no kernel rebuild: one bus module, `rp1`, that owns the chip, and one module per function on top of it. How the board looks without them: [docs/background.md](docs/background.md).

## Modules

All function modules depend on `rp1` (contract `RP1_BUS_VERSION` 3, one version for the whole repository). Pin functions are set through `rp1gpio`; no module requires it to be loaded.

| Module | Gives | Also depends on | Manual | Document |
| --- | --- | --- | --- | --- |
| `rp1` | bus: ACPI `\_SB_.RP1B`, chip id, clocks, interrupts over the shared line, child devices | `acpi` | none (see the design) | [bus-design](docs/bus-design.md), [clocks](docs/clocks.md), [interrupts](docs/interrupts.md) |
| `rp1gpio` | 54 pins as `gpio(4)`, all writable except the fan pin; edge counting and pin function on bank 0; optional `led(4)` device (`hw.rp1gpio.led.pin`) | `gpiobus` | [rp1gpio(4)](man/rp1gpio.4) | [gpio](docs/gpio.md) |
| `rp1pwm` | PWM0 (PWM1 with `hw.rp1.pwm1=1`) as `pwmbus(4)` | `pwmbus` | [rp1pwm(4)](man/rp1pwm.4) | [pwm](docs/pwm.md) |
| `rp1eth` | Ethernet through the stock `cgem(4)`; refuses on kernels with INVARIANTS | none | [rp1eth(4)](man/rp1eth.4) | [ethernet](docs/ethernet.md) |
| `rp1uart` | header UARTs as `uart(4)` PL011 | none | [rp1uart(4)](man/rp1uart.4) | [uart](docs/uart.md) |
| `rp1iic` | I2C through the unmodified `ig4_iic.c`; cannot coexist with `ig4.ko`; needs the `dev/ichiic` sources on the build host | none | [rp1iic(4)](man/rp1iic.4) | [i2c](docs/i2c.md) |
| `rp1spi` | DW_apb_ssi controllers as `spibus(4)`, `spigen(4)`; register map unverified | `spibus` | [rp1spi(4)](man/rp1spi.4) | [spi](docs/spi.md) |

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
| `make test` | a C compiler | host tests of the 11 `driver/*/*_logic.c` files and `tools/rp1peek` |
| `make coverage` | a C compiler, gcov | the same, fails below 98% of lines in a file (now 100%) |
| `make buildcheck` | clang or Docker, FreeBSD 15.1 sources in `FBSD_SRC` | syntax check of the 34 kernel files against the 15.1 headers |

## Status

On the board, `rp1` loads and unloads 20 of 20 times with the fan module running and the fan spinning after every unload (phase 1, [docs/bus-design.md](docs/bus-design.md)); no function module has run on a board yet. The firmware's register state has been read on the board with `tools/rp1peek` (a read-only module, `make -C tools/rp1peek`, then `kldload ./rp1peek.ko; sysctl -n debug.rp1peek.dump; kldunload rp1peek`); what that settled is marked **[M]**, the rest **[U]**. Each document carries its own board procedure:

- [docs/hardware.md](docs/hardware.md), [docs/clocks.md](docs/clocks.md), [docs/interrupts.md](docs/interrupts.md): reads and checks (phase 0a, clocks, C1/C2).
- [docs/gpio.md](docs/gpio.md): jumper test and edge counting.
- [docs/ethernet.md](docs/ethernet.md): link, DHCP, transfer, load/unload cycles.
- [docs/pwm.md](docs/pwm.md), [docs/uart.md](docs/uart.md), [docs/i2c.md](docs/i2c.md), [docs/spi.md](docs/spi.md): per-block checks.
- [docs/plan.md](docs/plan.md): order of the phases and open questions.

Source marks used everywhere: **[M]** measured, **[R]** read in a named file, **[U]** unverified with the check that settles it.

## Related

`rp1fan` (repository `rpi5-fan`) runs the Pi 5 fan from one RP1 PWM channel and maps its registers itself. A branch there, `rp1pwm-client`, makes it a client of `rp1pwm` (needs `rp1`, `rp1pwm`, `hw.rp1.pwm1=1`); it is unmerged and waits for the owner's decision.

## Licence

BSD-2-Clause, see [LICENSE](LICENSE).
