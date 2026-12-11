# What FreeBSD 15.1 already has

For each RP1 function: the driver or framework in the FreeBSD 15.1 sources, whether it can attach without a device tree or ACPI node, what this project adds, and whether it is in GENERIC. Marks as in [hardware.md](hardware.md). Paths `sys/...` are in the FreeBSD releng/15.1 tree; `edk2:` in the Pi 5 UEFI firmware tree. GENERIC is `sys/arm64/conf/GENERIC` (`std.dev` and `std.<vendor>`, `options FDT`). All **[R]**; nothing here was loaded on the board.

## Overview

| Function | Attach point | Without device tree or ACPI node | This project adds | In GENERIC |
| --- | --- | --- | --- | --- |
| Ethernet MAC | `sys/dev/cadence/if_cgem.c:1716` probe, `:1730` attach, `DRIVER_MODULE(cgem, simplebus)` `:2002` | No: `ofw_bus_search_compatible` (`:1722`, `sys/dev/ofw/ofw_bus_subr.c:274-279`) needs an OF node | see Ethernet | yes (`sys/arm64/conf/std.xilinx:14`, `sys/conf/files:1328`); all symbols static (`:1995`) |
| PHY | `sys/dev/mii/brgphy.c:203`, table `:159`, `sys/dev/mii/miidevs:202` | yes | nothing; `cgem` passes no delay flags (`if_cgem.c:1841-1843`, `brgphy.c:875`) | yes (`sys/arm64/conf/std.dev:83-84`) |
| UART | `sys/dev/uart/uart_core.c:495` `uart_bus_probe`, `:578` `uart_bus_attach`; PL011 class `sys/dev/uart/uart_dev_pl011.c:373-383` | yes; needs a memory resource, `rclk`, class pointer; no interrupt means polled (`sys/dev/uart/uart_core.c:716-717`) | front-end on `rp1` | yes (`sys/arm64/conf/std.dev:45`, `sys/arm64/conf/std.arm:15`) |
| I2C | `sys/dev/ichiic/ig4_iic.c:1031` `ig4iic_attach`; front-ends `sys/dev/ichiic/ig4_acpi.c:84`, `sys/dev/ichiic/ig4_pci.c` | core yes; interrupt resource mandatory (`sys/dev/ichiic/ig4_iic.c:1062-1074`) | front-end, see I2C | no; `ig4.ko` loadable |
| SPI (DesignWare SSI) | none; only bcm2835, imx, ti, mv, a37x0, zy7, Intel SSP, cqspi, flexspi | n/a | whole controller driver | `spibus` yes (`sys/arm64/conf/std.dev:39`) |
| GPIO | `sys/dev/gpio/gpio_if.m:90-213`; `gpiobus_add_bus` `sys/dev/gpio/gpiobus.c:315`; `gpioc` added `:371-378` | yes | whole controller driver | yes (`sys/arm64/conf/std.dev:24`) |
| PWM | `sys/dev/pwm/pwmbus_if.m:54-111`; `sys/dev/pwm/pwmbus.c:155`; `sys/dev/pwm/pwmc.c:218` | yes (see PWM) | whole controller driver | yes (`sys/arm64/conf/std.dev:42`) |
| LEDs | `sys/dev/gpio/gpioled.c` is `optional gpioled !fdt` (`sys/conf/files:1756`); `sys/dev/gpio/gpioled_fdt.c:226-227` attaches to `ofwbus`/`simplebus` only | no, on arm64 GENERIC | `led_create()` from `rp1gpio` | `led` standard (`files:2338`) |
| Clocks, resets | `sys/dev/clk/clk.c:392` `clkdom_create`, `:1361` `clk_get_by_name`; `sys/dev/hwreset/hwreset.c:79` | by name or id yes; no unregister of a domain or node | keep clocks and resets inside `rp1` | yes (`sys/arm64/conf/std.dev:64,66`) |

## Ethernet

`cgem` is the Cadence GEM driver and RP1's MAC is a Cadence GEM_GXL (RP1 datasheet, chapter 7), but `cgem` attaches only under an OF node with a matching `compatible`. It cannot be linked: its symbols are static, and building `if_cgem.c` into another module fails with `EEXIST` on the module names `simplebus` and `cgem` (`sys/kern/kern_module.c:155-160`, `sys/kern/kern_linker.c:491-494`).

What `cgem` does, which constrains the attachment:

