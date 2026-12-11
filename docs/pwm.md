# PWM: the `rp1pwm` module

`rp1pwm` drives the two PWM blocks of RP1 as `pwmbus(4)` controllers. Marks as in [hardware.md](hardware.md): **[M]** measured, **[R]** read, **[U]** unverified with its check. "Datasheet" is the RP1 peripherals datasheet; `sys/...` paths are FreeBSD 15.1 sources.

## Design

- `rp1pwm` registers a `driver_t` of class `pwm` with `DRIVER_MODULE(rp1pwm, rp1, ...)` and attaches to `rp1`'s `pwm` children ([bus-design.md](bus-design.md)). Instance 0 (`RP1_IVAR_UNIT` 0) is PWM0 at `0x098000`; instance 1 is PWM1 at `0x09c000`, whose child `rp1` creates only with the loader tunable `hw.rp1.pwm1=1`. Probe refuses any other instance.
- Each controller adds one `pwmbus` child (`device_add_child(dev, "pwmbus", ...)`, as `sys/dev/pwm/controller/allwinner/aw_pwm.c:191` does), and `pwmbus` adds one `pwmc` per channel (`sys/dev/pwm/pwmbus.c:174-183`), so `/dev/pwm/pwmcX.Y` and `pwm(8)` work. `pwmbus` and `pwmc` are in GENERIC (`device pwm`, `sys/arm64/conf/std.dev:42`) **[R]**. `ofw_pwmbus` declines the child because `rp1pwm` has no OFW node (`sys/dev/pwm/ofw_pwmbus.c:104-112`) **[R]**.
- Methods: `channel_count` (4), `channel_config`, `channel_get_config`, `channel_set_flags`, `channel_get_flags` (only `PWM_POLARITY_INVERTED`), `channel_enable`, `channel_is_enabled` (`sys/dev/pwm/pwmbus_if.m`).
- Attach writes no PWM register. A channel changes only when a consumer asks: config writes that channel's CTRL (if it changes), RANGE, DUTY and then `SET_UPDATE`; enable and disable change one `CHANx_EN` bit with `SET_UPDATE`. Every write is a read-modify-write under the controller's mutex, so a channel nobody asked for is not touched. PHASE, the FIFO, `COMMON_*` and the interrupt registers are never written; the interrupt vector is not allocated.
- Detach stops the channels this driver turned on (the mirror of every enable), except PWM1 channel 3, the fan, which stays as it is. Detach fails with `EBUSY` while a client module holds the instance, and while a `pwmc` is open.
- Kernel-independent code (ns and ticks, register words, detach mask, rate choice) is in `driver/rp1pwm/rp1pwm_logic.c`, tested by `tests/test_rp1pwm_logic.c`.

### Client modules

`driver/include/rp1pwm.h` exports `rp1pwmAcquire(instance)`, which returns the instance's `pwmbus` and counts a hold, and `rp1pwmRelease(instance)`. A client states `MODULE_DEPEND(<module>, rp1pwm, 1, 1, 1)` and calls the `PWMBUS_*` methods on the device it gets. `rp1fan` (repository `rpi5-fan`, branch `rp1pwm-client`) does this for PWM1 channel 3.

## Registers

All **[R]** (datasheet, section 3.4.5, Tables 25 to 34), the same for both blocks.

| Offset | Register | Used |
| --- | --- | --- |
| `0x00` | `GLOBAL_CTRL`: bit 31 `SET_UPDATE` (self-clearing), bits 3:0 `CHANx_EN` | read-modify-write |
| `0x04`-`0x10` | `FIFO_CTRL`, `COMMON_RANGE`, `COMMON_DUTY`, `DUTY_FIFO` | never written |
| `0x14 + 0x10 c` | `CHANc_CTRL` | bits 8:0 written, 31:9 kept |
| `0x18 + 0x10 c` | `CHANc_RANGE`, 32 bits | period in ticks, less one |
| `0x1c + 0x10 c` | `CHANc_PHASE` | never written |
| `0x20 + 0x10 c` | `CHANc_DUTY`, 32 bits | duty in ticks |
| `0x54`-`0x60` | `INTR`, `INTE`, `INTF`, `INTS` | never written |

