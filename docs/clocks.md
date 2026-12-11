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

The datasheet gives the core VCO as 2 GHz in 2.5.2 and the `PLL_SYS` VCO as 1 GHz in 4.1. The `PLL_SYS` words on the board read as a 1 GHz VCO if the layout guessed under "PLLs" holds; until a known clock is counted that stays **[U]**.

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

`rp1` writes `0x84` to `0x8c` only with `hw.rp1.pwm1=1`, and then only through `rp1ClockStart` for `rp1pwm` (below); without the tunable the standalone fan module owns them.

## The block as the firmware leaves it

Read on the board with `rp1peek` ([hardware.md](hardware.md)), `rp1fan` running, `0x18000` to `0x181cf` **[M]**. The words fall into 16-byte groups that fit the layout above: CTRL at `0x14 + 0x10 * g`, DIV_INT at +4, DIV_FRAC at +8, and a fourth word at +`0xc`; g = 7 holds the fan module's values.

| g | CTRL at | CTRL | DIV_INT | DIV_FRAC | +`0xc` |
| --- | --- | --- | --- | --- | --- |
| 0 | `0x14` | `0x00000002` | 1 | 0 | 4 |
| 1 | `0x24` | 0 | 1 | 0 | 1 |
| 2 | `0x34` | 0 | 0 | 0 | 1 |
| 3, 5 | `0x44`, `0x64` | `0x10000800` | 1 | 0 | 1 |
| 4 | `0x54` | `0x10000840` | 1 | 0 | 1 |
| 6 | `0x74` | `0x01000000` | 1 | 0 | 1 |
| 7 (clk_pwm1) | `0x84` | `0x10000840` | 8 | `0x23550000` | 1 |
| 8 to 12 | `0x94` to `0xd4` | 0 | 1 | 0 | 1 |
| 13 to 18 | `0xe4` to `0x134` | `0x10000800` | 1 | 0 | 1 |
| 19 to 21 | `0x144` to `0x164` | 0 | 1 | 0 | 1 |
| 22 to 27 | `0x174` to `0x1c4` | `0x01000000` | 1 | 0 | 1 (g = 27: not read) |

The words before g = 0 are `0x18000` 0, `0x18004` 0, `0x18008` 1, `0x1800c` 0, `0x18010` 1 **[M]**.

What the table shows and what it does not:

- CTRL bit 28 is set on every generator with bit 11 set, and the fan module writes `0x840` to g = 7, so the chip sets bit 28 itself **[M]**. That it means "running" is **[U]**. `rp1ClockStart` leaves it out when it compares a running generator with the words it wants (`RP1_CLK_CTRL_RUNNING`).
- Nine generators run: g = 3, 4, 5, 7 and 13 to 18 **[M]**. Only g = 4 and g = 7 have source field 2 (the crystal): g = 4 runs at 50 MHz, g = 7 at 6144003 Hz. The other seven have source field 0, whose parent is **[U]**, so `rp1` decodes their rate as 0.
- g = 0 has CTRL `0x2` and a fourth word of 4, every other generator CTRL [1:0] = 0 and a fourth word of 1. A reading: CTRL [1:0] selects among glitch-free sources and the fourth word shows the selected one as a one-hot bit **[U]**.
- CTRL bit 24 is set on g = 6 and g = 22 to 27, all stopped; meaning **[U]**.
- A DIV_INT of 1 everywhere except g = 2 (0) and g = 7 (8). `clk_uart` is g = 4 **[M]** (phase 2 run below). `clk_pwm0` is g = 6 **[M]** (below). Which generator is `clk_sys`, and the divider widths, are still **[U]**.

## What rp1 does

Phase 2 as written in `driver/rp1/rp1_clk.c` and `rp1_clk_logic.c`; run on the board (results under "Phase 2 on the board").

