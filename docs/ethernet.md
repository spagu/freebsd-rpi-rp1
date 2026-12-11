# Ethernet: the `rp1eth` module

How RP1's Ethernet MAC is driven on stock GENERIC 15.1 without a kernel rebuild. Marks as in [hardware.md](hardware.md): **[M]** measured, **[R]** read in the named source, **[U]** unverified with the check that settles it. `sys/...` is the FreeBSD releng/15.1 tree, `edk2:` the Pi 5 UEFI firmware tree, `DS` the RP1 Peripherals datasheet. Phase 5 has run on the board ("Board results").

## Result

`rp1eth` lets the kernel's own `cgem(4)` drive the MAC on the `cgem` child of `rp1` (memory rid 0 MAC at `0x100000`, rid 1 `eth_cfg` at `0x104000`, vector 6). It uses the OF-node workaround, option 1 of [freebsd.md](freebsd.md). No line of `cgem` is copied. The clean route, a FreeBSD patch, is described under "Upstream route" below.

## Why `cgem` does not attach by itself

- `cgem` registers only on `simplebus` (`sys/dev/cadence/if_cgem.c:2002`) and all its functions are static (`:1716-2006`) **[R]**.
- Its probe needs `ofw_bus_status_okay` and a match in its compatible table (`:1716-1726`). `ofw_bus_is_compatible` takes the string from the parent's `ofw_bus_get_compat`, but its length from `OF_getproplen(node, "compatible")` on the global Open Firmware layer (`sys/dev/ofw/ofw_bus_subr.c:265-280`) **[R]**. So a parent that only answers the `ofw_bus` methods is not enough: a node must exist in an installed OF tree.
- The table has no plain Cadence entry, only SoC ones (`if_cgem.c:105-113`) **[R]**.

## Design

`rp1eth` registers, on the `rp1` bus, a driver class named `cgem` whose base class is the kernel's `cgem` driver. It finds that driver at load in the `simplebus` device class (`devclass_get_drivers`, `sys/kern/subr_bus.c:1084`), sets it as base class and copies its softc size, before `DRIVER_MODULE` adds the class to `rp1` (the chained handler runs first, `subr_bus.c:5281-5290`) **[R]**. Every `cgem` method is inherited through kobj (MII access, link changes, ioctl paths); `rp1eth` has its own `probe` and wraps `attach` and `detach`, calling `cgem`'s through `kobj_lookup_method` on the base class (`sys/kern/subr_kobj.c:215`; the same call is used in `sys/dev/sdhci/sdhci.c:1007`) **[R]**. `miibus` attaches under it as under any `cgem` (`if_cgem.c:2003`), and the PHYs attach synchronously inside `cgem`'s attach (`sys/dev/mii/mii.c:524-529`) **[R]**.

The registration is `DRIVER_MODULE_ORDERED(..., SI_ORDER_ANY)`, so when both are loaded at boot `rp1eth` runs after `cgem`'s registration (`SI_ORDER_MIDDLE`); preloaded modules' SYSINITs are merged into the kernel's sorted list (`sys/kern/init_main.c:212`, `sys/kern/kern_linker.c:1839`) **[R]**. Without `cgem` in the kernel the module loads and its probe declines.

### What `rp1` gained

One additive change, in a new file `driver/rp1/rp1_ofw.c`: `rp1` answers the `ofw_bus` methods (`get_devinfo` plus the generic `get_compat`, `get_model`, `get_name`, `get_node`, `get_type`), and exports `rp1OfwSetDevinfo(child, obd)` (declared in `rp1_bus.h`). For every child no module has lent a devinfo, `get_node` stays -1 and the others NULL, exactly as without the methods, so `ofw_pwmbus`, `ofw_gpiobus` and the other OF front ends keep declining (`sys/dev/pwm/ofw_pwmbus.c:107`) **[R]**. `rp1` keeps only a pointer; there is one RP1, so one lent devinfo at a time.

### Rejected: `devclass_set_parent(rp1 -> simplebus)`

