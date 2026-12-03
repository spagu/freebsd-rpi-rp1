# RP1 interrupts

How RP1's interrupts reach the CPU on this board, and how `rp1` takes them over ("What rp1 does"). The check "rows" was done on the board, and C1 and C2 are answered by the board runs of phases 4 and 5 ("result"); C3 belongs to route B, which is not taken. Marks and source names as in [hardware.md](hardware.md). `Rp1.h` is `edk2:Silicon/RaspberryPi/RpiSiliconPkg/Include/Rp1.h`. The firmware is the one firmware v0.3 builds, so these are the files the board runs **[R]**.

## Summary

- The firmware does not set up MSI-X and does not touch an MSI controller on the BCM2712 side. RP1 stays in legacy INTx mode. Only RP1 vectors 31 (`USBHOST0_0`) and 36 (`USBHOST1_0`) are enabled; both arrive on PCIe2 INTA#, GIC interrupt 261 (SPI 229), level, active high, shared. ACPI gives that number to both xHCI controllers **[R]**.
- No other RP1 vector is enabled, so today no GPIO, Ethernet, I2C, SPI, UART or PWM interrupt reaches the GIC **[R]**. On the board MSIX_CFG(n) has ENABLE for n = 31 and 36 only, and `vmstat -i` shows one line `gic0,s229: xhci0+` (both controllers) **[M]** (check "rows").
- A module can most likely enable further vectors the same way, hook interrupt 261 shared and demultiplex: route A. **[M]**: vectors 0, 6, 8, 19 and 25 deliver on the board ("result" under Board checks).
- MSI-X (route B) would turn off RP1's INTx and cut the xHCI interrupts. It is not a route for phases 4 and 5.

## Vector table

61 vectors connected to interrupt sources **[R]** (RP1 datasheet, section 6.2). Numbers from `Rp1.h:115-175` **[R]**; the datasheet does not list them.

| Vector | Block | Vector | Block |
| --- | --- | --- | --- |
| 0 to 2 | IO_BANK0 to IO_BANK2 | 31 to 34 | USBHOST0_0 to _3 |
| 3, 4 | AUDIO_IN, AUDIO_OUT | 35 | USBHOST1 |
| 5 | PWM0 | 36 to 39 | USBHOST1_0 to _3 |
| 6 | ETH | 40 | DMA |
| 7 to 13 | I2C0 to I2C6 | 41 | PWM1 |
| 14 to 16 | I2S0 to I2S2 | 42 to 46 | UART1 to UART5 |
| 17, 18 | SDIO0, SDIO1 | 47, 48 | MIPI0, MIPI1 |
| 19 to 24 | SPI0 to SPI5 | 49 | VIDEO_OUT |
| 25 | UART0 | 50, 51 | PIO_0, PIO_1 |
| 26 to 29 | TIMER_0 to TIMER_3 | 52 | ADC_FIFO |
| 30 | USBHOST0 | 53 | PCIE_OUT |
| 54 to 56 | SPI6 to SPI8 | 57 to 60 | PROC_MISC, SYSCFG, CLOCKS_DEFAULT, VBUSCTRL |

Trigger types: most RP1 interrupts hold their line for as long as any of their sources is active, that is level; "the only true edge-level interrupts in RP1 are the set of vectors assigned to USBHOST0 and USBHOST1" **[R]** (RP1 datasheet, section 6.2). GPIO level interrupts need the IACK mechanism or interrupts may be missed **[R]** (RP1 datasheet, section 3.1.2).

## Vector configuration registers

In the PCIe configuration block at base + `0x108000` (CPU `0x1f00108000`) **[R]** (RP1 datasheet, Table 2; `Rp1.h:77`). Write aliases used by the firmware: `+0x800` SET, `+0xc00` CLR **[R]** (`Rp1.h:185-187`).

| Register | Offset | Meaning |
| --- | --- | --- |
| MSIX_CFG(n) | `0x008 + 4n` | per-vector configuration; the datasheet lists n = 0 to 63 (Table 86, Table 89; `Rp1.h:190`) |
| bit 0 ENABLE | | interrupt enable |
| bit 1 TEST | | "ORed with interrupt source for test purposes": a software trigger |
| bit 2 IACK | | write 1 to clear the mask set when the interrupt was raised; self clearing |
| bit 3 IACK_EN | | enable the IACK mechanism |
| INTSTATL, INTSTATH | `0x108`, `0x10c` | raw interrupt status, bits 0 to 31 and 32 to 63 (Tables 90, 91) |