- `rp1` maps `clocks_main` (`0x18000`, one 16 KiB slot with its aliases) and nothing else of the clock tree: no PLL, no `clocks_video`.
- **Dump.** `dev.rp1.0.clock.<g>.ctrl`, `.divint`, `.divfrac` are generator g's three words read live, for g = 0 to 27 (CTRL `0x14 + 0x10 * g`), and `.rate` the rate decoded from them in Hz, 0 when it cannot be decoded. The decoding is the clk_pwm1 pattern: parent / (DIV_INT + DIV_FRAC[31:16] / 65536); the parent is known only for source field CTRL[9:5] = 2, the crystal at 50 MHz; DIV_INT 0 counts as unknown. For clk_pwm1 with rp1fan's values this gives 6144003 Hz. Reading is all the dump does; it reads clk_pwm1 too but never writes it.
- **Clock ids.** The contract names four clocks: `RP1_CLK_SYS`, `RP1_CLK_UART`, `RP1_CLK_PWM0`, `RP1_CLK_PWM1` ([bus-design.md](bus-design.md)). `RP1_CLK_PWM1` is generator 7, `RP1_CLK_UART` generator 4 and `RP1_CLK_PWM0` generator 6 by default, all **[M]**. `RP1_CLK_SYS` has no generator until the board says which one it is. The loader tunables `hw.rp1.clock.sys`, `hw.rp1.clock.uart`, `hw.rp1.clock.pwm0` take a generator number; an unset tunable keeps the default, -1 takes it away. `dev.rp1.0.clock.map.*` shows the map, -1 for none. A clock without a generator gives `ENOENT`. A tunable may not name generator 7 (only `RP1_CLK_PWM1` has it) nor generators 0 to 2 (only `hw.rp1.clock.sys` may): the value is refused with the console line `hw.rp1.clock.<x>=<n> refused, no generator for this clock` and the clock is left without a generator **[R]** (`rp1ClkMapValue`; host tests `testMapKept`, `testFixed`). On the board, with `hw.rp1.clock.uart=7` and `hw.rp1.clock.pwm0=0` set before `kldload rp1`, both lines are printed and `dev.rp1.0.clock.map.uart` and `.pwm0` read -1, `.pwm1` 7 **[M]**.
- **Rate.** `rp1ClockRate` decodes the generator's words as the dump does; `ENXIO` when the rate is 0. It does not look at the enable bit.
- **On and off.** `rp1ClockEnable` and `rp1ClockDisable` write only CTRL bit 11, through the block's SET and CLR aliases (`+0x2000`, `+0x3000`; `clocks_main` has them, RP1 datasheet Table 2). They count users per generator. The first enable sets the bit if it is clear and remembers that `rp1` started the generator; the last disable clears it only then, so a generator the firmware left running keeps running. `detach` stops any generator `rp1` started that a child left on. Refused with `EPERM` **[R]** (`rp1ClkSwitchable`, `RP1_CLK_GEN_FIXED`): generators 0 to 2 always (g = 0 reads CTRL `0x2` with bit 11 clear and is the leading candidate for `clk_sys`; g = 1 and 2 keep CTRL 0 after bit 11 is set **[M]**), generator 7 (clk_pwm1) unless `hw.rp1.pwm1=1`, and the generator mapped to `RP1_CLK_SYS` (stopping it stops every register interface). With `hw.rp1.pwm1=1` generator 7 is still never counted: an enable sets bit 11 if it is clear, a disable returns 0 and writes nothing, and detach does not touch it, so no clock call can stop the fan's clock **[R]** (`rp1ClkKept`; host test `testKeptEnable`). A generator whose CTRL has bit 11 clear but a non-zero value in bits 1:0 may be running without an enable bit, as g = 0 does; it is treated as on: an enable does not claim to have started it and a start is refused with `EBUSY` **[R]** (`rp1ClkMaybeOn`).
- **Start at a rate.** `rp1ClockStart(child, clock, hz)` (for `rp1pwm`: PWM1 in phase 6, PWM0 since the generator 6 run) computes DIV_INT and DIV_FRAC for hz from the crystal, rounded to 1/65536, DIV_INT at most `0xffff` (its width is **[U]**). A stopped generator gets rp1fan's sequence **[M]**: CTRL = source crystal (`0x40`), DIV_INT, DIV_FRAC, then CTRL with bit 11. A generator already running with exactly these words is left alone (0); one running with other words is refused with `EBUSY`. For every clock except `RP1_CLK_PWM1` the start counts one user, as `rp1ClockEnable` does, and keeps the three words it found; the caller's `rp1ClockDisable`, or `rp1`'s detach for a user left over, clears bit 11 and then writes back DIV_FRAC, DIV_INT and CTRL as found, the mirror of the start. A generator found running with the same words is counted but never stopped. `clk_pwm1` (generator 7) is neither counted nor stopped, also not at detach: it drives the fan **[R]** (`rp1ClkStartUse`, `rp1ClkKept`, `rp1ClkDisableStep`, `rp1ClkLeftOver` in `rp1_clk_logic.c`, `rp1ClkStop` in `rp1_clk.c`; host tests `testStartUse`, `testKeptStart`); the counted start and its restore ran on the board for g = 6, 8 and 9 **[M]** (below). Same `EPERM` rule as on and off. 6144000 Hz gives `8`, `0x23550000`, rp1fan's words (host test). Code in `rp1_clk.c`, `rp1ClkDivider` and `rp1ClkStartStep` in `rp1_clk_logic.c`.