`CHANx_CTRL`: 31:16 `SDM_BIAS`, 15:12 `SDM_BITWIDTH`, 8 `FIFO_POP_MASK` (reset 1), 7 `DITHER`, 6 `SDM`, 5 `USEFIFO`, 4 `BIND`, 3 `INVERT`, 2:0 `MODE` (0 output 0, 1 trailing-edge, 2 phase-correct, 3 PDM, 4 MSB serialiser, 5 PPM, 6 leading-edge, 7 LSB serialiser). `rp1pwm` writes bits 8:0 as `FIFO_POP_MASK` 1, `MODE` 1, `INVERT` from the polarity flag, everything else 0 **[R]**. This equals what `rp1fan` 0.1.0 wrote to PWM1 channel 3 (`0x109`) **[M]** (fan module).

`SET_UPDATE` latches `chan*_en`, `chan*_phase`, `chan*_ctrl` and `common_range`; writes to `*_duty` and `*_range` take effect at the channel's next counter overflow on their own (Table 26) **[R]**. `rp1pwm` still writes `SET_UPDATE` after every config, as `rp1fan` did on every speed change **[M]**.

Trailing-edge mode counts from 0 up to RANGE, then reloads at 0; the output is 1 while the count is below DUTY (section 3.4.4.1) **[R]**. A period is RANGE + 1 ticks **[M]** (PWM0, GPIO12): RANGE 500 at 50 MHz gives 998010 rising edges in 10 s, against 998004 for 501 ticks and 1000000 for 500; RANGE 2 with DUTY 1 reads high one third of the time, RANGE 4 with DUTY 2 two fifths. So `rp1pwm` writes RANGE = ticks - 1 and refuses a period below 2 ticks with `EINVAL`; reading back it reports RANGE + 1 ticks **[R]** (`rp1pwmConfigTicks`, `rp1pwmRangeToNs`; host test `testRoundTrip`). DUTY 0 is always low and DUTY = RANGE + 1 always high: with RANGE 10, DUTY 0, 5, 10 and 11 read high 0, 475, 895 and 1000 times of 1000 **[M]**. A DUTY above RANGE + 1 does no harm, and the driver refuses a duty longer than the period anyway.

## Clock

The PWM circuitry runs from `clk_pwm`, up to 150 MHz; the register interface from `clk_sys` (sections 2.5.5, 3.4.3) **[R]**. Ticks are `ns × rate / 10^9`, rounded to the nearest tick; `channel_get_config` converts back from RANGE + 1 and DUTY, so a period that was set reads back as set. The rate is read once at attach and shown as `dev.pwm.N.clock_hz`, with `dev.pwm.N.clock_known` 0 when it is the fallback: 50 MHz for PWM0, 6144000 Hz for PWM1 (the rate `rp1ClockStart` programs). A rate above `UINT32_MAX` is refused with `EINVAL` before the tick product could overflow.

- **PWM0.** `rp1pwm` calls `rp1ClockStart(RP1_CLK_PWM0, 50000000)` at attach: `rp1` starts generator 6 from the crystal with divider 1 and counts the user **[M]**. At detach `rp1ClockDisable` stops it and puts back the words it had (`0x01000000`, 1, 0) **[M]**. The rate is read back as 50000000 Hz and `dev.pwm.0.clock_known` is 1 **[M]**. With `hw.rp1.clock.pwm0=-1` `rp1` answers `ENOENT` and `rp1pwm` assumes 50 MHz without starting a clock **[R]** (`rp1pwm_clk.c`).
- **PWM1.** `rp1pwm` calls `rp1ClockStart(RP1_CLK_PWM1, 6144000)`: `rp1` programs `clk_pwm1` from the crystal with divider 8 + 0x2355/65536 (the words `rp1fan` always wrote **[M]**) and starts it, or leaves it alone when it already runs with exactly those words. `rp1` allows this only with `hw.rp1.pwm1=1` (otherwise `EPERM`), and never stops this generator, so the fan keeps its clock after every unload. If the generator runs with other words, `rp1ClockStart` returns `EBUSY`; `rp1pwm` keeps it and uses its decoded rate.

