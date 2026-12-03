# Background

What a Raspberry Pi 5 Model B shows under FreeBSD 15.1-RELEASE-p7 arm64, GENERIC kernel, started through UEFI firmware (ACPI, no device tree). Everything here was read on one board with `devinfo -v`, `ifconfig -l`, `sysctl`, `pciconf -l`, `kldstat` and a listing of `/dev`. Nothing was loaded or changed for it.

Marks used in these documents: **[M]** measured on the board, **[R]** read in a source that is named, **[U]** unverified, with the check that would settle it.

## What attaches

| Device | Driver | ACPI handle |
| --- | --- | --- |
| debug UART | `uart0`, PrimeCell PL011 | `\_SB_.SOCB.URT0` |
| two USB controllers | `xhci0`, `xhci1` | `\_SB_.RP1B.XHC0`, `\_SB_.RP1B.XHC1` |
| SD card slot | `sdhci_acpi0` | `\_SB_.SDC0` |
| SDIO for the Wi-Fi chip | `sdhci_acpi1` | `\_SB_.SDC1` |
| PCIe host bridge, external connector | `pcib0`, with one bridge and an empty bus behind it | `\_SB_.PCI1` |
| clock | `efirtc0` | none |

All **[M]**. The container `\_SB_.RP1B` holds the two USB controllers and no other device **[M]**.

## What does not

| Function | What the board shows |
| --- | --- |
| Ethernet | `ifconfig -l` lists `lo0` and the Wi-Fi interface only |
| GPIO | no `/dev/gpioc*` |
| I2C, SPI, PWM | no `/dev/iic*`, `/dev/spigen*` or PWM device |
| further UARTs | `ttyu0` is the only one |
| LEDs | no `/dev/led` directory |
| CPU frequency | no `dev.cpu.0.freq`; `powerd(8)` has nothing to drive |
| SoC temperature | no kernel sysctl for it |
| watchdog, hardware RNG | no device for either |
| sound | `/dev/sndstat` lists no device |

All **[M]**.

The first five rows are functions of RP1 and are the subject of this repository. The last four belong to the BCM2712 SoC and are outside it.

Two ACPI PCIe host bridges, `\_SB_.PCI0` and `\_SB_.PCI2`, are present and disabled **[M]**. RP1 is a PCIe device behind one of the SoC's PCIe ports **[U]** (check: the RP1 peripherals datasheet, `acpidump -dt` on the board and the UEFI firmware's sources). On this board the firmware does not hand that port to the operating system and describes two USB controllers of RP1 as plain ACPI devices instead. A driver therefore cannot find RP1 by PCI enumeration here.

## What already reaches RP1

`rp1fan`, the fan module from the separate fan repository, is loaded on the board **[M]** and runs the fan through RP1's PWM block. It maps physical memory by fixed address, reads the chip identifier and writes one clock divider, one PWM channel and one pin's function. It uses no interrupt. [hardware.md](hardware.md) lists the addresses it relies on.

That is the proof that the registers of RP1 are reachable from a module on stock GENERIC, with the firmware's set-up left as it is.

Since phase 1 the board's `/boot/modules` also holds `rp1.ko` from this repository **[M]**. Nothing loads it at boot (no `kld_list` entry, no PnP data for `devmatch`), so the state above is unchanged until `kldload rp1`.
