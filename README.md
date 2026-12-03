<h1 align="center">freebsd-rpi-rp1</h1>

<p align="center">FreeBSD drivers for the RP1 I/O chip of the Raspberry Pi 5: GPIO, Ethernet, I2C, SPI, PWM, UARTs. <b>Plan only; no code yet.</b></p>

<p align="center">
  <img alt="FreeBSD 15.1 arm64" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Raspberry Pi 5 Model B" src="https://img.shields.io/badge/Raspberry%20Pi-5%20Model%20B-C51A4A?style=flat-square&labelColor=1f2328&logo=raspberrypi&logoColor=white">
  <img alt="Status: plan only, no code" src="https://img.shields.io/badge/status-plan%20only%2C%20no%20code-9A6700?style=flat-square&labelColor=1f2328">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
</p>

On a Raspberry Pi 5 most of the board's I/O sits behind one chip, RP1. FreeBSD 15.1 GENERIC, started through UEFI firmware, drives two parts of it: the USB controllers and nothing else. The Ethernet port, the 40-pin header (GPIO, I2C, SPI, PWM, UARTs) and the LEDs have no driver.

This repository is to add them as loadable modules for stock GENERIC, with no kernel rebuild: one bus module that owns the chip, and one small module per function on top of it.

## State

Nothing is built and nothing has run. The repository holds the measurement of what is missing, the facts collected about the chip and the plan.

| Function | FreeBSD 15.1 GENERIC on the board | Planned module |
| --- | --- | --- |
| USB 3 and USB 2 | works | none needed |
| SD card, SDIO | works (not part of RP1) | none needed |
| Ethernet | no interface | `rp1eth` |
| GPIO on the 40-pin header | no `/dev/gpioc*` | `rp1gpio` |
| I2C, SPI | no device | `rp1iic`, `rp1spi` |
| PWM | no device | `rp1pwm` |
| UARTs on the header | only the debug UART, which is not part of RP1 | `rp1uart` |

How this was measured: [docs/background.md](docs/background.md).

## Documents

- [docs/background.md](docs/background.md): what attaches on the board today and what does not.
- [docs/hardware.md](docs/hardware.md): the RP1 chip as far as it is known, with the source of each statement.
- [docs/plan.md](docs/plan.md): modules, order of work, constraints, open questions.

## Related

The fan output of the Pi 5 is one PWM channel of RP1. It is driven today by `rp1fan`, a separate module in a separate repository, which maps the registers it needs by itself. [docs/plan.md](docs/plan.md) says how the two are meant to meet.

## Licence

BSD-2-Clause, see [LICENSE](LICENSE).
