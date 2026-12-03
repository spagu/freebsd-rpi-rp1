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

That every other generator follows the same pattern, at the offsets `driver/rp1` reads (`clk_sys` CTRL `0x14`, then one generator per `0x10` up to `clk_gp5` at `0x1c4`), and that `clk_sys` and `clk_slow_sys` have a separate source field in CTRL [1:0], is **[U]**. Also **[U]**: a divider of 0 meaning 65536, the width of each divider, a read-only source-status word per generator, which generators have a fraction, and the names of the generators between `clk_i2s` and `clk_eth_tsu`. Check, read only: dump `0x18000` to `0x181d0` on the board; a generator in use shows CTRL bit 11 set and a non-zero divider at +4, an unused slot reads 0. Compare the rate it gives with a known one: `clk_uart` against a baud rate the firmware's console uses, `clk_pwm1` against the fan module's.

`rp1` must not write `0x84` to `0x8c` until phase 6; the fan module owns them.

## PLLs

No allowed source gives the register layout of a PLL: lock bit, reference and feedback dividers, post dividers, power-down bits are all **[U]**. Check, read only: dump the first `0x20` bytes of each PLL block on the board and look for a lock bit and divider values that give 1 GHz or 2 GHz from 50 MHz. Phase 2 does not write PLLs.

## Default rates

- The rate of `clk_uart` that the firmware leaves is **[U]**: the datasheet says typically 48 MHz. `rp1uart` needs it as the `rclk` argument. Check: decode the `clk_uart` generator once found (above), or set a known baud rate on a header UART and measure it.
- `clk_sys` 200 MHz, and so I2C and SPI at 200 MHz input, is the datasheet's "typically" **[R]**; on this board **[U]**, same check.
- Whether the firmware changes these between versions is **[U]**; the module reads the rate and does not assume one.

## Resets

- A `resets` block exists at `0x14000`, atomic aliases included, in the address map **[R]** (RP1 datasheet, Table 2; `edk2:Silicon/RaspberryPi/RpiSiliconPkg/Include/Rp1.h:24`). The datasheet has no chapter and no register list for it; the PDF text contains only the Table 2 row **[R]**. The firmware does not touch it **[R]** (`edk2:Silicon/RaspberryPi/RpiSiliconPkg/Drivers/Rp1BusDxe/Rp1BusDxe.c` uses only the system information and PCIe blocks).
- Per-block reset is therefore **[U]**. Check: read `0x14000` to `0x14010` on the board. Phase 2 treats resets as "none known" and relies on clock gating.
- The Ethernet wrapper reports illegal AXI bursts that "will need block reset, and maybe system reset" **[R]** (RP1 datasheet, Table 135); how that block reset is done is **[U]**.
- How the whole chip is reset from the BCM2712 side is in no allowed source read **[U]**; this project does not need it.
- Reset-release timing inside RP1 is unknown.
