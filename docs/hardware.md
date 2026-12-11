# RP1 hardware notes

What is known about the RP1 chip on the Raspberry Pi 5, and where each statement comes from. Marks: **[M]** measured on the board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it.

Source names: `RP1 datasheet` is the RP1 Peripherals datasheet, cited by table or section number; `edk2:` is the Pi 5 UEFI firmware tree (edk2-platforms at the commit firmware v0.3 builds); `sys/` is the FreeBSD releng/15.1 tree; `Pi documentation` is the manufacturer's Raspberry Pi hardware documentation (raspberrypi.com, "Raspberry Pi hardware").

Related documents: [clocks.md](clocks.md) (clock block, resets), [gpio.md](gpio.md), [interrupts.md](interrupts.md), [freebsd.md](freebsd.md).

## Address mapping

- RP1's own bus address of its APB peripheral space is `0xc0_4000_0000`, which is also the address used for DMA **[R]** (RP1 datasheet, Table 1: "Periphs (APB0) 0xC0.4000.0000"). The CPU sees the peripherals as offsets from the base assigned in BAR1 **[R]** (RP1 datasheet, section 2.3.1).
- The firmware reads that base from PCI BAR1 and reads the chip identifier at offset 0 **[R]** (`edk2:Silicon/RaspberryPi/RpiSiliconPkg/Include/Rp1.h:15,20,180`, `edk2:Silicon/RaspberryPi/RpiSiliconPkg/Drivers/Rp1BusDxe/Rp1BusDxe.c:236-250`). It hands the base to the OS as `PBAR` of `\_SB_.RP1B`, see [bus-design.md](bus-design.md). The value `0x1f00000000` and the identifier `0x20001927` are **[M]** (below).
- CPU address = `PBAR` + offset. The offsets in this document are the block addresses of RP1 datasheet Table 2 less `0x40000000`; the `RP1_*_BASE` values of `edk2:Silicon/RaspberryPi/RpiSiliconPkg/Include/Rp1.h:20-108` carry the same numbers **[R]**.
- Atomic aliases: a block marked "Atomic Y" in RP1 datasheet Table 2 has, per 4 KiB of registers, `+0x0000` read/write, `+0x1000` XOR, `+0x2000` SET, `+0x3000` CLR, 16 KiB in all **[R]** (RP1 datasheet, section 2.4). UART, SPI, I2C, I2S, the Ethernet MAC, DMA, SDIO, USB and the MIPI data blocks are "N" (no aliases). The firmware writes the PCIe configuration block through other aliases, `+0x800` SET and `+0xc00` CLR **[R]** (`Rp1.h:185-187`), see [interrupts.md](interrupts.md).
- Mapping attribute: the datasheet recommends `Device_nGnRE` on AArch64 **[R]** (RP1 datasheet, section 3.3.1.2). FreeBSD's `VM_MEMATTR_DEVICE` is `VM_MEMATTR_DEVICE_nGnRE` **[R]** (`sys/arm64/include/vm.h:38`). `pmap_mapdev_attr()` as used by the fan module works on the board **[M]**.

## Confirmed by the fan module

`rp1fan` (separate repository, file `driver/rp1fan_reg.h`) uses these values and runs on the board **[M]**. The values are read from that file **[R]**.

| Item | Value |
| --- | --- |
| RP1 peripherals, physical base | `0x1f00000000` |
| system information block | base + `0x00000`; chip identifier at offset 0 reads `0x20001927` |
| clocks | base + `0x18000` |
| PWM1 | base + `0x9c000`; the fan is channel 3 |
| pin control, bank 2 | base + `0xd8000`; the fan pin is entry 11 (GPIO45), function 0 |
| pads, bank 2 | base + `0xf8000` |
| PWM1 clock | control `0x84`, integer divider `0x88`, fraction `0x8c` inside the clock block |
| SoC temperature (BCM2712, not RP1) | `0x107d542000`, register `0x200` |

The mapping is made with `pmap_mapdev_attr()`, one 4 KiB block at a time **[R]** (`driver/rp1fan_map.c`). The block offsets agree with RP1 datasheet Table 2 and `Rp1.h` **[R]**. The PWM1 clock registers are in no allowed source; they are known only because the fan runs with them **[M]**.

## Read on the board

`tools/rp1peek` is a module that reads and prints the registers below and writes none: `kldload ./rp1peek.ko; sysctl -n debug.rp1peek.dump; kldunload rp1peek`. It takes `PBAR` from ACPI, stops when the chip identifier is wrong, and maps each range Device-nGnRE only for the read. The ranges are the blocks that are RP1's own and always clocked (system information, resets, clocks, PLLs, pin control, RIO, pads of all three banks, the vector registers); no function block, because one with its clock stopped may not answer.

