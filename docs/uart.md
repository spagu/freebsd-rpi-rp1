# UARTs (rp1uart)

`rp1uart` attaches the stock `uart(4)` PL011 class to the six UART children of `rp1`. Marks and source names as in [hardware.md](hardware.md). Attach, transmit, the baud clock and the loop-back with a jumper have run on the board ("Board results"); the PL011 peripheral id reads as a PL011 part number ("Board results").

## Facts

| Fact | Mark and source |
| --- | --- |
| Six instances, ARM PrimeCell PL011 r1p5, 32 x 8 transmit and 32 x 12 receive FIFOs, baud rate from `clk_uart`; five of them reach GPIO bank 0 | **[R]** RP1 datasheet, section 3.2 |
| Blocks at `0x030000 + n * 0x4000`, vectors 25, 42, 43, 44, 45, 46 | **[R]** RP1 datasheet Table 22, `edk2:Rp1.h:30-35,140,157-161`; in [interrupts.md](interrupts.md) |
| Registers are 32 bits wide at a 4-byte stride: `uart_bus_probe(dev, 2, 4, ...)`; the class itself forces both values (`uart_pl011_probe`) | **[R]** `sys/dev/uart/uart_dev_pl011.c:191-194,373-383` |
| The datasheet gives no register table of the UART; the PL011 layout is the one `uart_dev_pl011.c` drives | **[M]**: the peripheral id at `0xfe0` to `0xfec` reads `0x11`, `0x10`, `0x34`, `0x00`, part number `0x011` ("Board results") |
| `clk_uart` is "typically 48MHz" | **[R]** RP1 datasheet, section 2.5.5; on the board it is 50 MHz, generator 4 **[M]** ([clocks.md](clocks.md)) |
| The firmware uses no RP1 UART: `RP1_UART*` appear only in `Rp1.h`, and the debug port of `Dbg2.aslc` and `URT0` of the DSDT are the BCM2712's PL011. `uart0` and `ttyu0` on the board are that one | **[R]** `edk2:RPi5/AcpiTables/Dbg2.aslc`, `Dsdt.asl:88-90`; **[M]** [background.md](background.md) |

## Design

- **Child.** `rp1` creates one device of class `uart` per instance, memory rid 0 (16 KiB slot), IRQ rid 0 = vector `RP1_INT_UART(n)`, instance in `RP1_IVAR_UNIT` ([bus-design.md](bus-design.md)). The driver is named `uart` (`uart_driver_name`) like every `uart(4)` front-end and is registered with `DRIVER_MODULE(rp1uart, rp1, ...)`, so it is a candidate under `rp1` only; the ACPI and FDT front-ends sit under other buses and do not meet it.
- **Class.** `uart_pl011_class` is static, and the kernel exports global symbols only (`sys/kern/link_elf.c:85-92`). The front-end finds the class by name `pl011` in the kernel's `uart_class_set` linker set, `linker_file_lookup_set(linker_kernel_file, ...)` (`sys/dev/uart/uart_bus.h:73`, `sys/sys/linker.h:133,174`), and sets `sc->sc_class`. Without `pl011` in the kernel (GENERIC arm64 has it, `sys/arm64/conf/std.arm:15`) probe fails with `ENXIO`.
- **Probe.** Instance check (`rp1uartUnitValid`), class, `rclk` (below), `uart_bus_probe(dev, 2, 4, rclk, 0, 0, 0)`. If `uart_bus_probe` matched a system device (console, debug port) at the same registers, probe returns `ENXIO`: the driver never takes a console. Under this firmware that cannot happen for an RP1 UART **[R]**; the check costs one call.
- **`rclk`.** The rate `rp1ClockRate(dev, RP1_CLK_UART)` returns, when rp1 knows the generator and the rate is at most 536870911 Hz (`uart_dev_pl011.c` computes `rclk * 4 / baud` in an int); otherwise 48 MHz, with a line on the console saying so (`rp1uartRclk`). `rp1` maps `clk_uart` to generator 4 and decodes 50 MHz **[M]** ([clocks.md](clocks.md)); the 48 MHz fallback is used only with `hw.rp1.clock.uart=-1` or when the generator is stopped. `dev.uart.N.rclk` shows what was used.
- **Attach.** `rp1ClockEnable(dev, RP1_CLK_UART)`; its `ENOENT` and `EPERM` mean the clock stays as the firmware left it and are not errors. Then `uart_bus_attach`. If that fails the enable is undone.
- **Interrupt.** `uart_bus_attach` allocates IRQ rid 0 shareable and sets up its filter through `rp1`; if either fails (rp1 without the PCIe block, no firing vector) it polls at `debug.uart_poll_freq` (default 50 Hz, `sys/dev/uart/uart_core.c:716-731`). `dmesg` with `boot_verbose` says "polled mode". Whether the vector fires is check C1 of [interrupts.md](interrupts.md), **[U]**.
- **Detach.** `uart_bus_detach` (tty, interrupt, registers), then `rp1ClockDisable` if the enable was done. A failed `uart_bus_detach` (port open) leaves everything attached.
- **Not done.** No pin set-up, no baud-rate table of its own, no console role.

## Precondition: pins

This module does not change pins. Before a UART carries data its pins must be in the UART function with the pad usable (input enable on, output disable off); `rp1gpio` does both with `sysctl dev.gpio.N.pin.J.func=<FUNCSEL>` ([gpio.md](gpio.md), "Pin function interface"), for example `sysctl dev.gpio.0.pin.14.func=4` and `sysctl dev.gpio.0.pin.15.func=4` for UART0, then `funcname` reads `UART0_TX` and `UART0_RX`. The pins return to what the firmware set when `rp1gpio` unloads. Header map **[R]** (RP1 datasheet Table 4, [gpio.md](gpio.md)):

