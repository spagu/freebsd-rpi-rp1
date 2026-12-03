# RP1 clocks and resets

The clock block of RP1 and what is known about resets. Marks and source names as in [hardware.md](hardware.md): **[M]** measured, **[R]** read, **[U]** unverified with its check.

The datasheet describes the clock tree in words and gives the block addresses, but lists no clock registers: section 2.5.6 has only the base addresses **[R]** (RP1 datasheet, section 2.5.6, Table 3). Everything below about registers inside the block is therefore either **[M]** through the fan module or **[U]**.

## What the datasheet states

All **[R]** (RP1 datasheet, sections named).

| Fact | Section |
| --- | --- |
| reference clock: 50 MHz crystal | 2.5 |
| three PLLs: CORE (system clocks), AUDIO, VIDEO (DAC and VEC); PCIe, USB and DSI have PLLs of their own | 2.5 |
| internal clocks come from dividers with a selectable source | 2.5 |
| `clk_sys` typically 200 MHz; "Core PLL VCO is kept at 2GHz" | 2.5.2 |
| RGMII clock 125 MHz, from the core PLL | 2.5.3 |
| audio PLL VCO 1.536 GHz; AUDIO_IN 76.8 MHz, AUDIO_OUT 153.6 MHz, I2S master clock typically 12.288 MHz | 2.5.4 |
| UARTs have their own baud clock `clk_uart`, typically 48 MHz | 2.5.5, 3.2 |
| SPI masters and I2C run from `clk_sys` | 2.5.5, 3.5.1.2, 3.6.1.1 |
| PWM runs from `clk_pwm`, up to 150 MHz; its register interface from `clk_sys` | 2.5.5, 3.4.3 |
| the SDIO tuning DLL uses the `PLL_SYS` VCO "at 1GHz" | 4.1 |

The datasheet gives the core VCO as 2 GHz in 2.5.2 and the `PLL_SYS` VCO as 1 GHz in 4.1; which one the board runs is **[U]**. Check: read the PLL registers on the board once their layout is known (below), or count a known clock.

## The block

`clocks_main` at base + `0x18000`, `clocks_video` at `0x1c000`, PLLs sys, audio, video at `0x20000`, `0x24000`, `0x28000`, all with atomic aliases **[R]** (RP1 datasheet, Table 2; `edk2:Silicon/RaspberryPi/RpiSiliconPkg/Include/Rp1.h:25-29`). Offsets below are from `0x18000`.

## Generator layout

Known from the fan module, for `clk_pwm1` only **[M]** (`rp1fan`, `driver/rp1fan_reg.h`; the fan runs with these writes):

| Register | Offset | What the fan module writes |
| --- | --- | --- |
| CTRL | `0x84` | `0x40` (source: crystal), then bit 11 set to enable |
| DIV_INT | `0x88` | 8 |
| DIV_FRAC | `0x8c` | `0x23550000`: the fraction of 65536 in bits [31:16] (8 + 0x2355 / 65536 = 8.138) |

So for `clk_pwm1`: CTRL at the generator's offset, the integer divider at +4, the fraction at +8, enable at CTRL bit 11, a source field that takes `0x40` for the crystal **[M]**. That the source field is CTRL [9:5] with value 2 for the crystal is a reading of `0x40`, **[U]**.

That every other generator follows the same pattern, with CTRL at `0x14 + 0x10 * g` for generators g = 0 to 27 (`0x14` to `0x1c4`; clk_pwm1 is g = 7), is **[U]**; `rp1` reads them that way. Also **[U]**: which clock each generator other than clk_pwm1 is, a second source field in CTRL for some generators, a divider of 0 meaning 65536, the width of each divider, a read-only status word per generator, and which generators have a fraction. Check, read only: `sysctl dev.rp1.0.clock` dumps `0x18014` to `0x181cf` on the board (below); a generator in use shows CTRL bit 11 set and a non-zero divider at +4, an unused slot reads 0. Compare the rate it gives with a known one: `clk_uart` against a baud rate the firmware's console uses, `clk_pwm1` against the fan module's.

`rp1` writes `0x84` to `0x8c` only with `hw.rp1.pwm1=1`, and then only through `rp1ClockStart` for `rp1pwm` (below); without the tunable the standalone fan module owns them.

## What rp1 does

Phase 2 as written in `driver/rp1/rp1_clk.c` and `rp1_clk_logic.c`; not run on the board.

