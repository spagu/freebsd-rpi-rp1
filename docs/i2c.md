# I2C (rp1iic)

`rp1iic` attaches the stock `ig4iic` core (`sys/dev/ichiic/ig4_iic.c`) to the seven I2C children of `rp1`. Marks and source names as in [hardware.md](hardware.md). Attach, scans, writes and reads with a device have run on the board at 100 and 400 kHz ("Board results"); the SCL period itself is not timed.

## Facts

| Fact | Mark and source |
| --- | --- |
| Seven instances of Synopsys DW_apb_i2c v2.02, master by default, standard, fast and fast-plus mode, 32-entry FIFOs, one interrupt each, all on `clk_sys` | **[R]** RP1 datasheet, section 3.5 |
| Blocks at `0x070000 + n * 0x4000`, vectors 7 to 13 | **[R]** RP1 datasheet Table 51, `edk2:Rp1.h`; [interrupts.md](interrupts.md) |
| Four instances reach bank 0 (I2C0 to I2C3) | **[R]** RP1 datasheet, section 3.5 and [gpio.md](gpio.md) |
| `clk_sys` is "typically 200MHz" | **[R]** RP1 datasheet, section 2.5.2; on the board 200 MHz **[M]** ([clocks.md](clocks.md)) |
| The register layout is the DesignWare one `ig4_reg.h` has (`IC_CON` 0, `SS_SCL_HCNT` `0x14`, `IC_ENABLE` `0x6c`, `IC_ENABLE_STATUS` `0x9c`, `COMP_VER` `0xf8`); the RP1 datasheet lists no register table of the block | **[M]** for the identification words: before any attach all seven blocks read `COMP_PARAM1` (`0xf4`) `0x001f1fea`, `COMP_VER` (`0xf8`) `0x3230322a` ("202*", v2.02) and `COMP_TYPE` (`0xfc`) `0x44570140`, the value `ig4_reg.h` names `IG4_COMP_TYPE`; with `ig4_reg.h`'s fields `COMP_PARAM1` gives 32-entry transmit and receive FIFOs, fast mode as highest speed and 32-bit data **[M]**. The other offsets are exercised by the transfers under "Board results" |
| `ig4iic` drives plain DesignWare blocks as `IG4_EMAG`: no extra registers, `ic_clock_rate` 100 MHz | **[R]** `sys/dev/ichiic/ig4_iic.c:92-94`, `ig4_var.h` (`IG4_HAS_ADDREGS`) |

## Route: the core inside rp1iic.ko

`ig4.ko` exports no symbols (`sys/modules/i2c/controllers/ichiic/Makefile`, `sys/conf/kmod.mk:9-12`), so a front-end cannot call `ig4iic_attach`. `ig4` is also not in GENERIC (`sys/conf/files:1807-1809` optional). The route that needs no kernel rebuild and no patch: `rp1iic.ko` contains the core.

- `driver/rp1iic/rp1iic_core.c` is one line of substance: `#include <dev/ichiic/ig4_iic.c>`. The file from `${SYSDIR}` is used unmodified; including it, not listing it in `SRCS`, is what lets `rp1iicCoreKeepTimings()` set the core's static `ig4_timings` (below).
- `rp1iic.c` is the front-end, patterned on `ig4_acpi.c`: probe, attach, detach, suspend, resume, the `bus_generic_*` resource methods and the three `iicbus_*` methods of the core.
- **Not together with `ig4.ko`.** Both contain the core and both register the module name `ig4iic` (`MODULE_VERSION(ig4iic, 1)`, `DRIVER_MODULE(iicbus, ig4iic, ...)`), so the second `kldload` fails with `EEXIST`. On a Pi 5 under this firmware nothing loads `ig4.ko` ([background.md](background.md)); if it is loaded, `kldunload ig4` first. `kldload ig4` while `rp1iic` is loaded fails on the board **[M]**; with `ig4.ko` loaded first, `kldload rp1iic.ko` fails with "module already loaded or in kernel" (`EEXIST`) and the console prints "interface ig4iic.1 already present in the KLD 'ig4.ko'!" **[M]**; `ig4.ko` alone attaches to nothing on this board **[M]**.
- **Source on the board.** The build needs `sys/dev/ichiic/ig4_iic.c`, `ig4_reg.h`, `ig4_var.h` and the `dev/iicbus` headers under `SYSDIR`. If `/usr/src/sys` lacks them, take `src.txz` of the same release and patch level from the FreeBSD project and extract only those directories: `tar -C / -xf src.txz usr/src/sys/dev/ichiic usr/src/sys/dev/iicbus` **[U]** (path inside the archive to be checked with `tar -tf`). The Makefile also needs `pci_if.h`, `smbus_if.h` and `acpi_if.h`, which `bsd.kmod.mk` generates from `sys/dev`.
- **Alternative, not taken:** a FreeBSD patch that exports the core (a `ig4iic_*` symbol list, or a shared `ig4core` module). It would let `ig4.ko` and `rp1iic.ko` coexist but needs a kernel change. It remains a candidate for an upstream submission.

