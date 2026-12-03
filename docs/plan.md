# Plan

Goal: the functions of the RP1 chip that FreeBSD 15.1 leaves without a driver on a Raspberry Pi 5 (Ethernet, GPIO, I2C, SPI, PWM, header UARTs, LEDs) usable through FreeBSD's own frameworks, from loadable modules on stock GENERIC.

State: no code. The facts behind this plan are in [background.md](background.md) and [hardware.md](hardware.md).

## Constraints set by the project owner

- **No kernel rebuild.** Everything is a loadable module for stock GENERIC, started through UEFI firmware.
- **Native FreeBSD code**, BSD-2-Clause, `style(9)`, no LinuxKPI. Identifiers are camelCase with the module's prefix.
- **One capability per step.** Each step is built on the board, run there and judged by what the board shows, with a count and a denominator.
- **Linux is left out.** Neither its code nor its sources are used, not even as a reference. Facts about the hardware come from the manufacturers' documents, the board's firmware (its sources and the tables it hands to the system), the FreeBSD tree and measurement on the board.
- **Existing FreeBSD drivers are attached, not duplicated.** Where the tree has a driver for the controller inside RP1, this project writes the attachment and nothing more.
- **Unverified statements carry [U]** and the check that would settle them.
- **Kernel-independent code is split out and tested on the host**, at least 98% line coverage per file.
- **Every start step has a mirrored stop step**; unload must work after a start that failed half way.

## Modules

Separate modules, one repository. A fault or an unload of one function must not take the others down, and the Ethernet port is likely to be the way into the board.

| Module | Holds | Depends on |
| --- | --- | --- |
| `rp1` | the bus: register mapping, chip identity, clocks, resets, interrupt demultiplexing, creation of the child devices | nothing |
| `rp1gpio` | GPIO and pin function for the three banks | `rp1` |
| `rp1eth` | attachment of the Ethernet MAC | `rp1`, `rp1gpio` |
| `rp1pwm` | both PWM blocks | `rp1`, `rp1gpio` |
| `rp1iic`, `rp1spi` | I2C and SPI controllers | `rp1`, `rp1gpio` |
| `rp1uart` | attachment of the header UARTs | `rp1`, `rp1gpio` |

Clocks and resets stay inside `rp1`: every block needs them, and separate modules for them would add load order without adding anything a user can leave out.

The interface between `rp1` and its children (clock on and off, reset, interrupt, register window) is a contract. One version number covers the whole repository, and a change to the contract rebuilds every module.

## Order of work

| Phase | Result on the board |
| --- | --- |
| 0. Reconnaissance | documents only: ACPI tables and firmware set-up read, interrupts question answered, FreeBSD candidates read, every **[U]** in [hardware.md](hardware.md) either settled or given a probe |
| 1. Bus | `rp1` loads, checks the chip identifier, publishes it, unloads; 20 of 20 cycles with the fan module loaded and undisturbed |
| 2. Clocks and resets | read-only dump of every clock and reset matches the firmware's state; then on and off for one unused block |
| 3. GPIO, no interrupts | `/dev/gpioc0`; a header pin driven and read back through a jumper |
| 4. Interrupts | a GPIO edge counted; depends on the answer from phase 0 |
| 5. Ethernet | link, address from DHCP, a file transferred with its checksum, 20 load and unload cycles |
| 6. PWM | a header pin's duty measured; the fan module turned into a client of `rp1pwm` |
| 7. I2C, SPI, UARTs | one device on each bus read; a loop-back on a header UART |
| 8. Release 0.1.0 | install target, manual pages, test table |

Phase 4 may move after phase 5 or before phase 3 once phase 0 has shown how interrupts arrive.

## Working assumptions

Each is a guess until the named phase has read the source or the board.

| Assumption | Why it matters | Settled in |
| --- | --- | --- |
| The firmware leaves RP1 configured and its registers mapped at `0x1f00000000` on every boot and firmware version | the bus module has no other way to find the chip | 0, 1 |
| A module can create a bus device with no ACPI node behind it and give its children memory and interrupt resources | it is the route without a kernel rebuild and without a firmware change | 0, 1 |
| The interrupts of RP1 blocks other than USB reach the interrupt controller, or can be made to by writing RP1's own registers | Ethernet and GPIO events need them | 0, 4 |
| `cgem(4)` can attach to a parent that is neither device tree nor ACPI with a small front-end | otherwise the Ethernet step is a driver, not an attachment | 0 |
| Two modules writing RP1's clock and pin registers do not collide while the fan module is still independent | the fan must keep running during phases 1 to 5 | 1, 2 |
| The Ethernet PHY has a driver in `miibus(4)` and its reset line is an RP1 pin | it sets the dependency of `rp1eth` on `rp1gpio` | 0, 5 |

## The fan module

`rp1fan` lives in its own repository and maps RP1 registers by itself. Until phase 6 it stays as it is, and `rp1` must not touch the clock, PWM channel and pin it uses. In phase 6 the register access moves to `rp1pwm` and the fan module becomes its client; there is one implementation of the PWM block afterwards, not two.

## Out of scope

- BCM2712 functions: CPU frequency, SoC temperature as a system sensor, watchdog, hardware RNG.
- Sound, GPU, camera and display connectors.
- The external PCIe connector.
- Other Raspberry Pi models; they have no RP1.

## Decisions

- Separate modules over one large driver, one repository for all of them.
- A repository of its own, apart from the fan module.