## Pins

PWM0 channels 0 to 3 are on GPIO 12 to 15 as function a0, and channels 2 and 3 also on GPIO 18 and 19 as function a3 **[R]** (datasheet, Table 4; [gpio.md](gpio.md)). `rp1pwm` does not set pin functions, and `rp1gpio` has no interface for it. **Precondition:** the pin's FUNCSEL is 0 (GPIO 12-15) or 3 (GPIO 18-19), with OUTOVER and OEOVER 0 and the pad's OD clear (gpio.md, "Setting a function"). `rp1pwm` could set the pins itself through `rp1gpioPinFunc()` (`driver/include/rp1gpio.h`, added for phase 6 by the `rp1gpio` work); it does not, so that loading `rp1pwm` never takes a header pin from another use. Which pins to switch would need a tunable; until then this is a precondition.

PWM1 channel 3 is the fan on GPIO45, bank 2 entry 11, function 0 **[M]** (fan module); `rp1fan` sets that pin itself. Which pins PWM1 channels 0 to 2 reach is **[U]** (banks 1 and 2 are not in the datasheet).

## PWM1 and the fan

PWM1 is shared with `rp1fan`: its channel 3 drives the fan **[M]**, and `PWM1 + 0x3c` (datasheet: `CHAN2_PHASE`) is where `rp1fan` reads the fan speed the RP1 firmware leaves there **[M]** (fan module). So on PWM1 `rp1pwm` writes only the channels a consumer asks for, never PHASE, and leaves channel 3 enabled at detach. With `rp1fan` 0.1.0 (standalone) still loaded, do not set `hw.rp1.pwm1=1`: both would write the block. `rp1fan` from branch `rp1pwm-client` drives channel 3 only through `rp1pwm`.

## Board test procedure

Run on the board: steps 1 to 7 pass (step 5 without a reboot, see results).