All **[R]** (RP1 datasheet, Tables 86 and 89 to 91). With IACK_EN set, a vector masks its line when first raised and unmasks it when IACK is written; if the source is still active then, a new message is sent **[R]** (RP1 datasheet, section 6.2). The datasheet describes this for MSI-X; whether IACK_EN and IACK act the same in INTx mode, and whether INTSTAT bit n is vector n, is **[U]** (check C2).

## What the firmware sets up

| Step | What | Source |
| --- | --- | --- |
| RP1 start | enables the PCI device, reads BAR1 and the chip id | `edk2:Silicon/RaspberryPi/RpiSiliconPkg/Drivers/Rp1BusDxe/Rp1BusDxe.c:202-250` |
| Interrupts | sets ENABLE through the SET alias for MSIX_CFG(31) and (36) only; IACK_EN untouched; no MSI-X table or capability writes | `Rp1BusDxe.c:93-105,271` |
| MSI controller | none in `Silicon/Broadcom/Bcm27xx` or `Platform/RaspberryPi/RPi5`; PCIe2 `INTR2_CPU` all masked | `edk2:Silicon/Broadcom/Bcm27xx/Library/Bcm2712PciHostBridgeLib/Bcm2712PciHostBridge.c:448-450` |
| PCIe2 inbound | one window: PCIe 0 to CPU 0, 64 GiB | `Bcm2712PciHostBridge.c:413-427`; `edk2:Silicon/Broadcom/Bcm27xx/Include/IndustryStandard/Bcm2712Pcie.h:162-182` |
| PCI2 in ACPI | `_STA` forced 0, "Reserved by RP1"; its `_PRT` maps INTA to 261 | `edk2:Platform/RaspberryPi/RPi5/Drivers/RpiPlatformDxe/ConfigTable.c:144`; `edk2:Platform/RaspberryPi/RPi5/AcpiTables/Dsdt.asl:172-177` |
| RP1 in ACPI | `\_SB.RP1B` (ACPI0004), `PBAR` patched to BAR1, `PINT` 261 "Shared level interrupt - PCIE2 INTA# SPI" | `Dsdt.asl:185-206`, `ConfigTable.c:240` |
| xHCI | `XHC0`, `XHC1` at BAR1 + `0x200000` and + `0x300000`, 1 MiB, `Interrupt(Level, ActiveHigh, Shared){PINT}` | `Rp1.asi:24-60` (same directory as `Rp1.h`) |
| GIC | GIC-400 (GICv2), distributor `0x107fff9000`; no GICv2m frame, no ITS | `edk2:Platform/RaspberryPi/RPi5/RPi5.dsc:435-436`, `AcpiTables/Madt.aslc:64` |

FreeBSD names a GIC interrupt by its SPI number, interrupt id minus 32, so 261 shows as `gic0,s229` **[R]** (`sys/arm/arm/gic.c:271`).

That RP1 raises INTx for any enabled vector while MSI-X is off is inferred: the firmware relies on it and USB works **[M]**; the rule itself is **[U]**; that it holds for vectors 0, 6, 8, 19 and 25 is **[M]**.

## Route A: shared INTx (recommended)

RP1 side: set ENABLE through `0x1f00108000 + 0x800 + 0x008 + 4n`, clear it through the CLR alias (`+0xc00`); IACK_EN and IACK for level vectors, as the datasheet describes, if INTx honours them **[U]** (check C2). No BCM2712 change.

FreeBSD side **[R]**:

- An ACPI interrupt resource on arm64 goes `acpi_set_resource`, `acpi_map_intr`, `nexus_acpi_map_intr`, `intr_map_irq` (`sys/dev/acpica/acpi.c:1464-1473`, `sys/dev/acpica/acpi_resource.c:193-212`, `sys/arm64/arm64/nexus.c:649-672`, `sys/arm64/include/intr.h:46`). For a child without an ACPI handle the default is level, active high (`acpi_resource.c:198-199`), which is right for SPI 229.
- GICv2 takes the ACPI interrupt number as the interrupt id (`sys/arm/arm/gic.c:809-814`) and accepts a second handler when polarity and trigger match (`gic.c:889-893`). The xHCI driver allocates the line `RF_SHAREABLE` with a threaded handler, not `INTR_EXCL` (`sys/dev/usb/controller/generic_xhci.c:93-94,113-114`).
- `rp1` therefore maps `PINT` with `acpi_map_intr`, allocates it shareable and installs one filter.

`rp1` is **not** an INTRNG interrupt controller. `intr_pic_deregister()` panics with "not implemented" in 15.1 (`sys/kern/subr_intr.c:874-878`), so a module that registered one could never be unloaded **[R]**. Instead `rp1` implements `bus_setup_intr` and `bus_teardown_intr` for its children and an IRQ resource manager for ids 0 to 60 (see [bus-design.md](bus-design.md)), and dispatches from the one filter on interrupt 261.