That makes every `simplebus` driver a candidate for every `rp1` child (`device_probe_child` walks the parent chain, `subr_bus.c:1697`; drivers are filtered only by the child's class name, `:1649-1655`) **[R]**: the FDT drivers named `gpio`, `uart` or `spi` would probe `rp1gpio`'s, `rp1uart`'s and `rp1spi`'s children, and `ofw_bus_status_okay` passes on a NULL devinfo (`ofw_bus_subr.c:189-197`). Their compatible checks would most likely decline, but that is a property of dozens of drivers, not of this project. The parent link is also global and not counted, so an unload would have to know nobody else set it. Registering one class on `rp1` touches nothing else and `devclass_delete_driver` undoes it (`subr_bus.c:853-886`).

## The Open Firmware tree

Does FreeBSD see a firmware device tree in an ACPI boot? The kernel installs a tree only if the loader passed one (`sys/arm64/arm64/machdep.c:609-639`, the only `OF_init` caller on arm64) **[R]**, and keeps ACPI as bus method when both exist (`:684-688`). The Pi 5 firmware installs a device tree only in system table mode "Device Tree" or "Both"; the default is ACPI (`edk2:Platform/RaspberryPi/RPi5/RPi5.dsc:484-488`, `edk2:Platform/RaspberryPi/Drivers/FdtDxe/FdtDxe.c:458-462`) **[R]**. The loader adds no blob of its own in ACPI mode: `sysctl -N hw.fdt.dtb` finds nothing on the board **[M]** (registered only when a tree was installed at boot, `sys/dev/ofw/ofw_fdt.c:127,150`). Even in mode "Both" the firmware's tree has no node `cgem` would match, so it is no help.

So `rp1eth` builds its own blob (`rp1eth_fdt.c`, 164 bytes): an unnamed root with one node `ethernet`, `compatible = "cdns,zynqmp-gem"` and `phy-mode` (default `rgmii-id`). No `reg`, `interrupts` or `clocks`: `cgem` takes memory rid 0 and IRQ rid 0 as bus resources from `rp1` (`if_cgem.c:1795-1807`) **[R]**. The compatible picks `HWQUIRK_NEEDNULLQS` only, which parks the extra priority queues `DESIGN_CFG6` reports and does nothing when there are none (`if_cgem.c:383-401`) **[R]**; `DESIGN_CFG6` reads `0x08820000` with nothing attached: bits 1 to 15 are 0, so RP1's GEM has queue 0 only and `cgem_null_qs` returns without writing **[M]**; bit 23 (64-bit addressing) is set **[M]**. The blob passes `fdt_check_header`, `fdt_path_offset` and `fdt_node_check_compatible` of `sys/contrib/libfdt` on the host **[M]** (host only).

The tree is lent only around `cgem`'s attach, under the bus topology lock:

| Route | When | Lend | Take back |
| --- | --- | --- | --- |
| FRESH | no tree in use (`OF_peer(0) == 0`) | `OF_install(OFW_FDT)`, `OF_init(blob)` | `OF_install(NULL)`, the documented uninstall (`sys/dev/ofw/openfirm.c:212-215`) |
| SWAP | the loader's tree is in use | `OF_init(blob)` | `OF_init` of the loader's blob, found as `try_load_dtb` finds it (`MODINFOMD_DTBP` in the preload metadata) |
| NODTB | a tree is in use, no loader blob | refuse, `ENXIO` | - |
| KASSERT | `debug.kassert` exists | refuse, `EOPNOTSUPP` | - |

Consequences, each **[R]**:

- `OF_init` after boot violates `KASSERT(kobj_mutex_inited == 0)` in `kobj_class_compile_static` and `kobj_init_static` (`sys/kern/subr_kobj.c:166,320`). GENERIC on a release branch has no `INVARIANTS` (`sys/arm64/conf/GENERIC` includes no `std.debug`), so the assertion is compiled out; a kernel with KASSERT support registers `debug.kassert` (`sys/kern/kern_shutdown.c:724-747`) and `rp1eth` refuses there.
- On the FRESH route the first compile assigns the `ofw_if` method ids without the kobj lock (`subr_kobj.c:112-115`). A concurrent first compile of another class could take the same id; `kldload` is serialised, so only a class compiled outside a load could race.
- `OF_init` also counts a reference on the OF class each time (`subr_kobj.c:172`); a counter only, nothing is allocated.
- During the window every `OF_*` caller sees the lent tree. Newbus is held by the topology lock; the remaining reader in an ACPI boot is `/dev/openfirm` (`sys/dev/ofw/openfirmio.c:285`, root only). On the SWAP route a phandle someone took from the loader's tree is meaningless during the window. The `xref` list built at boot (`openfirm.c:145-152`) still holds loader-tree entries; the lent node has no `phandle`, so it is never looked up.
- `ofw_fdt_init` copies `model`, `compatible` and `serial-number` of the root only when present (`ofw_fdt.c:153-205`); the lent root has none, so `hw.fdt.*` keeps the loader's values.
- After FRESH, `ofw_fdt.c`'s private `fdtp` still points at the blob in `rp1eth.ko` (`ofw_fdt.c:109,164`). With no OF implementation installed nothing reads it; it dangles after `kldunload`.
- `cgem`, `miibus` and the PHY drivers read OF only in probe and attach (`if_cgem.c:1719-1792`, `sys/dev/mii/mii_fdt.c:183-216`). A PHY driver module loaded later finds `get_node` = -1 and takes its non-OF path or declines; `devctl detach cgem0; devctl attach cgem0` runs `rp1eth`'s attach again and lends the tree again.
- `cgem` asks for clocks by name and finds none (`sys/dev/clk/clk.c:1554-1563`); it prints "could not retrieve pclk/hclk" and goes on (`if_cgem.c:1753-1766`). Without clocks it does not retune the transmit clock on a speed change (`:1474-1506`); RP1 does that itself (below).

## The `eth_cfg` wrapper

Registers **[R]** (DS Tables 133-144); `eth_cfg` has SET and CLR aliases (DS Table 132, section 2.4). `rp1eth` maps rid 1, prints CONTROL, STATUS, CLKGEN and INTE as found, and changes only:

| Register | Bit | Reset | `rp1eth` | Why |
| --- | --- | --- | --- | --- |
| CONTROL | 4 `MEM_PD` | 0 | cleared if set | memory power down; the packet buffers are needed |
| CLKGEN | 6 `KILL` | 0 | cleared if set, before `ENABLE` | an asynchronous stop of the RGMII transmit clock |
| CLKGEN | 7 `ENABLE` | 1 | set if clear | the transmit clock must run |
| CLKGEN | 9 `TXCLKDELEN` | 0 | only with `hw.rp1eth.txclkdelay` 0 or 1 | transmit clock delay; who adds the RGMII delays is **[U]** |
| INTE | 0 `ETHERNET` | 0 | set if clear | "Top-level IP interrupt" (Table 142) |

CLKGEN speed comes from the MAC unless `SPEED_OVERRIDE_EN` is set (Table 139), so the transmit clock follows the link speed without `cgem`'s clock calls; `rp1eth` leaves the override as found. Whether RP1 vector 6 is the wrapper's INTS output (so INTE bit 0 is required) or the MAC's line directly is **[U]**: the datasheet does not say; the wrapper's INTR/INTE/INTS layout is the one RP1 blocks use for their interrupt output (PWM, IO_BANK). Setting it is harmless in the other case. Detach writes the exact inverse through the same aliases, `ENABLE` before `KILL`.

## Clocks, MAC address, PHY, DMA

- **Clocks.** Which `clocks_main` generator feeds the MAC's bus and time-stamp clocks is **[U]** ([clocks.md](clocks.md)); the contract has no clock id for them, so `rp1eth` enables none and relies on the firmware having left them running. Check: `sysctl dev.rp1.0.clock` with the link up.
- **MAC address.** Nothing before the OS writes `SPEC_ADDR` **[M]**: the first attach after boot prints "no mac address found" and uses a random address, which stays in `SPEC_ADDR`, so later attaches in the same boot find it again. `cgem` takes the first non-zero `SPEC_ADDR` pair, otherwise a random `62:73:64:xx:xx:xx` (`if_cgem.c:244-290`) **[R]**. Without help the address changes at every boot. Sources of the board's own address, checked on the board: the ACPI tables (`acpidump -dt`) have no Ethernet or mailbox device and no address; SMBIOS (the `smbios.*` kenv values) carries the board serial but no MAC; no UEFI variable holds one (`efivar -l`); the loader passes no device tree, all **[M]**. The firmware gets the address from the VideoCore mailbox (`edk2:Platform/RaspberryPi/Drivers/RpiFirmwareDxe/RpiFirmwareDxe.c:322-356`) but hands it on only in a device tree and only for Pi models before 5 (`FdtDxe.c:520-534`) **[R]**. `rp1eth` asks the mailbox itself when `hw.rp1eth.mailbox=1` (below). First choice is the loader tunable `hw.rp1eth.ether`: when it is valid, `rp1eth` writes it to `SPEC_ADDR` (GEM offsets `0x088` and `0x08c`, `if_cgem_hw.h:209-210`) before `cgem`'s attach, and `cgem` uses it (`if_cgem.c:249-262`) **[R]**. On the board `cgem0` came up with the tunable's address in 5 of 5 unload and load cycles; detach wrote back the pair it found and printed it, read back from the register, equal to the pair found at attach 5 of 5 **[M]**. A too short value, one with `-` as separator, the all-zero address and a multicast address were each ignored with a console message, and `cgem` kept the address `SPEC_ADDR` held; unsetting the tunable and reloading gave the old behaviour **[M]**. In a second run the tunable's address showed on `cgem0` with `status: no carrier` and zero packets **[M]**. Link and DHCP with the tunable's address are **[U]**: the port had no carrier during either run; check: `kenv hw.rp1eth.ether=...`, `kldload rp1eth`, `ifconfig cgem0 up`, then a lease on that address. `ifconfig_cgem0="ether xx:xx:xx:xx:xx:xx ..."` still works on top; `cgem_init` writes the interface address to `SPEC_ADDR` (`if_cgem.c:1128-1130`) **[R]**.
- **The board's address from the firmware mailbox.** With the loader tunable `hw.rp1eth.mailbox=1` and no valid `hw.rp1eth.ether`, `rp1eth` asks the VideoCore firmware for the board's MAC address at attach, before `cgem` attaches, and writes it into `SPEC_ADDR` the same way as the tunable's address **[R]** (`rp1eth_mac.c`, `rp1eth_mbox.c`). The request is property tag `0x00010003` on mailbox channel 8 **[R]**.
  - Registers: the mailbox block at CPU physical `0x107c013880`; READ `0x00`, STATUS `0x18` (bit 31 full, bit 30 empty), WRITE `0x20` **[R]** (`sys/arm/broadcom/bcm2835/bcm2835_mbox.c`; the freebsd-rpi-soc project, whose `rpifreq` uses the same block on this board). `rp1eth` maps only the 4 KiB page holding the block, for the length of one exchange, and writes no register other than WRITE **[R]**.
  - Message buffer: 32 bytes from `contigmalloc`, 16-byte aligned, in the first GiB of CPU memory, handed over at bus address `0xc0000000` plus the physical address, as `rpifreq` does **[R]**. The cache is written back before and invalidated after the exchange **[R]**. Each wait on the mailbox gives up after 200000 status reads 1 us apart **[R]**.
  - Guards: the exchange runs only when `smbios.system.product` is "Raspberry Pi 5 Model B" and no `rpifreq` or `mbox` device is attached, and these checks come before anything is mapped or allocated **[R]**. The clients share no lock, which is why `rp1eth` stands back when another one is there. When the reply does not come back, the buffer is kept until detach **[R]**. The client is private to `rp1eth` and duplicates `rpifreq`'s; it goes once that project exports an interface.
  - On the Pi 5: the firmware answers with the board's address, unicast and globally administered, prefix `2c:cf:67`. The same address came back on 6 of 6 loads, with no error line **[M]**. With `hw.rp1eth.ether` also set, the tunable wins and the mailbox is not asked **[M]**. Every unload put `SPEC_ADDR` back as found; that can be a random address `cgem` wrote at an earlier load in the same boot **[M]**.
  - **[U]** The mailbox path while `rpifreq` is attached: `rp1eth` refuses by design and was not run with `rpifreq` loaded. Check: load `rpifreq`, then `rp1eth` with the tunable; expect "another mailbox client is attached" and `cgem`'s own address.
  - **[U]** Whether the UEFI firmware's runtime services use the mailbox after the OS has started. Check: the edk2 platform sources for a runtime mailbox driver.
- **PHY.** `cgem` probes every MDIO address (`MII_PHY_ANY`, `if_cgem.c:1841-1843`). On the Pi 5 it finds a Broadcom BCM54213PE (OUI `0x18c086`, model `0xa`, rev 2) at address 1, driven by `brgphy(4)` **[M]**. Its reset is RP1 GPIO32, active low **[M]** ([gpio.md](gpio.md)): the firmware leaves the pin undriven with a pull-down, so the PHY stays in reset and no PHY answers. `rp1eth` therefore depends on `rp1gpio` and, before `cgem`'s attach, drives GPIO32 low for 10 ms and high, then waits 150 ms (`rp1gpioPinOut()`, `rp1eth_cfg.c`); the times are not from a datasheet **[U]** and work 20 of 20 times **[M]**. Detach drives it low again after `cgem`'s detach; `rp1gpio`'s own detach later puts the pin back as the firmware left it. Without an attached `rp1gpio` the PHY stays in reset; `cgem` attaches without media and `rp1eth` says so. MDIO at `cgem`'s fixed MDC divider of 48 works with this PHY **[M]**.
- **DMA.** `cgem` uses `bus_get_dma_tag`, which `rp1` passes up unchanged. RP1's masters see host memory at the same address through its direct-mapped PCIe outbound space (DS Table 1, `0x00_0000_0000`, 512 GiB) and the firmware's inbound window maps PCIe 0 to CPU 0 for 64 GiB **[R]** ([hardware.md](hardware.md)), so CPU physical addresses are DMA addresses for all Pi 5 memory **[U]** until a transfer is checked.

## Start and stop

| Start (`attach`) | Mirrored stop |
| --- | --- |
| tunables read, `phy_mode` checked | - |
| map `eth_cfg` (rid 1), apply the plan | `detach` and every failed attach: inverse plan, release rid 1 |
| PHY out of reset: GPIO32 low, high, wait (through `rp1gpio`) | GPIO32 low, after `cgem`'s detach or a failed attach |
| `hw.rp1eth.ether`, else the mailbox's address with `hw.rp1eth.mailbox=1`, into `SPEC_ADDR` (rid 0 mapped briefly) | the pair as found, after `cgem`'s detach or a failed attach |
| lend OF tree and devinfo | taken back right after `cgem`'s attach, success or not |
| `cgem`'s attach (MAC, `miibus`, PHY, interrupt) | `cgem`'s detach, first in `detach`; its error stops the unload |

At `kldunload`, `devclass_delete_driver` detaches `cgem0` through `rp1eth`'s detach (`subr_bus.c:853-886`). `rp1` cannot unload first (`MODULE_DEPEND`).

## Tunables

| Name | Default | Meaning |
| --- | --- | --- |
| `hw.rp1eth.phy_mode` | `rgmii-id` | `phy-mode` of the node: `rgmii`, `rgmii-id`, `rgmii-rxid`, `rgmii-txid`; `cgem` acts only on SGMII, some PHY drivers read it through `mii_fdt` |
| `hw.rp1eth.txclkdelay` | -1 | CLKGEN `TXCLKDELEN`: -1 as found, 0 off, 1 on |
| `hw.rp1eth.ether` | unset | MAC address `xx:xx:xx:xx:xx:xx` (two hex digits per group, either case). Any other form, the all-zero address and multicast addresses are ignored with a message, and `cgem` then picks the address as without the tunable |
| `hw.rp1eth.mailbox` | 0 | 1: when `hw.rp1eth.ether` is unset or invalid, ask the VideoCore firmware mailbox for the board's MAC address. Only on a "Raspberry Pi 5 Model B" and only while no `rpifreq` or `mbox` device is attached; otherwise, and on any error, a console line says why and `cgem` picks the address as without the tunable |

## Upstream route

Option 2 of [freebsd.md](freebsd.md): split `if_cgem.c` into a core with exported `cgem_attach_common`/`cgem_detach_common` and front ends (`if_cgem_fdt.c` as today; others from a bus without OF), the way `ig4` and `dwc` are split. A front end in `rp1eth` would then pass the quirks, the PHY connection type and an optional MAC address directly, and the OF borrowing, `rp1_ofw.c` and `rp1OfwSetDevinfo` would go. It needs a change to the base system and review there; until it is in a release, this module is the route.

## Board test

Order: `rp1`, then `rp1eth`; fan module loaded throughout.

1. `kldload rp1eth`; dmesg shows the `eth_cfg` line, `cgem0` and a PHY on `miibus0`. Record the four register values and the PHY id (`devinfo -rv`).
2. Link: `ifconfig cgem0 up`; media and `STATUS` agree at 1000, 100 and 10 Mbit (force with `ifconfig cgem0 media`).
3. Address from DHCP; transfer a file of at least 100 MiB both ways and compare SHA-256: 2 of 2.
4. `sysctl dev.rp1.0.intr` counter of vector 6 rises with traffic; if not, repeat with INTE bit 0 noted from step 1.
5. 20 of 20 `kldunload rp1eth; kldload rp1eth` cycles with a DHCP lease each time; after each unload `eth_cfg` reads as in step 1 and the fan keeps running.

## Board results

Phase 5 on the Pi 5 (8 GiB), 15.1-RELEASE GENERIC, `rp1fan` running, cable to a 1000BASE-T switch. All **[M]**.

- GENERIC 15.1 arm64 has `cgem` built in (`kldload if_cgem` says so) and no KASSERT support (`debug.kassert` absent), so the FRESH route is taken (`hw.fdt.dtb` absent: no loader tree in ACPI mode).
- Attach: `eth_cfg CONTROL 0 STATUS 0 CLKGEN 0x80 INTE 0x1` as the firmware leaves it, so the plan writes nothing; `cgem` reports no pclk/hclk, as expected.
- Before the PHY reset was driven: no PHY on MDIO. With GPIO32 high: `brgphy0: <BCM54213PE 1000BASE-T media interface> PHY 1`, media 10/100/1000.
- Link `1000baseT <full-duplex>` within seconds of `ifconfig cgem0 up`; DHCP lease; 3 of 3 pings to the router.
- 100 MiB of random data, with a host route that puts the traffic on `cgem0` both ways: board to host 1.2 s, host to board 1.1 s into memory (14 s into a file on the SD card), SHA-256 equal 2 of 2; `cgem0` counted about 110 MB in each direction, the Wi-Fi interface almost nothing. 9299 `_txfull` events, no overruns or receive errors.
- Vector 6: 194 interrupts after link and DHCP, 99297 after the transfers.
- 20 of 20 `kldunload rp1eth; kldload rp1eth` cycles, each with link at 1000 Mbit/s and a DHCP lease; after each unload GPIO32 reads 0 and the next attach finds `eth_cfg` as above; fan above 5900 RPM throughout; no panic.

## Open points

| Point | Check |
| --- | --- |
| vector 6 needs INTE bit 0 | the firmware leaves INTE at 1, so never cleared; clear it once and watch the count |
| RGMII delays | defaults (`rgmii-id`, `txclkdelay` as found) carry 1000BASE-T both ways; other combinations not tried |
| MAC clocks: which generator | `dev.rp1.0.clock` dump with the link up and down |
| DMA above 4 GiB | the transfer passed on an 8 GiB board; that a buffer sat above 4 GiB is not shown |
| link and DHCP with the address of `hw.rp1eth.ether` | no carrier during the tunable run; repeat with the cable in |
| mailbox request while `rpifreq` is attached | refused by design, not run; load `rpifreq`, then `rp1eth` with `hw.rp1eth.mailbox=1` |
| private mailbox client in `rp1eth` | replace by an interface exported from the freebsd-rpi-soc project once it has one |
| reset timing of the PHY | shorter times, or the PHY's datasheet |
