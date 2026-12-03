# Bus design: the `rp1` module and its contract

How `rp1` finds the chip on stock GENERIC 15.1, what it gives to the function modules, and how it shares the chip with `rp1fan`. The facts behind it are in [hardware.md](hardware.md), [interrupts.md](interrupts.md) and [freebsd.md](freebsd.md). Paths of the form `sys/...` are in the FreeBSD 15.1 sources, paths of the form `edk2:...` are in the Pi 5 UEFI firmware sources (edk2-platforms at the commit firmware v0.3 builds).

## Where `rp1` attaches

The firmware describes RP1 as `\_SB_.RP1B`, an ACPI container (`_HID ACPI0004`) with two names in it: `PBAR`, the CPU address of RP1's peripheral window, and `PINT`, the interrupt the two USB controllers share (`edk2:Platform/RaspberryPi/RPi5/AcpiTables/Dsdt.asl:185-206`) **[R]**. FreeBSD attaches `acpi_syscontainer` to it (`sys/dev/acpica/acpi_container.c:85-100`) **[R]**, and an attached device is not probed again when a module loads, so `rp1` cannot take the container over.

`rp1` therefore attaches as a child of the container:

- `DRIVER_MODULE(rp1, acpi_syscontainer, ...)` with an `identify` method. At `kldload` the kernel calls `identify` for every existing container (`sys/kern/subr_bus.c:660-670`) **[R]**.
- `identify` adds one `rp1` device, and only under the container whose ACPI handle is that of `\_SB_.RP1B` (`AcpiGetHandle`, compared by handle rather than by name) and only if that container has no `rp1` child yet.
- `probe` returns `BUS_PROBE_DEFAULT`; `attach` reads `PBAR` as a 64-bit integer (`AcpiEvaluateObjectTyped`, because `acpi_GetInteger` is 32-bit).

No firmware change, no device tree, no address compiled into the module. A base the firmware did not patch (`PBAR` = 0, `_STA` = 0) makes `attach` fail with `ENXIO`.

## Address window

| Range from `PBAR` | Owner |
| --- | --- |
| `0x000000`-`0x003fff` | `rp1` itself: system information (chip identifier, platform) |
| `0x018000`-`0x02bfff` | `rp1` itself from phase 2: clocks and PLLs; not mapped in phase 1 |
| `0x108000`-`0x108fff` | `rp1` itself from phase 4: interrupt configuration (`MSIX_CFG`) |
| `0x200000`-`0x3fffff` | the USB controllers, held by `xhci0` and `xhci1`; never allocated by this project |
| any other block | a child module, through its resource list |

`rp1` allocates its own blocks with `bus_alloc_resource(SYS_RES_MEMORY)` at explicit ranges; the request travels up to `nexus` (`sys/dev/acpica/acpi.c:1490-1564`) **[R]**. Children use the same route: `rp1` fills a `resource_list` per child with absolute ranges and passes `bus_alloc_resource` on with `bus_generic_rl_alloc_resource`. No `rman` of its own: KIS, and the parent's `rman` already refuses overlaps.

## Children and resource ids

`rp1` creates one child per function module, by driver class name, so that a module that is not loaded leaves an unattached child and nothing else. The resource ids each child receives are fixed in [driver/include/rp1_bus.h](../driver/include/rp1_bus.h), the contract.

| Child | Memory rids | Phase |
| --- | --- | --- |
| `gpio` (`rp1gpio`) | 0-2 pin control banks 0-2, 3-5 RIO banks 0-2, 6-8 pads banks 0-2 | 3 |
| `pwm`, `uart`, `ig4iic`, `spi`, Ethernet | added in their phases | 5-7 |

A contract change raises `RP1_BUS_VERSION`. Every module states `MODULE_DEPEND(<module>, rp1, RP1_BUS_VERSION, RP1_BUS_VERSION, RP1_BUS_VERSION)`, so a module from another version refuses to load, and `rp1` cannot be unloaded while a child module is loaded.

## Clocks and resets