- Clocks come from `clk_get_by_ofw_name` for `pclk`, `hclk`, `tx_clk`, `rx_clk`, `tsu_clk` (`if_cgem.c:1753-1789`); on a link change it retunes only if the clocks exist (`:1474-1506`). Without them the transmit clock rate for 10, 100 and 1000 Mbit is not set by `cgem`; whether RP1 needs that is **[U]** (check: link at 100 and 1000 Mbit on the board).
- `phy-mode` changes behaviour only for SGMII (`:1088-1091`). Whether the PHY or RP1 adds the RGMII delays is **[U]** ([hardware.md](hardware.md)); RP1 generates the RGMII transmit clock in `eth_cfg` CLKGEN, by default at the speed the MAC reports (RP1 datasheet, Table 139), which may make the missing clock retuning harmless **[U]**. The interrupt is set up `INTR_EXCL` (`:1863-1864`).
- DMA tags come from `bus_get_dma_tag` without `BUS_DMA_COHERENT` (`:421-438`) and descriptors are allocated `BUS_DMA_COHERENT` (`:447-448`), so they are uncached on a non-coherent tag (`sys/arm64/arm64/busdma_bounce.c:269-278,517-518`). That matches `_CCA 0` on `RP1B` (`edk2:Platform/RaspberryPi/RPi5/AcpiTables/Dsdt.asl:190`); FreeBSD's ACPI code ignores `_CCA`. 64-bit descriptors are used (`:80-82`).
- The MAC address is read from `CGEM_SPEC_ADDR_LOW/HI(0..3)`; otherwise a random `62:73:64:xx` address is made (`:244-290`). The board's source under ACPI is **[U]** (see [hardware.md](hardware.md)).

Options for the attachment:

1. **OF-node workaround.** The RP1 bus joins the `simplebus` device class with `devclass_set_parent` (`sys/sys/bus.h:768`, `sys/kern/subr_bus.c:1172`; probing walks the parent class chain, `:1697`), implements `ofw_bus_get_devinfo` and `get_node`, and supplies an OF tree. The tree is either the one the firmware passes in ACPI plus device tree mode (`edk2:Platform/RaspberryPi/RPi5/Drivers/RpiPlatformDxe/ConfigTable.c:773-774`; the kernel always tries to load a blob, `sys/arm64/arm64/machdep.c:820-822`) or one the module builds with `OF_install(OFW_FDT)` and `OF_init(blob)` (`sys/dev/ofw/openfirm.c:205,236`). The second is global state and a workaround. Under the board's ACPI boot the kernel has no blob **[M]**: `hw.fdt` has no `dtb` (added only when a blob is installed, `sys/dev/ofw/ofw_fdt.c:122-131` **[R]**), `kenv` has no `dtb` or `fdt` variable, the boot messages mention neither, and `ofwdump -a` finds no root node. Only the module's own tree is available with this firmware setting.
2. **FreeBSD patch.** Split `if_cgem.c` into a core and front-ends, as `ig4` and `dwc` already are. This is a change to the base system and needs the project's review; it is the clean route.
3. **A GEM driver of our own** duplicates `cgem`; rejected by the project rules.

`rp1eth` takes option 1 without `devclass_set_parent` and without a firmware tree: it registers on `rp1` a class that inherits `cgem` and lends a one-node tree only around `cgem`'s attach; option 2 stays the upstream route. Design, limits and board test: [ethernet.md](ethernet.md). `rp1eth` drives the PHY reset (GPIO32) through `rp1gpio` and depends on it ([ethernet.md](ethernet.md)).

## UART

RP1's UARTs are ARM PL011 r1p5 (RP1 datasheet, section 3.2). `uart(4)` already has the PL011 class and `uart_bus_probe(dev, 2, 4, rclk, 0, 0, 0)` plus `uart_bus_attach` is the whole attachment. The front-end sets `sc_class`; the class is found through the linker set `uart_class_set` (`sys/dev/uart/uart_bus.h:73`, `sys/sys/linker.h:133,174`). `rclk` is the rate of `clk_uart`, which is 50 MHz, generator 4 **[M]** ([clocks.md](clocks.md)). Without an interrupt resource the port is polled (`sys/dev/uart/uart_core.c:716-717`).

The kernel exports global functions to modules and not static ones (`sys/kern/link_elf.c:85-92`). On the board's 15.1 kernel `nm -D /boot/kernel/kernel` lists `uart_bus_probe` and `uart_bus_attach` (T), `uart_driver_name` (R) and `linker_kernel_file` (B) **[M]**.

## I2C