## Clock and SCL timing

`ig4iic_get_config` replaces the SCL counts found in the controller with counts computed for `ic_clock_rate` of the version, 100 MHz for `IG4_EMAG` (`ig4_iic.c:861-871`, `ig4iic_clk_params` `:747-795`), unless `ig4_timings` is 2 or 3. RP1's `ic_clk` is `clk_sys`, typically 200 MHz, so the stock counts give a bus twice as fast as asked: about 200 kHz in standard mode and about 800 kHz in fast mode, above the 400 kHz limit. Neither the version table (static, `const`) nor `ic_clock_rate` can be set from outside, and `debug.ig4_timings` is `CTLFLAG_RDTUN`. What the core offers for this case is `ig4_timings` 3, "do not change": it reads the counts and the speed from the controller and writes them back (`ig4_iic.c:827-849,974-989`).

So the front-end, before `ig4iic_attach`:

1. Takes `clk_sys` from `rp1ClockRate(dev, RP1_CLK_SYS)`, or 200 MHz when rp1 has no rate (a line on the console says so), **[U]**.
2. Computes the standard and fast counts with the core's own formulas and times, in Hz instead of MHz (`rp1iicTiming`): `HCNT = cycles(tHIGH + tf) - 3`, `LCNT = cycles(tLOW + tf) - 1`, with tHIGH/tLOW/tf 4000/4700/300 ns standard and 600/1300/300 ns fast (`ig4_iic.c:76-81,777-781`). At 100 MHz it gives the values `IG4_EMAG` gets (427/499 and 87/159, tested). At 200 MHz: standard 857/999, fast 177/319. It refuses a clock for which a count leaves 1 to 65535.
3. Disables the block (`IC_ENABLE` 0, waits for `IC_ENABLE_STATUS`), writes the four counts and `IC_CON` (master, slave disabled, restart enabled, the speed).
4. Sets `ig4_timings` to 3 (`rp1iicCoreKeepTimings`). Only this module's copy of the core exists, so `debug.ig4_timings` reads 3 while `rp1iic` is loaded.

`SDA_HOLD` is left as found: the core does the same without a hold time, and the datasheet gives none **[U]**. The speed is `hw.rp1iic.speed` (loader tunable, Hz): 100000 (default) or 400000; anything else logs and uses 100000. Fast-plus is not offered. Minimum counts of the block (the DesignWare databook states some) are **[U]**; check: a bus scan at 100 kHz and at 400 kHz with a scope on SCL, high plus low time within 5% of 10 us and 2.5 us.

Kernel-independent logic is `rp1iic_logic.c` (instance and speed checks, clock fallback, SCL counts); host test `tests/test_rp1iic_logic.c`. The vector of an instance is not computed here: `rp1` gives each child its vector as IRQ rid 0 (`RP1_INT_I2C(n)`), so there is no instance-to-vector mapping in this module.

## Interrupt