| # | Step | Expected |
| --- | --- | --- |
| 1 | `kldload rp1pwm` (without `hw.rp1.pwm1`) | `pwm0: PWM0, clk_pwm ... Hz`, `pwmbus0`, `pwmc0.0`-`pwmc0.3`; fan unchanged |
| 2 | `pwm -f /dev/pwm/pwmc0.0 -p 1000000 -d 500000 -E` with GPIO12 set to a0 | 1 kHz, 50 % on GPIO12 (logic analyser or loop-back to a `rp1gpio` input); `pwm -f ... ` reads 1000000/500000 back |
| 3 | `pwm -f /dev/pwm/pwmc0.0 -I` | output inverted |
| 4 | `kldunload rp1pwm` | channel 0 stops; fan unchanged |
| 5 | reboot with `hw.rp1.pwm1=1`, `rp1fan` from branch `rp1pwm-client` in `kld_list` | `pwmN: PWM1, clk_pwm 6144003 Hz`, `rp1fan: fan on pwmbusN channel 3`; `dev.rp1.0.clock.7` `0x840`, 8, `0x23550000` |
| 6 | `hw.rp1fan.manual` 255, 125, 75, 0 | `hw.rp1fan.rpm` near 9649, 5995, 3574, 0 (0.1.0's values **[M]**) |
| 7 | `kldunload rp1pwm` with `rp1fan` loaded; then `kldunload rp1fan rp1pwm rp1` | first refused; then the fan keeps running at full speed after each |

## Board results

All **[M]**, Pi 5, `rp1fan` running unless said otherwise. No logic analyser: the duty is the share of `gpioctl` reads of the pin that return 1 (400 reads at random phase, about ±2.5 %), and the frequency the edge counter of `rp1gpio` ([gpio.md](gpio.md)).

- **Step 1.** `pwm0: PWM0, clk_pwm 50000000 Hz`, `pwmbus0`, `pwmc0.0` to `pwmc0.3`; the fan unchanged.
- **Steps 2 and 3, PWM0** **[M]**. Generator 6 running. `pwm -f /dev/pwm/pwmc0.0 -E -p 1000000 -d 500000` with GPIO12 in a0: 9999 and 10000 rising edges in 10 s (two runs), 200 and 201 of 400 reads high; `pwm -C` reads 1000000/500000 back. At 25 %: 100 of 400 high; with `-I` 298 and 299 of 400 high and `pwm -C` shows inverted:1. At 100 Hz and 25 %: 1000 edges in 10 s. After `kldunload rp1pwm` generator 6 reads `0x01000000`, 1, 0 again and the fan is unchanged.
- **Period of RANGE + 1 ticks, PWM0** **[M]**, windows timed with the monotonic clock. With RANGE = ticks - 1: 999872 to 999890 rising edges in 10.000 s at 100 kHz (998004 before the change), 499947 at 50 kHz, 199979 at 20 kHz, 99989 at 10 kHz, 9999 at 1 kHz. Every rate reads about 110 ppm low, the same share at each, so it is the ratio between `clk_pwm0` and the system's monotonic counter and not lost edges; which of the two is off is **[U]**; check: an external frequency counter on GPIO12.
- Earlier edge counts that read high after a reconfiguration (11498 and 14676 at 1 kHz, 1395 at 100 Hz) were longer windows, not extra edges **[M]**: 30 windows timed with the monotonic clock were all 10.0000 s long and read 9989 to 9999 at 1 kHz and 999 to 1000 at 100 Hz, while a shell `sleep 10` under build load lasted 10.33 and 10.38 s and read 1032 and 1038 at 100 Hz. Five of the 30 windows read 9989 instead of 9999, each right after a 100 Hz window; cause **[U]**; check: repeat with the channel's registers read at the start of each window.
- **Step 4.** `kldunload rp1pwm` succeeds; the fan unchanged.
- **Step 5, without a reboot.** `kldunload rp1fan` (0.1.0), `kenv hw.rp1.pwm1=1`, `rp1` and `rp1pwm` loaded again, then `rp1fan` built from branch `rp1pwm-client`: `rp1fan: fan on pwmbus1 channel 3`, `dev.pwm.1.clock_hz` 6144003 known, generator 7 still `0x10000840`, 8, `0x23550000` (left alone, the words matched), `pwm -C` on `pwmc1.3`: period 41504 ns, inverted.
- **Step 6, and the duty on the fan pin GPIO45.** The waveform is inverted, so the pin is high for 1 - speed/255 of the period:

| `hw.rp1fan.manual` | expected high | 0.1.0: high, RPM | client of `rp1pwm`: high, RPM |
| --- | --- | --- | --- |
| 255 | 0 % | 1/400, 9976 | 1/400, 10094 |
| 125 | 51.0 % | 208/400 (52.0 %), 6217 | 200/400 (50.0 %), 6252 |
| 75 | 70.6 % | 282/400 (70.5 %), 3758 | 286/400 (71.5 %), 3768 |
| 0 | 100 % | 400/400, 0 | 400/400, 0 |

- **Step 7.** `kldunload rp1pwm` with the client loaded: `Device busy`. Then `kldunload rp1fan`: the pin reads 0 of 400 high, full speed; `kldunload rp1pwm`: 4 of 400; `kldunload rp1`. 0.1.0 loaded again afterwards, no read errors.
- The PWM1 rows above were taken before the RANGE + 1 change. With it the fan client's period is 255 ticks (41.504 us, about 24.09 kHz) instead of 256, and speed s drives s/255, so 255 is the full duty; on PWM1 this is **[U]**: check: step 5 and 6 again with `rp1fan` from branch `rp1pwm-client`.