| Item | Read | Where the rest is |
| --- | --- | --- |
| `PBAR`, `PINT` | `0x1f00000000`, `0x105` (261), from `acpidump -dt` **[M]** | [bus-design.md](bus-design.md) |
| system information | `0x00` `0x20001927`, `0x04` 2, `0x08` to `0x10` 0, `0x14` to `0x1c` three words that look random **[M]**; meaning of all but `0x00` **[U]** | - |
| resets `0x14000` to `0x14010` | all 0 **[M]** | [clocks.md](clocks.md) |
| clocks, PLLs | 9 generators running, `PLL_SYS` locked, the other two stopped **[M]** | [clocks.md](clocks.md) |
| pin control, RIO, pads | [gpio.md](gpio.md), "As the firmware leaves the pins" | [gpio.md](gpio.md) |
| vector registers | ENABLE on 31 and 36 only **[M]** | [interrupts.md](interrupts.md), check "rows" |

## Block table

Offsets are from the base (RP1 datasheet Table 2, `Rp1.h`) **[R]**. Every APB and AHB block sits in a 16 KiB slot, the USB controllers in 1 MiB each **[R]** (RP1 datasheet, Table 1; `Rp1.h:110`). IRQ is the RP1 vector number (`RP1_INT_*`, `Rp1.h:115-175`) **[R]**; how a vector reaches the CPU is in [interrupts.md](interrupts.md). Kind and clock are from the datasheet section named; "-" means no allowed source says.

| Block | Offset | Kind | IRQ | Clock |
| --- | --- | --- | --- | --- |
| system information | `0x000000` | RP1's own; reg 0 chip id | - | - |
| syscfg | `0x008000` | RP1's own | 58 | - |
| resets | `0x014000` | undocumented, see [clocks.md](clocks.md) | - | - |
| clocks_main, clocks_video | `0x018000`, `0x01c000` | RP1's own; 50 MHz crystal (2.5) | 59 | - |
| PLL sys / audio / video | `0x020000` / `0x024000` / `0x028000` | RP1's own (2.5) | - | crystal |
| UART0 to UART5 | `0x030000` + n * `0x4000` | ARM PL011 r1p5 (3.2) | 25, 42, 43, 44, 45, 46 | `clk_uart` (3.2) |
| SPI8 | `0x04c000` | Synopsys DW_apb_ssi v4.02a (3.6) | 56 | `clk_sys` (3.6.1.1) |
| SPI0 to SPI7 | `0x050000` + n * `0x4000` | as SPI8; SPI4 and SPI7 are slaves (3.6.1) | 19-24 (SPI0-5), 54, 55 | `clk_sys` |
| I2C0 to I2C6 | `0x070000` + n * `0x4000` | Synopsys DW_apb_i2c v2.02 (3.5) | 7 to 13 | `clk_sys` (3.5.1.2) |
| audio in / out | `0x090000` / `0x094000` | RP1's own | 3 / 4 | audio PLL (2.5.4) |
| PWM0, PWM1 | `0x098000`, `0x09c000` | RP1's own (3.4) | 5, 41 | `clk_pwm`; registers on `clk_sys` (3.4.3) |
| I2S0 to I2S2 | `0x0a0000` + n * `0x4000` | Synopsys DesignWare I2S 1.11a (3.7) | 14, 15, 16 | - |
| timer | `0x0ac000` | RP1's own | 26-29 | - |
| SDIO configuration | `0x0b0000`, `0x0b4000` | RP1's own | - | - |
| ADC and temperature | `0x0c8000` | RP1's own; 4 external inputs and a temperature sensor (chapter 1) | 52 | - |
| pin control, banks 0-2 | `0x0d0000`, `0x0d4000`, `0x0d8000` | RP1's own, see [gpio.md](gpio.md) | 0, 1, 2 | - |
| GPIO data (RIO), banks 0-2 | `0x0e0000`, `0x0e4000`, `0x0e8000` | RP1's own (3.3) | - | - |
| pads, banks 0-2 | `0x0f0000`, `0x0f4000`, `0x0f8000` | RP1's own | - | - |
| Ethernet pads | `0x0fc000` | RP1's own; no register list | - | - |
| Ethernet MAC | `0x100000` | Cadence GEM_GXL 1p09 (7) | 6 | RGMII 125 MHz from the core PLL (2.5.3) |
| Ethernet wrapper (`eth_cfg`) | `0x104000` | RP1's own, RP1 datasheet Tables 133 to 142 | - | - |
| PCIe configuration, vector block | `0x108000` | DesignWare PCIe endpoint v5.30a configuration and RP1 vector registers (6.1) | 53 | - |
| USB control | `0x160000`, `0x164000` | RP1's own | 30, 35 | - |
| SDIO0, SDIO1 | `0x180000`, `0x184000` | Synopsys MSHC v1.70a, SD Host Controller 4.20 (4) | 17, 18 | - |
| DMA | `0x188000` | DMA controller; not described further | 40 | - |
| USB0, USB1 | `0x200000`, `0x300000` | Synopsys dwc_usb3 v3.30b, xHCI 1.2 (5) | 31, 36 | - |