The core needs an interrupt resource and sets up its filter in `ig4iic_attach` (`ig4_iic.c:1062-1074`). `rp1iic` allocates IRQ rid 0 shareable through `rp1`. If the allocation fails, attach fails and is unwound. If only the setup fails (for example `rp1` without `PINT`), the core still attaches `iicbus` and returns the error (`ig4_iic.c`, `ig4iic_attach`); `rp1iic` tries the vector once before, and when that trial failed and `iicbus` is attached it keeps the attach and prints "no interrupt (errno); transfers poll". Any other failure of the core leaves `iicbus` unattached and fails the attach. If the vector is set up but never fires, the core waits in 10 ms slices and works at about 100 waits per second (`ig4_iic.c:312-319`); transfers are then slow but correct. There is no separate polled mode of the front-end. Whether the vector fires is check C1 of [interrupts.md](interrupts.md), **[U]**.

## Attach and detach

Attach: instance check, speed, `clk_sys`, counts, memory rid 0, IRQ rid 0, `rp1iicProgram`, `ig4iic_attach` (which adds `iicbus` and attaches it). Detach in reverse: `ig4iic_detach` (children, interrupt, controller disabled), IRQ, memory. A failed attach calls detach; `platform_attached` is set before `ig4iic_attach`, as in `ig4_acpi.c`, so a half-done core is unwound. Detach fails while a client of `iicbus` holds it.

## Precondition: pins

This module does not change pins. Before a bus carries data its two pins must be in the I2C function (`sysctl dev.gpio.N.pin.J.func=3` for both, `funcname` reads `I2C1_SDA` and `I2C1_SCL` on GPIO2/3; [gpio.md](gpio.md), "Pin function interface"), with pull-up, Schmitt trigger on and slew-rate limited pad (RP1 datasheet, section 3.5.1.3 **[R]**). Header map **[R]** ([gpio.md](gpio.md)): I2C1 SDA/SCL on GPIO2/3 (header pins 3 and 5), FUNCSEL alt3; I2C0 on GPIO0/1 or 8/9, I2C2 on 4/5 or 12/13, I2C3 on 6/7, 14/15 or 22/23, all alt3. External pull-ups are needed unless the board fits them **[U]**; check the idle level of SDA and SCL.

## Board test: bus scan with a known device

Steps 1 to 3, 6 and 7 are done ("Board results"), also at 400 kHz; step 4 needs a device with long reads (an EEPROM) and step 5 at 400 kHz is not counted. The steps need one I2C device with a known address and a documented register (for example an EEPROM or a sensor) on header pins 3, 5, 1 (3.3 V) and 6 (ground). `rp1fan` stays loaded and untouched.

1. `kldload rp1 rp1gpio rp1iic iic`; `dmesg | grep -e 'RP1 I2C' -e iicbus`. I2C1 is the child with `RP1_IVAR_UNIT` 1; `iicbusN` and `/dev/iicN` numbers follow attach order, so with one controller attached it is `iic0`. To attach only I2C1 would take a driver change; with all seven attached the instance is told by the `RP1 I2C1 (DesignWare)` description in `devinfo -v`.
2. Pins to the I2C function (precondition). `i2c -f /dev/iicN -s` lists exactly the device's address, 100 times in 100 runs, and no other.
3. `i2c -f /dev/iicN -a <addr> -d r -o <reg> -c 1` returns the documented value, 1000 of 1000 reads. A repeated or all-ones result counts as a failure.
4. Speed: 100 reads of 256 bytes from an EEPROM take at least `100 * 256 * 9 / 100000` = 2.3 s at 100 kHz. A time well below it means the bus runs faster than set, so `clk_sys` is slower than assumed (counts too short for the real clock); record the real rate in [clocks.md](clocks.md). Repeat with `hw.rp1iic.speed=400000` (1 of 1 scan, 1000 of 1000 reads, at least 0.58 s).
5. Interrupts: `sysctl dev.rp1.0.intr.8.count` (vector 7 + 1 for I2C1) rises during step 3. Zero while the reads work means the core is waiting in its 10 ms slices.
6. `ig4_timings`: `sysctl debug.ig4_timings` reads 3.
7. 20 of 20: `kldunload rp1iic; kldload rp1iic`, one scan again; the fan runs throughout. `kldload ig4` while `rp1iic` is loaded must fail with `EEXIST`.

