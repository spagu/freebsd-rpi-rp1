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
| `0x018000`-`0x01bfff` | `rp1` itself: `clocks_main` (phase 2); read; a generator a child asks for is enabled (bit 11) or, through `rp1ClockStart`, programmed from the crystal and restored afterwards; PLLs and `clocks_video` are not mapped |
| `0x108000`-`0x10bfff` | `rp1` itself: PCIe configuration block with the vector registers `MSIX_CFG` and `INTSTATL/H` (phase 4) |
| `0x200000`-`0x3fffff` | the USB controllers, held by `xhci0` and `xhci1`; never allocated by this project |
| any other block | a child module, through its resource list |

`rp1` allocates its own blocks with `bus_alloc_resource(SYS_RES_MEMORY)` at explicit ranges; the request travels up to `nexus` (`sys/dev/acpica/acpi.c:1490-1564`) **[R]**. Children's memory uses the same route: `rp1` fills a `resource_list` per child with absolute ranges and passes `bus_alloc_resource` on with `bus_generic_rl_alloc_resource`; the parent's `rman` refuses overlaps. Interrupts are different: a child's `SYS_RES_IRQ` is an RP1 vector, not a GIC line, so `rp1` keeps an `rman` of its own for vectors 0 to 60 (`driver/rp1/rp1_res.c`), one owner per vector, and activating a vector only marks it active.

## The contract, version 3

[driver/include/rp1_bus.h](../driver/include/rp1_bus.h) is the contract; `RP1_BUS_VERSION` is 3 (2 plus `rp1ClockStart` and `rp1OfwSetDevinfo`). Every module states `MODULE_DEPEND(<module>, rp1, RP1_BUS_VERSION, RP1_BUS_VERSION, RP1_BUS_VERSION)`, so a module from another version refuses to load, and `rp1` cannot be unloaded while a child module is loaded.

### Children

`rp1` creates one child per function block from the table in `driver/rp1/rp1_child_logic.c`. The host test checks the table: every slot inside the window, off the USB controllers and off `rp1`'s own blocks, no slot twice, every vector usable and used once. A child is named after the driver class the FreeBSD bus above the controller attaches to, so a function module names its `driver_t` that way and registers it with `DRIVER_MODULE(<module>, rp1, ...)`. A block whose module is not loaded leaves an unattached child and nothing else.

| Child class | Instances (`RP1_IVAR_UNIT`) | Memory rids | Vector (`SYS_RES_IRQ` rid 0) | Module |
| --- | --- | --- | --- | --- |
| `gpio` | 0 | 0-2 pin control banks 0-2, 3-5 RIO banks 0-2, 6-8 pads banks 0-2 | 0 (bank 0 only) | `rp1gpio` |
| `cgem` | 0 | 0 MAC (`0x100000`), 1 `eth_cfg` (`0x104000`) | 6 | `rp1eth` |
| `pwm` | 0 (`0x098000`); 1 (`0x09c000`) only with `hw.rp1.pwm1=1` | 0 | 5; 41 | `rp1pwm` |
| `ig4iic` | 0-6 (`0x070000` + n slots) | 0 | 7 + n | `rp1iic` |
| `spi` | 0-7 (`0x050000` + n slots), 8 (`0x04c000`); 4 and 7 are slaves | 0 | 19-24 for 0-5, 54-56 for 6-8 | `rp1spi` |
| `uart` | 0-5 (`0x030000` + n slots) | 0 | 25 for 0, 42-46 for 1-5 | `rp1uart` |

Offsets **[R]** (RP1 datasheet, Table 2), vectors **[R]** (`Rp1.h:115-175`). Every memory resource is one 16 KiB slot, aliases included. The class names follow the FreeBSD buses above **[R]**: `gpiobus` attaches to `gpio`, `pwmbus` to `pwm` (`sys/dev/pwm/pwmbus.c:269`), `spibus` to `spi` (`sys/dev/spibus/spibus.c:275`), `iicbus` to `ig4iic` (`sys/dev/ichiic/ig4_iic.c:1216`), `miibus` to `cgem` (`sys/dev/cadence/if_cgem.c:2003`), and `uart(4)` front ends are all `uart` (`sys/dev/uart/uart_bus_acpi.c:108`).