`ig4iic` has front-ends for ACPI and PCI. The core needs an interrupt resource (`sys/dev/ichiic/ig4_iic.c:1062-1074`); without a firing interrupt it works at about 100 waits per second (`sys/dev/ichiic/ig4_iic.c:312-319`). RP1's I2C is Synopsys DW_apb_i2c v2.02 on `clk_sys`, typically 200 MHz (RP1 datasheet, sections 3.5 and 2.5.2). A front-end for RP1 would use version `IG4_EMAG` (plain DesignWare, `ic_clock_rate` 100 MHz, `ig4_iic.c:92-94`), so the rate needs a version of its own or a patch **[U]**.

Problem: `ig4.ko` exports no symbols (`sys/modules/i2c/controllers/ichiic/Makefile`, `sys/conf/kmod.mk:9-12`), so a front-end module cannot call the core. Two ways: compile the unmodified `ig4_iic.c` into `rp1iic.ko`, which works only while `ig4.ko` is not loaded (both register `ig4iic`, giving `EEXIST`), or a FreeBSD patch that exports the core. The first way is taken: with `ig4.ko` loaded, `kldload` of `rp1iic.ko` fails with `EEXIST` **[M]** ([i2c.md](i2c.md)).

## SPI

RP1's SPI is Synopsys DW_apb_ssi v4.02a (RP1 datasheet, section 3.6). FreeBSD 15.1 has no driver for it. `rp1spi` is a whole controller driver of class `spi`, implementing `spibus_transfer` (`sys/dev/spibus/spibus_if.m:35`) with a child `spibus`; `spigen(4)` then provides `/dev/spigen*`.

## GPIO

`rp1gpio` is a whole controller driver of class `gpio`, which calls `gpiobus_add_bus` (`sys/dev/gpio/gpiobus.c:315`) and in turn gets `gpioc`; the same pattern as `sys/dev/gpio/pl061.c:498,587`. Stop is `gpiobus_detach_bus` (`sys/dev/gpio/gpiobus.c:329-336`).

## PWM

`rp1pwm` is a whole controller driver of class `pwm` with a child `pwmbus` (`sys/dev/pwm/controller/allwinner/aw_pwm.c:191,388-394` is the pattern); one `pwmc` per channel (`sys/dev/pwm/pwmbus.c:174-182`). `ofw_pwmbus` declines when `get_node` returns -1 (`sys/dev/pwm/ofw_pwmbus.c:107`), and the `pwmc` device-tree branch passes without devinfo (`sys/dev/pwm/pwmc.c:147-155`), so a non-OF parent works.

## LEDs

On arm64 GENERIC, which has `options FDT`, `gpioled.ko` is built from `gpioled_fdt.c` and attaches only to a `gpio-leds` node under `ofwbus` or `simplebus` **[R]** (`sys/modules/gpio/gpioled/Makefile`, `sys/dev/gpio/gpioled_fdt.c:147,226-227`); `rp1gpio` sits below ACPI, so it finds no node. `rp1gpio` instead calls `led_create()` and `led_destroy()` (`sys/dev/led/led.c:274,306`) for the pin named by `hw.rp1gpio.led.pin` ([gpio.md](gpio.md)). The power LED is thought to be GPIO44 **[U]**; where the activity LED sits is **[U]**.

## Clocks and resets

`clk.c` has no way to unregister a clock domain or node, so a module that registered clocks with it could not be unloaded. `rp1` keeps clocks and resets as its own functions ([bus-design.md](bus-design.md)).

## Creating the bus device

Details in [bus-design.md](bus-design.md). Facts behind it **[R]**: ACPI enumerates devices flat under `acpi0` (`sys/dev/acpica/acpi.c:2348-2410`); `acpi_syscontainer` claims `ACPI0004` (`sys/dev/acpica/acpi_container.c:85-100`), calls `bus_identify_children` on attach (`:103-108`) and passes resource and interrupt calls up (`:54-67`); `XHC0` and `XHC1` are siblings under `acpi0`, not children of the container. Attached devices are not probed again at `kldload` (`sys/kern/subr_bus.c:3890-3897`). `DRIVER_MODULE(rp1, acpi_syscontainer)` with an `identify` method is run for every existing container at load (`subr_bus.c:660-670,3894`) and adds `rp1` only under the container whose handle is `\_SB_.RP1B` (`acpi_get_handle`, `acpi_name`, `sys/dev/acpica/acpivar.h:532`). `PBAR` is read as 64 bits with `AcpiEvaluateObject` because `acpi_GetInteger` is 32-bit (`acpi.c:2748`). Children use `device_add_child` (`subr_bus.c:1461`) with a per-child resource list (`:2874,2942`, `bus_generic_rl_*` `:4228-4351`). The alternative, `identify` on `nexus` with a fixed base, loses the tie to `RP1B` and its `_STA`.