| Instance | TX / RX | Header pins | FUNCSEL |
| --- | --- | --- | --- |
| UART0 | GPIO14 / 15 | 8 / 10 | alt4 |
| UART1 | GPIO0 / 1 | 27 / 28 | alt2 |
| UART2 | GPIO4 / 5 | 7 / 29 | alt2 |
| UART3 | GPIO8 / 9 | 24 / 21 | alt2 |
| UART4 | GPIO12 / 13 | 32 / 33 | alt2 |

UART5 has no pins on bank 0.

## Board test: loop-back

Steps 1 to 7 done, see "Board results". Jumper TX to RX of one instance on the header (UART0: pin 8 to pin 10), pins in the UART function. `rp1fan` stays loaded and untouched; nothing here uses PWM1, `clk_pwm1` or GPIO45.

1. `kldload rp1 rp1gpio rp1uart`. Note the new `uartN` lines (`dmesg | grep 'RP1 UART'`); `N` is not the instance number, because `uart0` is the console. Check `ttyu0` is still the console and the fan still runs.
2. `stty -f /dev/ttyuN.init raw 115200 clocal -echo cs8 -parenb`, then `dd if=/dev/urandom of=/tmp/tx bs=4096 count=1`.
3. 100 rounds: in each, `timeout 20 head -c 4096 /dev/ttyuN > /tmp/rx &`, `sleep 1`, `cat /tmp/tx > /dev/ttyuN`, `wait`, `cmp /tmp/tx /tmp/rx`. Expected: 100 of 100 equal, none timed out, `sysctl dev.uart.N.rx_overruns` 0.
4. Baud clock: one round takes `4096 * 10 / 115200` = 0.36 s on the wire; for a precise figure send 409600 bytes (35.56 s on the wire) and time from the start of the write to the receipt of the last byte. Within 5% settles `rclk` = 50 MHz (generator 4, [clocks.md](clocks.md)); a different ratio gives the real `clk_uart` (new rate = 50 MHz times the wire time over the measured time).
5. Interrupts: `sysctl dev.rp1.0.intr.25.count` (UART0; 42 to 46 for UART1 to 4) rises by at least one per round. Zero with a working loop-back means polled mode.
6. 20 of 20: `kldunload rp1uart; kldload rp1uart`, then one round again. `kldunload rp1uart` must succeed with no port open; the fan runs throughout.
7. The checks of [U] above: `nm -D /boot/kernel/kernel | grep -w -e linker_kernel_file -e uart_bus_probe -e uart_bus_attach -e uart_driver_name` lists all four, or `kldload` fails with an unresolved symbol, and the PL011 peripheral id.

## Board results

All **[M]**, Pi 5, `rp1fan` running. The first four items ran without a jumper, the loop-back items with header pin 8 jumpered to pin 10.

- **Attach.** `uart1` to `uart6` are RP1 UART0 to UART5 (vectors 25, 42 to 46); `kern.console` stays `ttyu0`; no symbol is missing, so the four `uart(4)` symbols of check 7 resolve.
- **Transmit and baud clock.** GPIO14 in function 4 (`UART0_TX`), `/dev/cuau1`, `raw 9600 clocal cs8 -parenb`, 9600 bytes of `0x55` (five rising edges per frame): with `rclk` 48 MHz they take 9.59 s, with `hw.rp1.clock.uart=4` (50 MHz) 9.99 s; the edge counter on GPIO14 counts 48000 of 48000 both times. 9.99 s is 9602 baud, so `clk_uart` is 50 MHz and generator 4; `rp1` maps it by default now and `dev.uart.1.rclk` reads 50000000 without a tunable.
- **Interrupts.** Vector 25 counted 40 to 41 interrupts per 960 bytes sent: the transmit side runs on interrupts, not polled.
- **Cycles.** 20 of 20 load and unload cycles of all seven modules together, `rclk` 50000000 each time, the fan above 5900 RPM.
- **Loop-back.** GPIO14 and 15 in function 4 (`UART0_TX`, `UART0_RX`), `/dev/ttyu1` at `raw 115200 clocal -echo cs8 -parenb`, 4096 random bytes per round: 100 of 100 rounds equal, none timed out, `dev.uart.1.rx_overruns` 0. Vector 25 counted 34200 interrupts in the 100 rounds (342 per round): receive runs on interrupts.
- **Baud clock, both directions.** 409600 bytes through the loop-back in 35.57 s against 35.56 s on the wire (0.04%), `dev.uart.1.rclk` 50000000.
- **Cycles with the loop-back.** 20 of 20 `kldunload rp1uart` / `kldload rp1uart`, one equal round after each; the console stays `ttyu0` and the fan keeps running.
- **Step 7, peripheral id.** With `rp1uart` loaded (UART0 as `uart1`), read through `rp1peek` with a range at RP1 offset `0x030fe0`: `0xfe0` to `0xfec` give `0x11`, `0x10`, `0x34`, `0x00`, and the cell id at `0xff0` to `0xffc` gives `0x0d`, `0xf0`, `0x05`, `0xb1` **[M]**. That is the PL011 part number `0x011`, so the layout of `uart_dev_pl011.c` matches. PeriphID2 `0x34` carries revision 3; that revision 3 is r1p5 is **[U]**; check: the PeriphID2 table of the PL011 technical reference manual.