The newbus unit of a child does not say which block it is (`uart0` may be another port), so `rp1` answers the ivar `RP1_IVAR_UNIT` with the instance; `rp1GetUnit(dev)` in the contract reads it. `PWM1` is shared with `rp1fan`: its child exists only with the loader tunable `hw.rp1.pwm1=1` (default 0). The Ethernet pads block `0x0fc000` is not handed out (no register list, [hardware.md](hardware.md)).

### Interrupts for children

A child allocates `SYS_RES_IRQ` rid 0 (`RP1_RID_IRQ`) and calls `bus_setup_intr` with a filter, an ithread handler or both, as on any bus. `bus_describe_intr` works; `bus_bind_intr`, `bus_suspend_intr` and `bus_resume_intr` return `EOPNOTSUPP`, because they would act on the GIC line the USB controllers share. `bus_setup_intr` returns `ENXIO` when `rp1` has no interrupt line (no `PINT`). How `rp1` runs the handlers: [interrupts.md](interrupts.md), "What rp1 does".

### Clocks

```c
int	rp1ClockRate(device_t child, u_int clock, uint64_t *hz);
int	rp1ClockEnable(device_t child, u_int clock);
int	rp1ClockDisable(device_t child, u_int clock);
```

`child` is the caller's own device; `clock` is `RP1_CLK_SYS`, `RP1_CLK_UART`, `RP1_CLK_PWM0` or `RP1_CLK_PWM1`. Errors: `EINVAL` (not a child of `rp1`, unknown id, disable without enable; for `clk_pwm1` with `hw.rp1.pwm1=1` a disable always returns 0 and writes nothing), `ENOENT` (no generator known for the id), `ENXIO` (rate not decodable: unknown source or divider 0), `EPERM` (`clk_sys`, generators 0 to 2, and `clk_pwm1` unless `hw.rp1.pwm1=1`), `EBUSY` (start of a generator that runs with other words, or that may run without an enable bit). Enable and disable count users per generator; the last disable stops a generator only if `rp1` started it. `rp1ClockStart(child, clock, hz)` (added in phase 6; contract 3) sets a stopped generator to hz from the crystal and starts it; for every clock but `clk_pwm1` the start counts a user and the last `rp1ClockDisable` restores the generator's previous words; `rp1pwm` uses it for `clk_pwm1` and `clk_pwm0` ([clocks.md](clocks.md), [pwm.md](pwm.md)). `RP1_CLK_PWM1` (7), `RP1_CLK_UART` (4) and `RP1_CLK_PWM0` (6) have a generator by default **[M]**; `RP1_CLK_SYS` has none until the board identifies it ([clocks.md](clocks.md)). Until then a child that gets `ENOENT` or `ENXIO` uses the datasheet's typical rate and says so in its attach message.

These are plain functions exported by `rp1.ko`, not a kobj interface (`rp1_if.m`). The kernel linker resolves a module's undefined symbols against the modules it depends on, which `MODULE_DEPEND` on `rp1` already makes every child do. A kobj interface would add a generated `rp1_if.c` and `rp1_if.h` to every module's build; its only gain, a bus in between overriding the method, does not exist here, because every caller is a direct child of `rp1`. Interrupts and the instance number use standard bus methods, which need no new interface either.

### Resets

None. No reset register of RP1 is documented (the datasheet lists the block at `0x14000` and nothing in it) **[R]**, so the contract has no reset call; one is added, with a version bump, once a board read shows what the block holds ([clocks.md](clocks.md)).

## Clocks and resets