## Board results

All **[M]**, Pi 5, `rp1fan` running. The first four items ran with nothing on the header; the device items with one device on header pins 1 (3.3 V), 3, 5 and 6: a character LCD (HD44780 controller) behind an 8-bit I2C port expander of the PCF8574 type at address `0x27`, powered from 3.3 V.

- **Attach.** `ig4iic0` to `ig4iic6` are `RP1 I2C0` to `I2C6 (DesignWare)`, each with `iicbusN` and `/dev/iicN` (I2C1 is `iic1` when all load in order); `debug.ig4_timings` reads 3. `kldload ig4` while `rp1iic` is loaded fails.
- **Scan without a device.** GPIO2 and 3 in function 3 (`I2C1_SDA`, `I2C1_SCL`), `i2c -f /dev/iic1 -s`: no device answers, the edge counter on GPIO3 counts 1260 rising SCL edges and vector 8 126 interrupts, so the controller drives the bus and reports each probe by interrupt. The pads' pull-ups as the firmware leaves them are enough for SCL to rise; the levels with a device attached are not measured.
- **Clock.** `clk_sys` is 200 MHz ([clocks.md](clocks.md)), so the SCL counts computed from the fallback are right; the SCL period itself is not measured.
- **Cycles.** 20 of 20 load and unload cycles of all seven modules together, fan running.
- **Step 2, scan with the device.** `i2c -f /dev/iic1 -s` lists `0x27` and nothing else, 100 of 100 at 100 kHz. `i2c(8)` prints "Hardware may not support START/STOP scanning" and probes by reading. A write probe (a one-byte command to every address from `0x08` to `0x77` through `I2CRDWR`) also finds only `0x27`. With a loose wire, nothing answered and SCL still counted 1260 rising edges per scan: a missing device looks like an empty bus, not an error.
- **Writes.** Text written to the LCD through the expander (one `I2CRDWR` message per byte, the HD44780 4-bit start sequence of its datasheet) shows on the display; on 3.3 V the characters are faint, which is the LCD's contrast at that supply, not the bus. Toggling the expander's backlight bit five times was seen five times. One two-line text write: vector 8 counted 161 interrupts.
- **Step 3, reads.** The expander returns its port: written `f0` read `f0`, `40` read `40`, `f8` read `f0`, `08` read `00` (pin P3 drives the backlight transistor, which holds it low on read). 1000 of 1000 reads equal.
- **400 kHz.** `kenv hw.rp1iic.speed=400000` before `kldload rp1iic`: scan 20 of 20 only `0x27`, 1000 of 1000 reads `f0`, the text write works, 1286 rising SCL edges for one two-line write. The bus rate itself is not timed: step 4 needs a device with long reads (an EEPROM), and step 5 interrupts at 400 kHz are not counted.
- **Scan timing at 100 and 400 kHz, no device on the bus.** `i2c -f /dev/iic1 -s`, GPIO2 and 3 in function 3, 20 scans of 126 probes each: nothing answers at either speed, both lines idle high on the pad pull-ups. 20 scans take 0.326 s at `hw.rp1iic.speed=100000` and 0.151 s at 400000, 129 us and 60 us per probe; vector 8 counts 126 per scan in both **[M]**. The difference of 69 us per probe over 9 clock periods is 7.7 us, against 7.5 us between 100 and 400 kHz, so both rates agree with the setting to roughly 10 % **[M]**. The rising-edge counter on GPIO3 reads 1259 per scan at 100 kHz (10 per probe) but only about 503 at 400 kHz **[M]**: edges that arrive close together are counted once, so it cannot count SCL at 400 kHz. The SCL period itself is not measured **[U]**; check: a scope on SCL, high plus low time within 5 % of 10 us and 2.5 us. Step 4 (a long read from a device) stays open **[U]**.
- **Later run with nothing on the header.** GPIO2 and 3 in function 3, `ig4iic1` is `RP1 I2C1` and `/dev/iic1`: 20 of 20 scans list no device **[M]**.