## Phase 2 on the board

All **[M]**, `rp1fan` running throughout, fan tachometer above 5600 RPM after every unload.

- **Dump.** `sysctl dev.rp1.0.clock` equals the raw words `rp1peek` reads for all 28 generators (CTRL, DIV_INT, DIV_FRAC: 28 of 28). Generator 7 shows `0x10000840`, 8, `0x23550000` and 6144003 Hz, generator 4 50000000 Hz; the other running generators decode as 0 (source field 0, parent unknown).
- **On and off.** With `hw.rp1.clock.pwm0` set to a stopped generator, `rp1pwm`'s `rp1ClockEnable` and `rp1ClockDisable` were run on g = 1, 2, 6, 8 to 12 and 19 to 27, one at a time. Fifteen of the 17 take bit 11 and are back at exactly their CTRL word after the disable (15 of 15). Bit 28 appears with bit 11 on g = 10 to 12, 19 to 22 and 25 to 27 and not on g = 6, 8, 9, 23 and 24, so bit 28 reads as "the generator runs", and source 0 is a running parent for some generators only. g = 1 and 2 keep CTRL 0 after the enable: like g = 0 they have no enable bit at 11 **[U]** what they have instead.
- **clk_uart is generator 4**, 50 MHz from the crystal. A header UART at 9600 baud sends 9600 bytes in 9.59 s when `rclk` is taken as 48 MHz (10002 baud on the wire) and in 9.99 s with `hw.rp1.clock.uart=4` (9602 baud); edges counted on the TX pin: 48000 of 48000 both times ([uart.md](uart.md)). `rp1` maps `RP1_CLK_UART` to 4 by default since this run.
- **clk_sys runs at 200 MHz.** SPI0 asked for 10 kHz divides the assumed 200 MHz by 20000 and clocks 8192 bits in 0.82 s, 20 kHz in 0.41 s, SCLK edges 8192 of 8192 ([spi.md](spi.md)). 200 MHz is four times the crystal; the SPI timing gives 199.8 MHz **[M]**. Its generator is still **[U]**: generator 0 is the leading candidate (it runs with CTRL `0x2` and no enable bit **[M]**), but finding it for certain means changing a running generator, which `rp1` refuses for generators 0 to 2 and for the one mapped to `RP1_CLK_SYS`, and nobody should do by trial.
- **clk_pwm0 is generator 6.** With its source left at 0, none of the 17 stopped generators above makes PWM0 count (0 edges on GPIO12, 2 s each; 10 s for g = 6) **[M]**. `rp1ClockStart` then started each of the stopped generators g = 6, 8 and 9 from the crystal (CTRL `0x40`, DIV_INT 1, DIV_FRAC 0, then bit 11), one at a time, with PWM0 channel 0 at 1 kHz and 50 % on GPIO12 (function a0) **[M]**: g = 6 reads `0x10000840`, 1, 0 and gives 10000 rising edges in 10 s with 200 of 400 reads high; g = 8 and g = 9 read `0x00000840` (no bit 28) and give 0 edges. So `clk_pwm0` is generator 6, at 50 MHz from the crystal, and `rp1` maps `RP1_CLK_PWM0` to 6 by default (`hw.rp1.clock.pwm0=-1` takes it away).
- **Stop restores.** After `kldunload rp1pwm` each of the three generators reads exactly its words from before the start: g = 6 `0x01000000`, 1, 0; g = 8 and g = 9 0, 1, 0 **[M]**.
- Bit 28 stays off on g = 8 and 9 also with the crystal as source, so for them it does not depend on the source field. What else it depends on is **[U]**; one reading is that the source numbers differ per generator, so `0x40` is the crystal for g = 6 and 7 but an absent parent for g = 8 and 9. Check, on stopped generators only: start g = 8 with other source values and read bit 28.