The clock framework has no way to unregister a clock domain (`sys/dev/clk/clk.c`) **[R]**, so a module that registers clocks with it could not be unloaded. `rp1` keeps the clock block to itself and exports `rp1ClockRate`, `rp1ClockEnable` and `rp1ClockDisable` (above). The generator layout is **[M]** for `clk_pwm1` (7), `clk_uart` (4) and `clk_pwm0` (6); for the others it is **[U]** ([clocks.md](clocks.md)). `rp1` publishes every generator raw and decoded under `dev.rp1.0.clock` and maps those three clock ids by default; `RP1_CLK_SYS` stays unmapped.

## Interrupts

Settled in [interrupts.md](interrupts.md): the firmware leaves RP1 in INTx mode, and every enabled RP1 vector raises the one line `PINT` (GSIV 261), which the USB controllers share. From phase 4:

- `rp1` reads `PINT` from `\_SB_.RP1B`, maps it with `acpi_map_intr`, allocates it `RF_SHAREABLE` and puts one filter on it.
- `rp1` implements `bus_setup_intr` and `bus_teardown_intr` for its children itself. A child's `SYS_RES_IRQ` rid 0 is the RP1 vector number (`RP1_INT_*` in the contract); `rp1` gives each vector in use an `intr_event` of its own, enables the vector in `MSIX_CFG` once the child's handler is in place, and dispatches to that event from its filter.
- `rp1` is **not** an INTRNG interrupt controller: `intr_pic_deregister()` panics in 15.1 (`sys/kern/subr_intr.c:874-878`) **[R]**, which would make the module impossible to unload.
- `rp1` never clears vectors 31 and 36: they belong to the USB controllers the firmware set up.

Without `PINT`, `rp1` still attaches; children then get `ENXIO` from `bus_setup_intr` and may poll.

## Living with `rp1fan`

`rp1fan` maps its blocks with `pmap_mapdev_attr()` and allocates no bus resource, so the two modules never collide in an `rman`. Until phase 6:

- `rp1` never writes `clk_pwm1` (clock block `0x84`-`0x8c`, the registers the fan module writes **[M]**).
- `rp1gpio` serves all 54 pins through `gpio(4)`: bank 0 (GPIO 0-27, the 40-pin header) and banks 1 and 2 (GPIO 28-53). The fan pin (GPIO 45 **[M]**) is refused with `EPERM` and never written or restored, because `rp1fan` drives it. Pin function and edge counting cover bank 0 only. GPIO 32 is the Ethernet PHY reset **[M]** ([gpio.md](gpio.md)); `rp1eth` drives it through `rp1gpioPinOut()`, and it is writable like the other pins ([gpio.md](gpio.md)).
- Unloading any module of this repository leaves the fan running.

Phase 1 on the board **[M]**: `rp1` built from commit `f1c68d1` on the Pi 5 (FreeBSD 15.1 GENERIC), loaded and unloaded 20 of 20 times with `rp1fan` loaded and the fan held at speed 125 of 255. Every cycle: `kldload` 0, `dev.rp1.0.chipid` = `0x20001927`, `kldunload` 0, the module gone from `kldstat`, the fan's tachometer at 5638 to 6101 RPM three seconds after the unload, `hw.rp1fan.invalid_reads` 0. `dmesg` has exactly three lines per cycle (attach, `chip 0x20001927, window at 0x1f00000000`, `detached`). A `rp1peek` dump before and after the 20 cycles differs in one place only: bit 11 of the bank 2 RIO input words (`0x0e8008`, `0x0e800c`), the level of GPIO45, the fan's PWM output, which `rp1peek` samples at a random point of the PWM period. That the flip comes from the PWM and not from `rp1` is inferred, not measured: `rp1` writes nothing in the RIO blocks. `rp1peek` itself loads, dumps and unloads cleanly.

## Start and stop