Not in scope and not listed: PIO `0x178000` (IRQ 50, 51), MIPI and camera `0x110000` and up (47, 48), video out `0x140000` and up (49), watchdog `0x154000`, ticks `0x174000`, VBUS control `0x170000` (60), shared SRAM behind BAR2 **[R]** (RP1 datasheet, Table 2 and section 2.3.1; `Rp1.h`).

Which clock generator feeds DMA, I2S, SDIO, the ADC and the Ethernet MAC's bus and time-stamp unit is **[U]**; check: read every generator of the clock block on the board ([clocks.md](clocks.md)) and stop one only in phase 2.

## Ethernet board facts

From the datasheet **[R]** (RP1 datasheet, chapter 7): Cadence GEM_GXL 1p09, 10/100/1000 Mbit, RGMII to an external PHY, half or full duplex, 64-bit DMA addresses, jumbo frames to 16383 bytes, an IEEE 1588 time-stamp unit, four address filters. The wrapper `eth_cfg` (`0x104000`, atomic aliases) holds CONTROL, STATUS (RGMII link, speed, duplex as the MAC sees them), the TSU timer, CLKGEN (RGMII transmit clock: enable, speed from the MAC or overridden, `TXCLKDELEN` adds delay to the transmit clock, reset 0) and an interrupt block **[R]** (RP1 datasheet, Tables 133 to 142). The Ethernet pads block `0x0fc000` has no register list **[R]** (RP1 datasheet, Table 2 only).

None of the following is in an allowed source read:

| Item | Status and check |
| --- | --- |
| PHY address | 1 **[M]** (`miibus` probe, `devinfo -rv`) |
| PHY part | Broadcom BCM54213PE, OUI `0x18c086`, model `0xa`, rev 2, driven by `brgphy(4)` **[M]** |
| RGMII delays (PHY or MAC) | CLKGEN `0x80` after boot (bit 9 clear) **[M]**; with `phy-mode` `rgmii-id` 1000BASE-T carries traffic both ways **[M]**; who adds which delay **[U]**, check: the PHY's delay settings over MDIO |
| PHY reset line | RP1 GPIO32, active low **[M]**: undriven with a pull-down after boot, PHY silent; driven high, the PHY answers ([gpio.md](gpio.md), [ethernet.md](ethernet.md)) |
| MAC address | none before the OS: `SPEC_ADDR` empty at the first attach after boot **[M]**; `edk2:` has no RP1 Ethernet or MAC code **[R]**; the ACPI tables carry none (`acpidump -dt`) **[M]**; the firmware mailbox gives the board's address **[M]** ([ethernet.md](ethernet.md)) |
| GEM without writes to `eth_cfg` | works **[M]**: CONTROL 0, CLKGEN `0x80`, INTE 1 after boot, so `rp1eth`'s plan writes nothing and the link comes up |

- DMA: `\_SB_.RP1B` carries `_CCA 0` (not cache coherent) **[R]** (`edk2:Platform/RaspberryPi/RPi5/AcpiTables/Dsdt.asl:190`); FreeBSD's ACPI code ignores `_CCA` and `cgem` allocates descriptors uncached, which matches **[R]** (see [freebsd.md](freebsd.md)). The firmware opens one inbound PCIe window, PCIe 0 to CPU 0, 64 GiB **[R]** (`edk2:Silicon/Broadcom/Bcm27xx/Library/Bcm2712PciHostBridgeLib/Bcm2712PciHostBridge.c:413-427`). Whether RP1 can reach all RAM through it is **[U]**; check: a DMA transfer to a buffer above 4 GiB on the board.

## Other board facts

Pins that the board uses on RP1 are in [gpio.md](gpio.md). The fan uses GPIO45 (bank 2, entry 11), function 0, PWM1 channel 3 **[M]** (fan module). The Pi 5 has a four-pin fan connector: +5 V, PWM, ground, tach **[R]** (Pi documentation, the Raspberry Pi 5 fan connector).
