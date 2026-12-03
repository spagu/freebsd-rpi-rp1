# RP1 hardware notes

What is known about the RP1 chip on the Raspberry Pi 5, and where each statement comes from. Marks: **[M]** measured on the board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it.

Nothing here has been confirmed by code in this repository; there is none yet.

## Confirmed by the fan module

`rp1fan` (separate repository, file `driver/rp1fan_reg.h`) uses these values and runs on the board **[M]**. Its header says they come from the Linux drivers for RP1 and for the BCM2712 temperature monitor **[R]**.

| Item | Value |
| --- | --- |
| RP1 peripherals, physical base | `0x1f00000000` |
| system information block | base + `0x00000`; chip identifier at offset 0 reads `0x20001927` |
| clocks | base + `0x18000` |
| PWM1 | base + `0x9c000`; the fan is channel 3 |
| pin control, bank 2 (pins 34 to 53) | base + `0xd8000` |
| pads, bank 2 | base + `0xf8000` |
| PWM1 clock | control `0x84`, integer divider `0x88`, fraction `0x8c` inside the clock block |
| SoC temperature (BCM2712, not RP1) | `0x107d542000`, register `0x200` |

The mapping is made with `pmap_mapdev_attr()`, one 4 KiB block at a time **[R]** (`driver/rp1fan_map.c`).

## From memory of the Linux sources, not yet read for this project

Every row is **[U]**. Check for all of them: the RP1 device tree include and the `rp1` drivers in the Raspberry Pi Linux tree, and the RP1 peripherals datasheet; then a read of the block on the board.

| Block | Offset from the base | Kind of controller |
| --- | --- | --- |
| resets | `0x14000` | RP1's own |
| UART0 to UART5 | `0x30000` to `0x44000`, step `0x4000` | PL011 |
| SPI0 and following | from `0x50000` | Synopsys DesignWare SSI |
| I2C0 and following | from `0x70000` | Synopsys DesignWare I2C |
| PWM0 | `0x98000` | RP1's own |
| pin control, banks 0 and 1 | `0xd0000`, `0xd4000` | RP1's own |
| GPIO data (RIO), bank 0 | `0xe0000` | RP1's own |
| pads, banks 0 and 1 | `0xf0000`, `0xf4000` | RP1's own |
| Ethernet MAC | `0x100000` | Cadence GEM |
| Ethernet wrapper | `0x104000` | RP1's own |
| USB controllers | `0x200000`, `0x300000` | xHCI (already driven) |

The four offsets the fan module uses (clocks, PWM1, bank 2 and its pads) agree with this layout, which is weak support for the rest.

The 40-pin header is bank 0, pins 0 to 27 **[U]**.

## Interrupts

Open. Under Linux RP1 raises MSI-X interrupts through the PCIe port and the `rp1` driver demultiplexes them **[U]**. Here the firmware hides the PCIe port, yet the two USB controllers work with interrupts **[M]** (they attach as `xhci` and a USB serial adapter enumerates behind one of them), so the firmware has routed at least those two to the interrupt controller. Whether the other blocks' interrupts are routed too, and to which numbers, is not known. Check: the `_CRS` of `XHC0` and `XHC1` in the DSDT, the UEFI firmware's RP1 set-up code, and RP1's own interrupt configuration registers read on the board.

GPIO as plain input and output, PWM and polled I2C or SPI could work without an answer. Ethernet could not.

## What FreeBSD already has

Each row is **[U]** until the file has been read in the 15.1 sources.

| Function | Candidate in the FreeBSD tree | What would be new |
| --- | --- | --- |
| Ethernet | `cgem(4)`, Cadence GEM | attachment under the RP1 bus, the wrapper block, PHY reset, MAC address |
| UARTs | the PL011 back-end of `uart(4)`, which already drives the debug UART **[M]** | attachment, clock rate |
| LEDs | `gpioled(4)` | attachment once GPIO exists |
| GPIO | the `gpio` and `gpiobus` framework | the whole controller driver |
| PWM | the `pwmbus` framework | the whole controller driver |
| I2C | the `iicbus` framework; an existing DesignWare controller driver may be reusable | attachment, or a controller driver |
| SPI | the `spibus` framework | attachment, or a controller driver |