The clock framework has no way to unregister a clock domain (`sys/dev/clk/clk.c`) **[R]**, so a module that registers clocks with it could not be unloaded. `rp1` keeps the clock block to itself and exports plain functions (from phase 2: `rp1ClockEnable`, `rp1ClockDisable`, `rp1ClockRate`). Phase 1 does not map the clock block. The generator layout is known only for `clk_pwm1` **[M]**; for the others it is **[U]** ([clocks.md](clocks.md)), so phase 2 starts with a raw read-only dump of the block on the board and decodes nothing until that dump has been compared with the datasheet.

No reset block of RP1 is documented (the datasheet lists the block at `0x14000` and nothing in it) **[R]**. Resets stay out of the contract until a board read shows what the block holds.

## Interrupts

Settled in [interrupts.md](interrupts.md): the firmware leaves RP1 in INTx mode, and every enabled RP1 vector raises the one line `PINT` (GSIV 261), which the USB controllers share. From phase 4:

- `rp1` allocates `PINT` (mapped with `acpi_map_intr`) as a shareable resource and puts one filter on it.
- `rp1` implements `bus_setup_intr` and `bus_teardown_intr` for its children itself. A child's `SYS_RES_IRQ` rid 0 is the RP1 vector number (`RP1_INT_*` in the contract); `rp1` records the child's filter or handler, enables the vector in `MSIX_CFG` and calls the child from its own filter.
- `rp1` is **not** an INTRNG interrupt controller: `intr_pic_deregister()` panics in 15.1 (`sys/kern/subr_intr.c:874-878`) **[R]**, which would make the module impossible to unload.
- `rp1` never clears vectors 31 and 36: they belong to the USB controllers the firmware set up.

Phases 1 to 3 use no interrupt.

## Living with `rp1fan`

`rp1fan` maps its blocks with `pmap_mapdev_attr()` and allocates no bus resource, so the two modules never collide in an `rman`. Until phase 6:

- `rp1` never writes `clk_pwm1` (clock block `0x84`-`0x8c`, the registers the fan module writes **[M]**).
- `rp1gpio` serves bank 0 (GPIO 0-27, the 40-pin header). Banks 1 and 2 are mapped but read only, so the fan pin (GPIO 45 **[M]**) and GPIO 32, thought to be the Ethernet PHY reset **[U]** ([gpio.md](gpio.md)), stay as the firmware and `rp1fan` left them.
- Unloading any module of this repository leaves the fan running.

## Start and stop

| Start step | Mirrored stop step |
| --- | --- |
| `identify` adds `rp1` under `RP1B` | `detach` runs at unload; the device stays as an unattached child of the container (15.1 detaches, it does not delete: `sys/kern/subr_bus.c:781-835`) and is attached again at the next load |
| map system information, check the chip identifier | unmap |
| create the sysctls `chipid`, `base` in a context of their own | that context is freed first in `detach`; newbus would free the device's own context only after `detach` returns |
| add children, `bus_attach_children` | `bus_generic_detach`, `device_delete_children` |

Each stop step is safe after a start that failed half way: `attach` calls `detach` on every error path, and every stop step checks whether its start step happened.

## Locking

Phase 1 holds no lock: everything is read once at `attach`. From phase 2 an `MTX_DEF` mutex of `rp1` protects read-modify-write of clock control registers. `rp1gpio` holds its own mutex for pin control and pad registers; RIO output and direction use the chip's SET and CLR aliases and need no lock.

## Source layout

| Path | Holds |
| --- | --- |
| `driver/include/rp1_bus.h` | the contract: version, child names, resource ids, interrupt numbers |
| `driver/rp1/` | the bus module; `rp1_logic.c` holds the kernel-independent parts |
| `driver/rp1gpio/` | the GPIO module; `rp1gpio_logic.c` holds the kernel-independent parts |
| `tests/` | host tests of every `*_logic.c`, 98% line coverage per file at least |
| `tools/buildcheck.sh` | syntax check of the kernel files against FreeBSD 15.1 headers, without a FreeBSD host |