## PLLs

No allowed source gives the register layout of a PLL: lock bit, reference and feedback dividers, post dividers, power-down bits are all **[U]**. The first `0x20` bytes of each block, read on the board **[M]**:

| Offset | `PLL_SYS` `0x20000` | `PLL_AUDIO` `0x24000` | `PLL_VIDEO` `0x28000` |
| --- | --- | --- | --- |
| `0x00` | `0x80000001` | `0x00000001` | `0x00000001` |
| `0x04` | `0x00000004` | `0x0000003f` | `0x0000003f` |
| `0x08` | `0x00000014` | 0 | 0 |
| `0x0c` | 0 | 0 | 0 |
| `0x10` | `0x00051010` | `0x00077000` | `0x00077000` |
| `0x14` | `0x80000800` | `0x80010000` | `0x80010000` |
| `0x18` | `0x00010000` | `0x80010000` | `0x00010000` |
| `0x1c` | 0 | 0 | 0 |

A reading that fits every word, all **[U]**: `0x00` has a lock flag in bit 31 and the reference divider in [5:0] (1); `0x04` holds power-down bits, all six set in the two stopped PLLs; `0x08` is the feedback divider, 20 for `PLL_SYS`, so its VCO runs at 50 MHz × 20 = 1 GHz; `0x10` holds two post dividers in [18:16] and [14:12], 5 and 1 for `PLL_SYS`, which gives 200 MHz, the datasheet's typical `clk_sys`; `0x14` bits [11:8] = 8 would give 125 MHz, the RGMII clock. `PLL_AUDIO` and `PLL_VIDEO` are stopped: no lock bit, feedback divider 0 **[M]**. The check: count a known clock (phase 2). Phase 2 does not write PLLs.

## Default rates

- `clk_uart` as the firmware leaves it is 50 MHz (generator 4, crystal, divider 1) **[M]**, not the datasheet's typical 48 MHz **[R]**.
- `clk_sys` is 200 MHz **[M]** (SPI timing above), the datasheet's "typically" **[R]**; I2C and SPI use it as the fallback rate, since its generator is not mapped.
- Whether the firmware changes these between versions is **[U]**; the module reads the rate and does not assume one.

## Resets

- A `resets` block exists at `0x14000`, atomic aliases included, in the address map **[R]** (RP1 datasheet, Table 2; `edk2:Silicon/RaspberryPi/RpiSiliconPkg/Include/Rp1.h:24`). The datasheet has no chapter and no register list for it; the PDF text contains only the Table 2 row **[R]**. The firmware does not touch it **[R]** (`edk2:Silicon/RaspberryPi/RpiSiliconPkg/Drivers/Rp1BusDxe/Rp1BusDxe.c` uses only the system information and PCIe blocks).
- `0x14000` to `0x14010` read 0 on the board **[M]**. Whether a set bit holds a block in reset or releases it is **[U]**, so per-block reset stays **[U]**. Phase 2 treats resets as "none known" and relies on clock gating; the contract has no reset call ([bus-design.md](bus-design.md)).
- The Ethernet wrapper reports illegal AXI bursts that "will need block reset, and maybe system reset" **[R]** (RP1 datasheet, Table 135); how that block reset is done is **[U]**.
- How the whole chip is reset from the BCM2712 side is in no allowed source read **[U]**; this project does not need it.
- Reset-release timing inside RP1 is unknown.