| Start step | Mirrored stop step |
| --- | --- |
| `identify` adds `rp1` under `RP1B` | `detach` runs at unload; the device stays as an unattached child of the container (15.1 detaches, it does not delete: `sys/kern/subr_bus.c:781-835`) and is attached again at the next load |
| map system information, check the chip identifier | unmap |
| clocks: mutex, clock-id map from tunables, map `clocks_main` | stop every generator `rp1` started that a child left running; unmap; destroy the mutex |
| interrupts: locks, vector `rman`, map the PCIe block, map `PINT`, allocate it, set up the filter | switch off every vector still enabled, tear down the filter, release `PINT`, `intr_unmap_irq`, destroy each vector's `intr_event`, unmap, `rman_fini`, destroy the locks |
| create the sysctls `chipid`, `base`, `clock.*`, `intr.*` in a context of their own | that context is freed first in `detach`, before the blocks the sysctls read are unmapped |
| add children, `bus_attach_children` | `bus_generic_detach`: children detach (tearing down their handlers, releasing vectors, dropping clock users), then `device_delete_children` |
| a child's `bus_setup_intr`: `intr_event` (first time), handler, then `MSIX_CFG` ENABLE through the SET alias | `bus_teardown_intr`: ENABLE cleared through the CLR alias and the filter drained first, then the handler removed; ENABLE set again if the child has handlers left on the vector |

Each stop step is safe after a start that failed half way: `attach` calls `detach` on every error path, and every stop step checks whether its start step happened. A failure to set up `PINT` is not an attach failure: only that part is undone. Vectors 31 and 36 are never in `rp1`'s enabled mask, so no stop step clears them.

## Locking

- `clkMtx` (`MTX_DEF`): the use counts of the generators. The enable bit is written through the clock block's SET and CLR aliases, so no register read-modify-write is needed.
- `intrLock` (`sx`): `bus_setup_intr` and `bus_teardown_intr`, which create events and sleep while a handler drains.
- `intrSpin` (`MTX_SPIN`): the mask of enabled vectors and the ENABLE writes, so that the hook that unmasks a vector after a child's ithread cannot enable a vector that teardown has just switched off.
- The filter takes no lock: it reads the enabled mask with acquire semantics, and an `intr_event` lives from the first setup of its vector until `rp1`'s detach, after the filter is gone. Each run of the filter counts itself in one of two generations before it reads the mask; `bus_teardown_intr` switches the vector off, then waits until no run of the older generation is left (`rp1IntrBarrier`, the pattern of `intr_event_barrier` in `sys/kern/kern_intr.c`) before it removes the handler. Without that wait a run that read the mask just before could still walk the event's handler list while the event's ithread unlinks and frees an ithread handler, which `intr_event_remove_handler` does without a barrier of its own (`sys/kern/kern_intr.c:896-907`) **[R]**.
- `rp1gpio` holds its own mutex for pin control and pad registers; RIO output and direction, and the edge latch reset in its interrupt filter, use the chip's SET and CLR aliases and need no lock.

## Source layout

| Path | Holds |
| --- | --- |
| `driver/include/rp1_bus.h` | the contract: version, child names, resource ids, interrupt numbers, clock ids, exported functions |
| `driver/rp1/` | the bus module: `rp1.c` device methods, `rp1_clk.c` clocks, `rp1_intr.c` interrupt line and filter, `rp1_intr_child.c` child handlers, `rp1_res.c` vector resources, `rp1_child.c` children, `rp1_sysctl.c` sysctls, `rp1_ofw.c` the Open Firmware devinfo `rp1eth` lends for `cgem` ([ethernet.md](ethernet.md)); kernel-independent parts in `rp1_logic.c`, `rp1_clk_logic.c`, `rp1_intr_logic.c`, `rp1_child_logic.c` |
| `driver/rp1gpio/` | the GPIO module; `rp1gpio_logic.c` holds the kernel-independent parts |
| `tests/` | host tests of every `*_logic.c`, 98% line coverage per file at least |
| `tools/buildcheck.sh` | syntax check of the kernel files against FreeBSD 15.1 headers, without a FreeBSD host |