- `rp1` maps `clocks_main` (`0x18000`, one 16 KiB slot with its aliases) and nothing else of the clock tree: no PLL, no `clocks_video`.
- **Dump.** `dev.rp1.0.clock.<g>.ctrl`, `.divint`, `.divfrac` are generator g's three words read live, for g = 0 to 27 (CTRL `0x14 + 0x10 * g`), and `.rate` the rate decoded from them in Hz, 0 when it cannot be decoded. The decoding is the clk_pwm1 pattern: parent / (DIV_INT + DIV_FRAC[31:16] / 65536); the parent is known only for source field CTRL[9:5] = 2, the crystal at 50 MHz; DIV_INT 0 counts as unknown. For clk_pwm1 with rp1fan's values this gives 6144003 Hz. Reading is all the dump does; it reads clk_pwm1 too but never writes it.
- **Clock ids.** The contract names four clocks: `RP1_CLK_SYS`, `RP1_CLK_UART`, `RP1_CLK_PWM0`, `RP1_CLK_PWM1` ([bus-design.md](bus-design.md)). `RP1_CLK_PWM1` is generator 7 **[M]**. The others have no generator until the board says which one it is: the loader tunables `hw.rp1.clock.sys`, `hw.rp1.clock.uart`, `hw.rp1.clock.pwm0` take a generator number, and `dev.rp1.0.clock.map.*` shows the map, -1 for none. A clock without a generator gives `ENOENT`.
- **Rate.** `rp1ClockRate` decodes the generator's words as the dump does; `ENXIO` when the rate is 0. It does not look at the enable bit.
- **On and off.** `rp1ClockEnable` and `rp1ClockDisable` write only CTRL bit 11, through the block's SET and CLR aliases (`+0x2000`, `+0x3000`; `clocks_main` has them, RP1 datasheet Table 2). They count users per generator. The first enable sets the bit if it is clear and remembers that `rp1` started the generator; the last disable clears it only then, so a generator the firmware left running keeps running. `detach` stops any generator `rp1` started that a child left on. Refused with `EPERM`: generator 7 (clk_pwm1) unless `hw.rp1.pwm1=1`, and the generator mapped to `RP1_CLK_SYS` (stopping it stops every register interface).
- **Start at a rate.** `rp1ClockStart(child, clock, hz)` (phase 6, for `rp1pwm`'s PWM1) computes DIV_INT and DIV_FRAC for hz from the crystal, rounded to 1/65536, DIV_INT at most `0xffff` (its width is **[U]**). A stopped generator gets rp1fan's sequence **[M]**: CTRL = source crystal (`0x40`), DIV_INT, DIV_FRAC, then CTRL with bit 11. A generator already running with exactly these words is left alone (0); one running with other words is refused with `EBUSY`. Not counted, and `rp1` never stops a generator it started this way, also not at detach: `clk_pwm1` drives the fan. Same `EPERM` rule as on and off. 6144000 Hz gives `8`, `0x23550000`, rp1fan's words (host test). Code in `rp1_clk.c`, `rp1ClkDivider` and `rp1ClkStartStep` in `rp1_clk_logic.c`.

The phase 2 board run: load `rp1` with rp1fan running, read `sysctl dev.rp1.0.clock`, check that generator 7 shows `0x840`, 8, `0x23550000` and 6144003 Hz, and that the fan keeps running after `kldunload rp1`. Then find the generator that changes when a header UART's baud rate base is known, and set `hw.rp1.clock.uart` to it; the same for `clk_sys` against I2C or SPI timing. Only then try on and off, on a generator no running block uses.

## PLLs

No allowed source gives the register layout of a PLL: lock bit, reference and feedback dividers, post dividers, power-down bits are all **[U]**. Check, read only: dump the first `0x20` bytes of each PLL block on the board and look for a lock bit and divider values that give 1 GHz or 2 GHz from 50 MHz. Phase 2 does not write PLLs.

## Default rates

- The rate of `clk_uart` that the firmware leaves is **[U]**: the datasheet says typically 48 MHz. `rp1uart` needs it as the `rclk` argument. Check: decode the `clk_uart` generator once found (above), or set a known baud rate on a header UART and measure it.
- `clk_sys` 200 MHz, and so I2C and SPI at 200 MHz input, is the datasheet's "typically" **[R]**; on this board **[U]**, same check.
- Whether the firmware changes these between versions is **[U]**; the module reads the rate and does not assume one.

## Resets

- A `resets` block exists at `0x14000`, atomic aliases included, in the address map **[R]** (RP1 datasheet, Table 2; `edk2:Silicon/RaspberryPi/RpiSiliconPkg/Include/Rp1.h:24`). The datasheet has no chapter and no register list for it; the PDF text contains only the Table 2 row **[R]**. The firmware does not touch it **[R]** (`edk2:Silicon/RaspberryPi/RpiSiliconPkg/Drivers/Rp1BusDxe/Rp1BusDxe.c` uses only the system information and PCIe blocks).
- Per-block reset is therefore **[U]**. Check: read `0x14000` to `0x14010` on the board. Phase 2 treats resets as "none known" and relies on clock gating; the contract has no reset call ([bus-design.md](bus-design.md)).
- The Ethernet wrapper reports illegal AXI bursts that "will need block reset, and maybe system reset" **[R]** (RP1 datasheet, Table 135); how that block reset is done is **[U]**.
- How the whole chip is reset from the BCM2712 side is in no allowed source read **[U]**; this project does not need it.
- Reset-release timing inside RP1 is unknown.
