# Plan

Goal: the functions of the RP1 chip that FreeBSD 15.1 leaves without a driver on a Raspberry Pi 5 (Ethernet, GPIO, I2C, SPI, PWM, header UARTs, LEDs) usable through FreeBSD's own frameworks, from loadable modules on stock GENERIC.

State: phases 0 to 7 are written and pass the host tests (the 11 driver logic files and the 2 tool logic files at 100% of lines) and a syntax check of the kernel files against the 15.1 headers. On the board phases 0a and 1 to 6 are done and phase 7 is done as far as it goes without wires on the header: every module loads, works as far as measured and unloads 20 of 20 times with the fan running. What the board settled is **[M]** in the documents: `clk_uart` (generator 4, 50 MHz) and the `clk_sys` rate (200 MHz), the RIO offsets, the Ethernet PHY (BCM54213PE at address 1) and its reset line (GPIO32), interrupts by route A for GPIO, Ethernet, I2C, SPI and UART. Release 0.1.0 is made from this state. Open on the board after it: the receive sample delay that makes SPI hold at 100 MHz, the SCL period of I2C measured directly, link with the MAC of `hw.rp1eth.ether`, GPIO44 as the power LED (needs the owner's eyes).

Documents: [background.md](background.md) (what the board shows), [hardware.md](hardware.md) (address map, blocks, Ethernet board facts), [clocks.md](clocks.md) (clock block, resets), [gpio.md](gpio.md) (pins and header), [interrupts.md](interrupts.md), [freebsd.md](freebsd.md) (what the tree already has), [bus-design.md](bus-design.md) (the `rp1` module and its contract).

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
| `rp1eth` | attachment of the Ethernet MAC | `rp1`, `rp1gpio` (PHY reset) |
| `rp1pwm` | both PWM blocks | `rp1` |
| `rp1iic`, `rp1spi` | I2C and SPI controllers | `rp1` |
| `rp1uart` | attachment of the header UARTs | `rp1` |

Pin functions are set through `rp1gpio` (sysctls or `rp1gpioPinFunc()`). Only `rp1eth` depends on it, for the PHY reset line (GPIO32).

Clocks and resets stay inside `rp1`: every block needs them, and separate modules for them would add load order without adding anything a user can leave out.

The interface between `rp1` and its children (clock on and off, reset, interrupt, register window) is a contract. One version number covers the whole repository, and a change to the contract rebuilds every module.

## Order of work

Phases 0a to 6 are done on the board; phase 7 is done with wires on the header (UART0 and SPI0 loop-backs, an I2C1 device); phase 8 is done.

| Phase | Result on the board |
| --- | --- |
| 0. Reconnaissance | documents only: ACPI tables and firmware set-up read, interrupts question answered, FreeBSD candidates read, every **[U]** in [hardware.md](hardware.md) either settled or given a probe |
| 1. Bus | `rp1` loads, checks the chip identifier, publishes it, unloads; 20 of 20 cycles with the fan module loaded and undisturbed. **Done [M]** |
| 2. Clocks and resets | read-only dump of every clock and reset matches the firmware's state; then on and off for one unused block. **Done [M]**: dump 28 of 28, on and off on 15 generators, `clk_uart` found ([clocks.md](clocks.md)) |
| 3. GPIO, no interrupts | `/dev/gpioc0`; a header pin driven and read back through a jumper. **Done [M]** without a jumper: the pin read back through its own pad, 100 of 100 ([gpio.md](gpio.md)) |
| 4. Interrupts | a GPIO edge counted; depends on the answer from phase 0. **Done [M]**: 250 of 250 edges, one interrupt each, `xhci` unaffected |
| 5. Ethernet | link, address from DHCP, a file transferred with its checksum, 20 load and unload cycles; uses the OF-node workaround for `cgem` (see [ethernet.md](ethernet.md)). **Done [M]**: 1000BASE-T, DHCP, 100 MiB both ways with equal SHA-256, 20 of 20 cycles |
| 6. PWM | a header pin's duty measured; the fan module turned into a client of `rp1pwm`. **Done [M]** on PWM1: duty measured on the fan pin, `rp1fan` as a client without a reboot; PWM0 **[M]** with `clk_pwm0` = generator 6: 1 kHz counts 10000 edges in 10 s on GPIO12 |
| 7. I2C, SPI, UARTs | one device on each bus read; a loop-back on a header UART. **[M]**: attach, clocks, 20 of 20 cycles; UART0 and SPI0 loop-backs (SPI to 50 MHz); one I2C device written and read at 100 and 400 kHz |
| 8. Release 0.1.0 | install target and manual pages exist; the test table is filled from board results. **Done**: the table is "Status" in the README, what is not covered is "Known limitations" in the changelog |

Phase 0 has shown that interrupts arrive by route A ([interrupts.md](interrupts.md)), through `rp1` itself, so phase 4 keeps its place after phase 3. Phase 5 needs interrupts; the `cgem` decision is made (below).

## Working assumptions

Each is a guess until the named phase has read the source or the board.

| Assumption | Why it matters | Settled in | Outcome of phase 0 |
| --- | --- | --- | --- |
| The firmware leaves RP1 configured and its registers mapped at `0x1f00000000` on every boot and firmware version | the bus module has no other way to find the chip | 0, 1 | The firmware patches `PBAR` of `\_SB_.RP1B` to BAR1 **[R]**; the value on this board is **[M]**. Other firmware versions and a boot with RP1 not configured: **[U]**, `attach` fails with `ENXIO`. |
| A module can create a bus device with no ACPI node behind it and give its children memory and interrupt resources | it is the route without a kernel rebuild and without a firmware change | 0, 1 | Yes: `rp1` attaches under `acpi_syscontainer` through `identify` **[R]**; board load still to do. |
| The interrupts of RP1 blocks other than USB reach the interrupt controller, or can be made to by writing RP1's own registers | Ethernet and GPIO events need them | 0, 4 | Yes **[M]**: route A, shared line, vectors 0, 6, 8, 19 and 25 deliver; check C1 answered ([interrupts.md](interrupts.md)). |
| `cgem(4)` can attach to a parent that is neither device tree nor ACPI with a small front-end | otherwise the Ethernet step is a driver, not an attachment | 0 | No, not for a plain attachment: `cgem` needs an OF node, and its symbols are static **[R]**. Decided: option 1, a class inheriting `cgem` with a one-node OF tree lent around attach (`rp1eth`); option 2, a FreeBSD patch, stays the upstream route ([freebsd.md](freebsd.md), [ethernet.md](ethernet.md)). Run on the board **[M]** ([ethernet.md](ethernet.md)). |
| Two modules writing RP1's clock and pin registers do not collide while the fan module is still independent | the fan must keep running during phases 1 to 5 | 1, 2 | No collision **[M]**: in every board run the fan kept its speed and `rp1fan` read no invalid value. |
| The Ethernet PHY has a driver in `miibus(4)` and its reset line is an RP1 pin | it sets the dependency of `rp1eth` on `rp1gpio` | 0, 5 | Yes **[M]**: a BCM54213PE at MDIO address 1, `brgphy(4)`; its reset is RP1 GPIO32, active low, so `rp1eth` depends on `rp1gpio` and drives the pin through `rp1gpioPinOut()` ([ethernet.md](ethernet.md)). |

## The fan module

`rp1fan` lives in its own repository and maps RP1 registers by itself. Until phase 6 it stays as it is, and `rp1` must not touch the clock, PWM channel and pin it uses. In phase 6 the register access moves to `rp1pwm` and the fan module becomes its client (branch `rp1pwm-client` of `rpi5-fan`, unmerged, awaiting the owner's decision; it needs `rp1`, `rp1pwm` and `hw.rp1.pwm1=1`); there is one implementation of the PWM block afterwards, not two.

## Out of scope

- BCM2712 functions: CPU frequency, SoC temperature as a system sensor, watchdog, hardware RNG.
- Sound, GPU, camera and display connectors.
- The external PCIe connector.
- Other Raspberry Pi models; they have no RP1.

## Decisions

- Separate modules over one large driver, one repository for all of them.
- A repository of its own, apart from the fan module.