Filter: read INTSTATL and INTSTATH (if C2 confirms they work in INTx mode; otherwise call each enabled child's filter), dispatch, acknowledge level vectors, return `FILTER_STRAY` when nothing of its own is pending. Stop: clear ENABLE for every vector `rp1` set, then tear down. Never clear 31 and 36.

## What rp1 does

Route A as written in `driver/rp1/rp1_intr.c`, `rp1_intr_child.c`, `rp1_res.c` and `rp1_intr_logic.c`; nothing of it has run on the board.

- **Line.** `attach` reads `PINT` from `\_SB_.RP1B`, maps it with `acpi_map_intr(dev, PINT, NULL)`, which takes the default level, active high, allocates it `RF_ACTIVE | RF_SHAREABLE` and installs one filter, `INTR_MPSAFE`, no ithread. `detach` tears it down, releases it and calls `intr_unmap_irq` on its own mapping, the way `gpiobus` releases a mapped interrupt (`sys/dev/gpio/gpiobus.c:890-905`) **[R]**. The xHCI controllers' mapping of the same GIC line is a separate entry and is not touched. Without `PINT` or without the PCIe block `rp1` attaches all the same and children get `ENXIO` from `bus_setup_intr`.
- **Vectors as resources.** `rp1` has an `rman` for vectors 0 to 60. A child's `SYS_RES_IRQ` rid 0 is reserved from it; vectors 30 to 39 (USB) are refused at `bus_setup_intr` even if a table mistake handed one out.
- **Handlers.** Each vector in use has an `intr_event` of its own (`intr_event_create`), created at its first `bus_setup_intr` and destroyed at `rp1`'s detach, after the filter on `PINT` is gone. The child's filter and ithread handler are added to it with `intr_event_add_handler`, so a child gets the ordinary semantics: a filter alone, an ithread alone, or a filter returning `FILTER_SCHEDULE_THREAD`. The stock code runs them (`intr_event_handle`, `sys/kern/kern_intr.c:1345-1460`) **[R]**, nested inside `rp1`'s filter as a cascaded interrupt controller's dispatch is. Why not a software interrupt or a task queue: the event already does the scheduling, the ithread priority and the draining at removal, and its hooks are where a level vector has to be masked and unmasked.
- **Hooks.** Before a child's ithread runs, ENABLE of its vector is cleared through the CLR alias, because the source stays asserted until the ithread has served it; after the ithread, ENABLE is set again through the SET alias, unless teardown has switched the vector off meanwhile (checked under a spin lock). After a filter that handled the interrupt, and after the ithread, IACK is written if `hw.rp1.iack=1`.
- **Enable.** MSIX_CFG(n) ENABLE is set through the SET alias (`+0x800`) after the first handler of the vector is in place, and cleared through the CLR alias (`+0xc00`) before the last one is removed. With `hw.rp1.iack=1` IACK_EN is set and cleared together with ENABLE. `rp1` keeps a mask of the vectors it enabled; 31 and 36 never enter it, so no write of `rp1` touches them.
- **Dispatch.** The filter returns `FILTER_STRAY` at once when no vector is enabled, so the USB interrupts cost one memory read of a variable. Otherwise it reads INTSTATL and INTSTATH, keeps the bits of vectors it enabled, and calls each one's event; `FILTER_HANDLED` when one was pending, `FILTER_STRAY` otherwise, so the line's other handlers are judged on their own. With `hw.rp1.callall=1` it does not read INTSTAT and calls every enabled vector's event on each interrupt; the children's filters decide, and `rp1` returns `FILTER_STRAY`. That is the fallback if check C2 shows INTSTAT bit n is not vector n in INTx mode. It costs every child an extra filter call per USB interrupt, and an ithread-only child an ithread run.
- **Counters.** `dev.rp1.0.intr.<n>.count` (dispatched), `.stray` (dispatched to an event without handlers), `.cfg` (MSIX_CFG(n), read live), `dev.rp1.0.intr.intstat` (INTSTATH:INTSTATL, read live), `dev.rp1.0.intr.enabled` (the mask), `iack` and `callall` (the tunables). `vmstat -i` does not show RP1 vectors: they are not INTRNG sources.

Both tunables default to 0, and the board runs needed neither: edges count the same with and without `hw.rp1.iack=1` ("result" under Board checks).

## Route B: MSI-X (rejected for phases 4 and 5)

Needs, in order:

1. An MSI target on the BCM2712 side, reachable from PCIe2, that turns a write into a GIC interrupt. The firmware sets up none and the ACPI tables describe none (above) **[R]**. Its address, its GIC interrupt range and the PCIe2 inbound window it needs are in no allowed source read **[U]**; they would need the manufacturer's BCM2712 documentation. A free inbound window might be `RC_BAR4` at PCIe2 base `0x1000120000 + 0x40d4`, remap at `+0x410c` **[R]** (`Bcm2712Pcie.h:158,173`); its state on the board is **[U]** (check C3).
2. GIC interrupts for those vectors that ACPI does not use; FreeBSD accepts an edge ACPI interrupt for any SPI below `nirqs` **[R]** (`gic.c:809-833,895-908`).
3. RP1's MSI-X table entries and MSI-X Enable through the PCIe2 indirect configuration window: index register at config base + `0x9000`, index `0x00100000`, data at config base + `0x8000` **[R]** (`edk2:Platform/RaspberryPi/RPi5/AcpiTables/PcieCommon.asi:29-39`, `Bcm2712Pcie.h:196-197`). Table location **[U]**.

Blocker: a PCIe function with MSI-X enabled must not use INTx. That is the PCIe specification, not read for this project **[U]**. It would kill interrupt 261 for `xhci0` and `xhci1`, so route B is not taken unless the USB controllers are also moved to MSI-X.

## Board checks

| Check | Procedure |
| --- | --- |
| C1 | GPIO bank 0, n = 0, no pin interrupt enabled. Note the `gic0,s229` count in `vmstat -i`. Set MSIX_CFG(0) ENABLE, pulse TEST through the SET and CLR aliases; the count should rise. Clear ENABLE. |
| C2 | Read MSIX_CFG(31) and (36) bit 3 and INTSTATL/H with USB busy and idle: `sysctl dev.rp1.0.intr.31.cfg dev.rp1.0.intr.36.cfg dev.rp1.0.intr.intstat`. Then with one GPIO edge enabled ([gpio.md](gpio.md)): bit 0 of `intstat` should follow the pin. If it does not, set `hw.rp1.callall=1`. Whether level vectors need `hw.rp1.iack=1` in INTx mode: count edges with and without it. |
| result | **[M]**, phases 4 and 5. C1 is answered by the direct route instead of the TEST pulse: with one bank 0 edge enabled, every GPIO edge gave one `gic0,s229` interrupt (250 edges, the count rose by 250 on top of `xhci`'s) and one `dev.rp1.0.intr.0.count`, no strays; vector 0 has ENABLE (`cfg` 1) only while `rp1gpio` holds it. The same with `hw.rp1.iack=1` (`cfg` 9): both work for edge sources, so IACK is not needed in INTx mode for them. `intstat` read 0 between edges (it was never caught high; bit 0 following the pin is not shown). Vectors 6 (Ethernet: 99297 interrupts over a 200 MiB transfer), 8 (I2C1), 19 (SPI0, one per transfer) and 25 (UART0) count as well. `xhci0` kept its USB devices throughout; no storm. `hw.rp1.callall` was not needed. |
| C3 | Read RC_BAR4 to 10 (`0x10001240d4` up). Only for route B. |
| rows | Done **[M]**, read with `rp1peek` before `rp1` was ever loaded: MSIX_CFG(31) = `0x1001`, MSIX_CFG(36) = `0x2001`, ENABLE nowhere else; IACK_EN (bit 3) clear on both; INTSTATL and INTSTATH 0 at the time of the read. Bits [14:12] are non-zero in vectors 30 to 40 and 47 to 49 (1 for 30 to 34, 2 for 35 to 39, 3 for 40, 6, 7, 4 for 47, 48, 49), meaning **[U]**; `rp1` writes only bits 0 to 3. Word `0x108004` reads 4, **[U]**. `vmstat -i` shows `gic0,s229: xhci0+`; `acpidump -dt` shows `PINT` `0x105` (261) and both `_CRS` give it as level, active high, shared. |

## Risks

- A level storm on a line shared with USB: enable a vector only after its child handler exists, and mask in the block first.
- Ethernet latency is coupled to the xHCI threaded handler on the same line.
- IACK behaviour for level sources in INTx mode is **[U]**; edge sources and the blocks run so far work without it **[M]**.
- The firmware: this is firmware v0.3; another version may enable more or fewer vectors.
- This firmware enables vectors 31 and 36 only **[M]**; another firmware version may differ.

## When polling is the only option

If C1 fails (no interrupt arrives for an enabled vector), if IACK or level handling cannot be done without a storm, or if the Ethernet latency through the shared line is unusable. Polling covers GPIO as plain input and output, PWM, and polled I2C or SPI; it does not cover Ethernet.
