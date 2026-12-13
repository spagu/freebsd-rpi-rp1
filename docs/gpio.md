# RP1 GPIO and the 40-pin header

Register layout of RP1's pin control, the header map and the other RP1 pins the board uses. Marks and source names as in [hardware.md](hardware.md); `RP1 datasheet` sections 3.1 and 3.3.

## Banks

RP1 has 28 user GPIOs, GPIO0 to 27, in bank 0 (`IO_BANK0`), which implement the 40-pin header; `IO_BANK1` and `IO_BANK2` are "reserved for internal use" **[R]** (RP1 datasheet, section 3.1). Offsets are from the RP1 base **[R]** (RP1 datasheet, Table 2).

| Bank | Pins | Pin control | RIO data | Pads | Interrupt enable / status |
| --- | --- | --- | --- | --- | --- |
| 0 | GPIO0 to 27 | `0xd0000` | `0xe0000` | `0xf0000` | `+0x11c` / `+0x124` |
| 1 | see below | `0xd4000` | `0xe4000` | `0xf4000` | as bank 0 **[M]**, see below |
| 2 | see below | `0xd8000` | `0xe8000` | `0xf8000` | as bank 0 **[U]**, see below |

In bank 1 the raw word (INTR) is at `+0x100`, `PCIE_INTE` at `+0x11c` and `PCIE_INTS` at `+0x124`, as in bank 0 **[M]**: with a rising edge selected on GPIO30 (entry 2) and its `PCIE_INTE` bit clear, an edge sets bit 2 of `+0x100` only; with the bit set, the edge also sets bit 2 of `+0x124` and bit 1 of the RP1 interrupt status word (vector 1); one IRQRESET clears all three. The vector was not enabled towards the processor in that run, so delivery of a bank 1 interrupt to FreeBSD is **[U]**; check: enable vector 1 in `rp1` and count edges on GPIO30. IRQRESET and IRQMASK have to be written in one masked write: a masked write of IRQRESET alone cleared IRQMASK **[M]**. Bank 2 is assumed to match **[U]**; check: the same run on a bank 2 pin, once one is known to be free. The word at `+0x104` of bank 1 (PROC0_INTE in bank 0's layout, RP1's own processor) reads 2, bit 1 for entry 1 (GPIO29, the fan's tach line), with the fan stopped and at about 6500 RPM, so it is an enable, not a status **[M]**. The remaining words from `+0x100` to `+0x124` of the three banks read 0 at rest, and no bank 2 entry has an IRQMASK bit **[M]**. At `+0x128` each bank holds the ASCII word `iob0`, `iob1`, `iob2` **[M]**; its purpose is **[U]**.

Bank 2 pin control and pads are **[M]** (fan module, entry 11 of bank 2). The datasheet documents bank 0 only. The numbering that makes banks 1 and 2 GPIO28 to 33 and GPIO34 to 53 (54 pins in all) is **[U]**; the fan module's name GPIO45 for entry 11 of bank 2 fits it. On the board, entries 0 to 5 of bank 1 and 0 to 19 of bank 2 all hold a FUNCSEL of `0x1f` or a function (table below) **[M]**; bank 1 entries 6 to 15 and bank 2 entries 20 to 31 read 0 without a bus fault, so the banks hold 6 and 20 entries **[M]** ("Board results"); the numbering GPIO28 to 33 and 34 to 53 stays **[U]**.

Writability (`rp1gpioPinWritable` in `driver/rp1gpio/rp1gpio_logic.c`; run on the board, "Board results"): `gpio(4)` writes (`setflags`, `set`, `toggle`) work on all 54 pins, GPIO0 to 53. `setflags` with IN or OUT selects FUNCSEL 5 (`SYS_RIO`), as on bank 0. The one exception is GPIO45 (bank 2, entry 11), the fan pin: `rp1fan` drives it from PWM1 with FUNCSEL 0 **[M]**, so every write returns `EPERM`, `gpio(4)` reports no capabilities for it, and `rp1gpio` never writes or restores it until the fan moves into a module of this repository (phase 6). The numbering of banks 1 and 2 is **[U]** (see above), and so is what the pins do: the firmware drives GPIO28, 34, 42, 44, 46 and 49 as outputs, high (FUNCSEL 5, OE 1, OUT 1) **[M]**, but what they switch is unknown. GPIO32 is the Ethernet PHY reset **[M]**; writing it low drops the link. Check each write against the table in "Board check, banks 1 and 2".

Restore at detach: attach reads CTRL, pad, RIO OE and RIO OUT of all 54 pins. Every pin that `setflags`, `set`, `toggle`, the function interface or the LED changed is marked, and detach writes back exactly the marked pins; the fan pin is never marked and never written. The order per pin (`rp1gpioRestorePlan` in `rp1gpio_state_logic.c`, the writes in `rp1gpio_state.c`): for a saved OE of 0, OE is cleared first and OUT follows; for a saved OE of 1, OUT is written first and OE set after; then the pad, then CTRL (FUNCSEL, OUTOVER and OEOVER back to the saved values, the other CTRL bits kept). When the saved CTRL has OEOVER or OUTOVER set (the firmware forces the pin), pad and CTRL go before RIO, so the override is back in force before OE and OUT return to their saved values. The aim is that the pin never drives a level the firmware had not set. RIO OUT is at `0x00` and OE at `0x04` **[M]** ("Board results", "RIO offsets").

## As the firmware leaves the pins

Read on the board with `rp1peek` ([hardware.md](hardware.md)), `rp1fan` running, no module of this repository loaded **[M]**. FUNCSEL is CTRL [4:0]; 5 is SYS_RIO, `0x1f` no function.

| Bank | Pins | FUNCSEL | RIO OE and OUT |
| --- | --- | --- | --- |
| 0 | GPIO0, 1 | 5 | 0, 0; both read 1 at RIO `0x08` and `0x0c` |
| 0 | GPIO2 to 27 | `0x1f` | 0 |
| 1 | entry 0 (GPIO28) | 5 | 1, 1 |
| 1 | entry 1 (GPIO29) | `0x1f`, CTRL `0x0010001f` (IRQMASK edge low set, F_M 0) | 0 |
| 1 | entries 2 to 5 | `0x1f` | 0 |
| 2 | entries 0, 8, 10, 12, 15 | 5 | 1, 1 |
| 2 | entry 9 | 2 | 0 |
| 2 | entry 11 (GPIO45, fan) | 0 | 1, 1 (FUNCSEL 0 drives the pin from PWM1, not RIO) |
| 2 | every other entry | `0x1f` | 0 |

RIO words: bank 0 `0x00` 0, `0x04` 0, `0x08` 3, `0x0c` 3; bank 1 1, 1, 3, 3; bank 2 `0x9d01`, `0x9d01`, `0x89ff1`, `0x89ff1` **[M]**. In every bank the word at `0x04` has a bit exactly for the pins with FUNCSEL 5 that the firmware drives, `0x00` repeats it, and `0x08` and `0x0c` carry the input levels; that fits OUT, OE, NOSYNC_IN, SYNC_IN below but is not the jumper check. Pads of bank 0: GPIO0 and 1 `0x5a` (input enabled, pull-up), GPIO2 to 9 `0x9a` (output disabled, input off, pull-up), GPIO10 to 27 `0x96` (output disabled, input off, pull-down) **[M]**.

`PCIE_INTE` at `+0x11c` and `PCIE_INTS` at `+0x124` of the pin control block are per-pin bit masks, bit j for pin j **[R]** (RP1 datasheet, Table 6, Tables 16 and 18). One interrupt vector per bank: 0, 1, 2 ([interrupts.md](interrupts.md)); `rp1gpio` uses vector 0 only (below, "Interrupts and edge counting").

## Pin control, per pin

For pin j of a bank (j = pin minus the first pin of the bank): STATUS at `+8*j`, CTRL at `+8*j+4` **[R]** (RP1 datasheet, Table 6).

| CTRL field | Bits | Notes |
| --- | --- | --- |
| FUNCSEL | [4:0] | reset `0x1f` ("NULL", no function); 0 to 8 select a0 to a8; **5 = SYS_RIO** (plain GPIO) |
| F_M | [11:5] | filter and debounce time constant, reset 4 |
| OUTOVER | [13:12] | output override |
| OEOVER | [15:14] | output-enable override |
| INOVER | [17:16] | input override |
| IRQMASK | 20 to 27 | edge low 20, edge high 21, level low 22, level high 23, filtered edge low 24, filtered edge high 25, debounced level low 26, debounced level high 27 |
| IRQRESET | 28 | write 1 to clear the edge detectors; self clearing |
| IRQOVER | [31:30] | interrupt override |

All **[R]** (RP1 datasheet, Table 8). Override values: 0 from the function, 1 inverted, 2 low or disabled, 3 high or enabled **[R]** (Table 8). STATUS event bits use the same numbers as IRQMASK (20 to 27); edge events stay until IRQRESET, level events follow the pin **[R]** (RP1 datasheet, Table 7 and section 3.1.2).

FUNCSEL 6 is `PROC_RIO`, which belongs to RP1's own processors; it is not used here **[R]** (RP1 datasheet, Table 4).

Setting a function: the pad resets with OD = 1 and IE = 0 (Table 21), so set IE and clear OD in the pad, then in CTRL OUTOVER = 0, OEOVER = 0, FUNCSEL = n **[R]** (RP1 datasheet, Tables 8 and 21). Driving a plain GPIO is FUNCSEL = 5, then OE set, then OUT set or cleared.

## Pin function interface (muxing)

`rp1gpio` selects the alternate function of bank 0 pins (GPIO0 to 27) with the register writes of "Setting a function" above **[R]** (RP1 datasheet, Tables 4, 8 and 21); run on the board ("Board results"). The function interface covers bank 0 only: Table 4 names the functions of bank 0 pins, and nothing in the allowed sources names those of banks 1 and 2. `rp1gpioPinFunc` and `rp1gpioPinGetFunc` return `EPERM` for GPIO28 and above and `EINVAL` for a pin that does not exist; the `func` and `funcname` sysctls exist for bank 0 pins only. Plain GPIO writes on banks 1 and 2 go through `gpio(4)` (see "Banks").

- Function names are the cells of Table 4 (`driver/rp1gpio/rp1gpio_funcs.h`), a0 to a8 = FUNCSEL 0 to 8. A cell the datasheet leaves empty is reserved and refused (`EINVAL`), as is a6 (`PROC_RIO`, RP1's own processors) and FUNCSEL 31 (no function). a5 is plain GPIO (`SYS_RIO`).
- Setting a pin: the pad gets IE on and OD off, then CTRL gets OUTOVER = 0, OEOVER = 0 and FUNCSEL = n, under the driver's mutex. Pulls, drive, Schmitt, slew and the interrupt bits are left as they are; a pin that needs a pull (I2C) gets it first with `gpioctl -c J IN PU` (which also selects a5; `gpioctl` refuses `PULLUP` as an invalid flag **[M]**), then the mux write, which keeps the pull **[M]**: on GPIO22 the pad reads `0x96` (firmware pull-down) and `0x56` after `func=5`, `0x5a` after `gpioctl -c 22 IN PU` and still after `func=3` (`I2C3_SDA`) and `func=5`, `0x56` after `IN PD` and after `func=3`. The function write sets IE and clears OD and leaves pulls, DRIVE and SCHMITT as found **[M]**.
- Sysctl, for board tests: `sysctl dev.gpio.N.pin.J.func` reads the FUNCSEL of pin J and writes a new one (`sysctl dev.gpio.0.pin.14.func=4` puts GPIO14 on UART0 TX); `dev.gpio.N.pin.J.funcname` is the datasheet name of the current function, `reserved` for an empty cell, `NULL` for 31. N is the unit of the `gpio` child of `rp1`.
- Kernel interface for other modules (`driver/include/rp1gpio.h`, `MODULE_DEPEND(mod, rp1gpio, 1, 1, 1)`): `rp1gpioDevice()` returns the attached `rp1gpio` controller (NULL if none), `rp1gpioPinFunc(dev, pin, funcsel)` sets, `rp1gpioPinGetFunc(dev, pin, &funcsel)` reads. A `dev` that is not an attached `rp1gpio`, or one being detached, gets `ENXIO`. Detach and these calls do not race **[R]** (`rp1gpio_func.c`): the calls look the softc up on a list of attached controllers and hold a module-wide `sx(9)` lock shared until they return; detach takes the lock exclusive to take its softc off the list before anything is torn down, so it waits for calls in flight and no later call finds the softc. Not exercised on the board **[U]**; check: a loop of `rp1gpioPinGetFunc` from a test module while `devctl detach gpio0` runs, on a kernel with `WITNESS` and `INVARIANTS`.
- `gpio(4)` stays consistent: `setflags` with INPUT or OUTPUT writes FUNCSEL 5 with the overrides cleared (the same CTRL arithmetic as a function write), so `gpioctl -c J IN` takes a pin back to plain GPIO; pull-only flags leave the function alone.
- Detach: the restore of "Banks" covers every pin whose function or flags were set (`gpioctl -c` counts too; other bits stay), 54 pins in all; the IRQMASK bits the firmware left on bank 0 pins come back after the edge sysctls and counters are stopped.

Board check: `sysctl dev.gpio.0.pin.14.func` reads the firmware's value, write 4 and read `funcname` expecting `UART0_TX`, write 5 and expect `SYS_RIO[14]`, write 0 expecting `PWM0[2]`; write 4 on pin 0 (`reserved`) and 6 and 31 expect `Invalid argument`; unload `rp1gpio` and read the value back equal to the first read; `rp1fan` keeps running throughout.

## Interrupts and edge counting

Registers of `IO_BANK0` **[R]** (RP1 datasheet, section 3.1.2, Table 6):

| Register | Offset | Meaning |
| --- | --- | --- |
| `INTR` | `0x100` | raw interrupts, bit j for GPIOj (Table 9) |
| `PROC0_INTE/F/S`, `PROC1_INTE/F/S` | `0x104` to `0x118` | for RP1's own cores; not used |
| `PCIE_INTE` | `0x11c` | enable into the PCIe destination, bit j for GPIOj (Table 16) |
| `PCIE_INTF` | `0x120` | force (Table 17); not used |
| `PCIE_INTS` | `0x124` | status after mask and force (Table 18); bits 28 to 31 reserved |

Per pin, CTRL IRQMASK chooses the sources (edge low bit 20, edge high bit 21, levels and filtered variants above), edge events latch in STATUS until CTRL IRQRESET (bit 28) is written, and level events follow the pin **[R]** (Tables 7 and 8, section 3.1.2). All sources are ORed into the PCIe destination, which raises RP1 vector 0 ([interrupts.md](interrupts.md)) **[R]**. `IO_BANK0` has atomic aliases (Table 2), so IRQRESET and the `PCIE_INTE` bits are written through the SET and CLR aliases without a lock.

What `rp1gpio` does (`driver/rp1gpio/rp1gpio_intr.c`; run on the board, "Board results"):

- At attach it clears every bank 0 bit of `PCIE_INTE`, allocates `SYS_RES_IRQ` rid 0 (vector 0) from `rp1` and sets up one filter. Without the vector, for example because `rp1` has no `PINT`, the pins work as before and only edge counting is refused (`ENXIO`).
- `sysctl dev.gpio.N.pin.J.edge=M` for a bank 0 pin J (0 to 27): M = 0 none, 1 rising (IRQMASK edge high), 2 falling (edge low), 3 both. The pin's `PCIE_INTE` bit is cleared, IRQMASK set to the plain edge bits only (level and filtered sources off), the latch reset, and the `PCIE_INTE` bit set again for M > 0; under the driver's mutex, as other CTRL writes. Edge counting is bank 0 only: Table 4 and the vector layout cover bank 0, and the vectors of banks 1 and 2 (1 and 2) are not set up, so pins 28 to 53 get no `edge` sysctl and their `PCIE_INTE` bits are never touched.
- The filter reads `PCIE_INTS`, keeps the pins it enabled, writes IRQRESET for each through the CTRL SET alias and adds one to `dev.gpio.N.pin.J.edges`. Edges that arrive between the read and the reset of the same pin are counted once.
- The pin has to be an input with its pad's input enabled for the edge detector to see it; `gpioctl -c J IN` does that (see "Pads").
- Detach: the sysctls go first, then every enabled pin is set back to 0, then the handler and the vector go.

Not through `gpio(4)` interrupt flags: `gpioc` and `gpio_alloc_intr_resource` map pin interrupts through an INTRNG interrupt controller (`sys/dev/gpio/gpiobus.c:95-115`) **[R]**, and `rp1gpio` cannot be one, because `intr_pic_deregister()` panics in 15.1 ([bus-design.md](bus-design.md)).

Board check, phase 4: jumper GPIO17 (pin 11) to GPIO27 (pin 13); `gpioctl -c 27 IN`, `gpioctl -c 17 OUT`; `sysctl dev.gpio.N.pin.27.edge=1` (N the unit of the `gpio` child of `rp1`); toggle 17 one hundred times; expect `dev.gpio.N.pin.27.edges` 100 and `dev.rp1.0.intr.0.count` at least 1; `sysctl dev.gpio.N.pin.27.edge=0`.

## RIO data block

Base is the RIO address of the bank. The datasheet names four registers, `RIO_OUT`, `RIO_OE`, `RIO_NOSYNC_IN` (input sampled directly) and `RIO_SYNC_IN` (input through a two-stage synchroniser to `clk_sys`), one bit per pin, with SET, CLEAR and XOR aliases **[R]** (RP1 datasheet, section 3.3). It gives no offsets.

| Offset | Register |
| --- | --- |
| `0x00` | OUT **[M]** ("Board results") |
| `0x04` | OE **[M]** ("Board results") |
| `0x08` | NOSYNC_IN **[U]** |
| `0x0c` | SYNC_IN **[U]** |

The offsets assume the order of section 3.3 at 4-byte steps. The firmware's state fits them ("As the firmware leaves the pins" above) **[M]**, without telling the two inputs apart. Check on the board: with a header pin jumpered to another, set the first as output through `0x04` and `0x00`, and read `0x08` and `0x0c` of the second.

Atomic aliases of each register: `+0x1000` XOR, `+0x2000` SET, `+0x3000` CLR; writing direction and value through SET and CLR needs no lock **[R]** (RP1 datasheet, sections 2.4 and 3.3).

## Pads

Per bank: `0x00` VOLTAGE_SELECT (1 = 1.8 V thresholds), pin j at `0x04 + 4*j` **[R]** (RP1 datasheet, Tables 19 to 21).

| Bits | Field |
| --- | --- |
| 0 | SLEWFAST (1 = fast) |
| 1 | SCHMITT |
| 2 | PDE, pull down |
| 3 | PUE, pull up |
| [5:4] | DRIVE: 0 = 2 mA, 1 = 4 mA, 2 = 8 mA, 3 = 12 mA |
| 6 | IE, input enable |
| 7 | OD, output disable (wins over the function's output enable) |

**[R]** (RP1 datasheet, Table 21). Reset: OD 1, IE 0, DRIVE 1, SCHMITT 1, SLEWFAST 0, pulls vary per pin **[R]**. Check against the fan: GPIO45 is entry 11 of bank 2, so CTRL is base + `0xd805c` and the pad base + `0xf8030`, function 0 (PWM1) **[M]** (fan module).

Each register access crosses PCIe, about 1 us; with ASPM a first access after idle adds about 2 us (L0s) or 5 us (L1) **[R]** (RP1 datasheet, section 3.3.1). It matters only for the timing of bit-banged protocols.

## 40-pin header

Bank 0 is exactly GPIO0 to 27 **[R]** (RP1 datasheet, section 3.1). Header pin numbers **[R]** (Pi documentation, "40-pin GPIO header"): pins 1 and 17 are 3.3 V, 2 and 4 are 5 V, 6, 9, 14, 20, 25, 30, 34, 39 are ground; GPIO0 and 1 are labelled ID_SD and ID_SC.

| Pin | GPIO | Pin | GPIO | Pin | GPIO | Pin | GPIO |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 3 | 2 | 5 | 3 | 7 | 4 | 8 | 14 |
| 10 | 15 | 11 | 17 | 12 | 18 | 13 | 27 |
| 15 | 22 | 16 | 23 | 18 | 24 | 19 | 10 |
| 21 | 9 | 22 | 25 | 23 | 11 | 24 | 8 |
| 26 | 7 | 27 | 0 | 28 | 1 | 29 | 5 |
| 31 | 6 | 32 | 12 | 33 | 13 | 35 | 19 |
| 36 | 16 | 37 | 26 | 38 | 20 | 40 | 21 |

## Alternate functions on the header pins

FUNCSEL value in brackets; GPIO numbers **[R]** (RP1 datasheet, Table 4).

| Function | Pins |
| --- | --- |
| I2C0 SDA/SCL | 0/1 (alt3), 8/9 (alt3) |
| I2C1 | 2/3, 10/11 (alt3) |
| I2C2 | 4/5, 12/13 (alt3) |
| I2C3 | 6/7, 14/15, 22/23 (alt3) |
| SPI0 | 7 CS1, 8 CS0, 9 SIO1, 10 SIO0, 11 SCLK (alt0); 0/1 SIO3/SIO2, 2/3 CS3/CS2 (alt0) |
| SPI1 | 16 CS2, 17 CS1, 18 CS0, 19 SIO1, 20 SIO0, 21 SCLK (alt0); 27 CS1 (alt8) |
| SPI2 | 0 CS0, 1 SIO1, 2 SIO0, 3 SCLK (alt8); 24 CS1 (alt8) |
| SPI3 | 4 CS0, 5 SIO1, 6 SIO0, 7 SCLK (alt8); 25 CS1 (alt8) |
| SPI4 (slave) | 8 CS0, 9 SIO0, 10 SIO1, 11 SCLK (alt8) |
| SPI5 | 12 CS0, 13 SIO1, 14 SIO0, 15 SCLK (alt8); 26 CS1 (alt8) |
| UART0 | 14 TX, 15 RX, 16 CTS, 17 RTS; 4 RI, 5 DTR, 6 DCD, 7 DSR; 2/3 IR_RX/IR_TX (alt4) |
| UART1 | 0 TX, 1 RX, 2 CTS, 3 RTS (alt2) |
| UART2 | 4 TX, 5 RX, 6 CTS, 7 RTS (alt2) |
| UART3 | 8 TX, 9 RX, 10 CTS, 11 RTS (alt2) |
| UART4 | 12 TX, 13 RX, 14 CTS, 15 RTS (alt2) |
| PWM0 | channels 0 to 3 on 12 to 15 (alt0); channels 2, 3 also on 18, 19 (alt3) |
| GPCLK | GPCLK0 on 4 (alt0), 20 (alt3); GPCLK1 on 5 (alt0), 21 (alt3), 18 (alt8); GPCLK2 on 6 (alt0) |
| I2S0 / I2S1 | 18 to 27 (alt2 / alt4) |
| plain GPIO (SYS_RIO) | alt5, every pin |

The header labels GPIO10 MOSI, GPIO9 MISO, GPIO14 TXD, GPIO15 RXD **[R]** (Pi documentation, "40-pin GPIO header"), so the standard header SPI is SPI0 with SIO0 as MOSI and SIO1 as MISO, chip selects on GPIO8 and 7, and the standard serial port is UART0 on GPIO14 and 15. For master SPI instances the SSI's TXD and RXD lines go to `sio[3:0]` **[R]** (RP1 datasheet, section 3.6.1.1).

## Other RP1 pins used on the board

The datasheet calls banks 1 and 2 internal and names none of their pins. The schematic and the board's pin assignments were not read.

| GPIO | Use | Status and check |
| --- | --- | --- |
| 45 (bank 2, entry 11) | fan PWM, PWM1 channel 3, function 0 | **[M]** (fan module) |
| 32 (bank 1, entry 4) | Ethernet PHY reset, active low | **[M]**: the firmware leaves it undriven (FUNCSEL `0x1f`, RIO OE bit 4 0, pad pull-down), the PHY stays in reset and does not answer on MDIO; driven high it answers. `rp1eth` drives it through `rp1gpioPinOut()`. The only bank 1 pin the firmware drives is entry 0 (GPIO28), high **[M]** |
| 44 (bank 2, entry 10) | power LED "PWR" | **[U]**; entry 10 has FUNCSEL 5 and RIO OE and OUT bit 10 set, a driven high output **[M]**. Check: the LED's state at the same time, or toggle the bit once with the owner watching |
| 29 (bank 1, entry 1) | fan tach line | **[M]**: its frequency follows the fan at four speeds and it stands still with the fan stopped ("Board results"); two pulses per revolution fits, the fan's datasheet was not read **[U]**; whether PWM1 + `0x3c` holds a speed is **[U]**; the datasheet lists `0x3c` as `CHAN2_PHASE` (Table 25). Check: read PWM1 + `0x3c` at two fan speeds |

Which pin drives the activity LED "ACT", and whether it is an RP1 pin at all, is in no allowed source read **[U]**. 40 register dumps taken while 1.5 GB were read from the SD card show RIO OUT and OE of banks 1 and 2 unchanged (`1`, `1`; `0x9d01`, `0x9d01`); only input bits moved (GPIO29, and bank 2 bit 11, the fan pin) **[M]**. No bank 1 or 2 RIO output follows disk activity under FreeBSD; A schematic of the board is not among the manufacturer's published documents, and the RP1 datasheet and the firmware sources read (`edk2:Platform/RaspberryPi/RPi5/AcpiTables/Dsdt.asl`, `edk2:Platform/RaspberryPi/RPi5/Drivers/RpiPlatformDxe/Peripherals.c`, `edk2:Silicon/RaspberryPi/RpiSiliconPkg/Include/Rp1.h`) name no LED pin **[R]**. The BCM2712's always-on GPIO bank (GIO_AON, base `0x107d517c00`, `edk2:Silicon/Broadcom/Bcm27xx/Include/IndustryStandard/Bcm2712.h`) has an alternate function `PM_LED_OUT` on its pins 4 and 15 **[R]** (`edk2:Silicon/Broadcom/Bcm27xx/Include/IndustryStandard/Bcm2712Pinctrl.h`); that either pin is wired to a LED is **[U]**. Check for where ACT sits: the function select of GIO_AON pins 4 and 15 and the bank's data word while the LED is lit and dark, read through `rpigio` of freebsd-rpi-soc (not through `/dev/mem`).

## LED device

`driver/rp1gpio/rp1gpio_led.c`; run on the board on pin 30 ("Board results"). `gpioled(4)` cannot serve here: on arm64 GENERIC (options `FDT`) it is built from `gpioled_fdt.c` and attaches only to a `gpio-leds` node under `ofwbus` or `simplebus` **[R]** (`sys/modules/gpio/gpioled/Makefile`, `sys/dev/gpio/gpioled_fdt.c:147,226-227`), and ACPI gives it no node. `rp1gpio` offers `led(4)` on up to three pins instead: one numbered LED and the named LEDs `pwr` and `act`.

- Loader tunable `hw.rp1gpio.led.pin`: the pin number, GPIO0 to 53; default -1, no LED. Set it with `kenv` before `kldload`, or in the loader.
- At attach the pin gets the `gpioctl -c` path (FUNCSEL 5, output) and is driven low, then `/dev/led/gpio<N>` appears. The device switches the pin through the RIO OUT set and clear aliases. Active high is assumed **[U]**; check: the LED's state against `echo 1` and `echo 0`.
- Named LEDs: `hw.rp1gpio.led.pwr.pin` and `hw.rp1gpio.led.act.pin` (default -1, none) give `/dev/led/pwr` and `/dev/led/act`; `hw.rp1gpio.led.<name>.invert` is 0 for a LED lit by a high level (default) and 1 for one lit by a low level. A named LED does not change its pin's level at attach: when the saved RIO OE bit is set the saved OUT level stays, otherwise OUT is written to the off level before the output is enabled (`rp1gpioLedInitial` in `rp1gpio_state_logic.c`). There are no default pins, because neither LED's pin is settled (below). Run on the board on pin 30 with `sh tools/ledcheck.sh`, 47 of 47 checks **[M]**: both devices switch and flash the pin, with `invert` 1 the pin reads 1 before any write and follows the inverse of the written state, and unloading while it flashes leaves the pin as found. On a pin the firmware drives (saved OE 1) the level kept at attach is **[U]**; check: step 9.
- An invert value other than 0 or 1, or a pin that an earlier LED has (order: `led.pin`, `pwr`, `act`), is refused with a message in `dmesg` and that LED is left out **[M]** (pins 45 and 54, `invert` 2, one pin for `pwr` and `act`, one pin for `led.pin` and `pwr`).
- GPIO45 (fan) and numbers above 53 are refused with a message in `dmesg`, and the module loads without an LED; so does a failure to set the pin up.
- Detach destroys the device first, then the restore of "Banks" puts the pin back as the firmware left it.
- Which pin is the power LED is not known. GPIO44 is the candidate **[U]** ("Other RP1 pins used on the board"); the firmware drives it high **[M]**. The activity LED is not known to be on RP1 at all **[U]**.

## Board check, banks 1 and 2

Procedure for the writes through `gpio(4)` on GPIO28 to 53 and for the optional `led(4)` device. Steps 1 to 8 have run once (not five times), results under "Board results"; step 9 waits for the owner. Numbers: pin = 28 + entry in bank 1, 34 + entry in bank 2 (the numbering itself is **[U]**, see "Banks"). Only the owner runs it, on the Pi 5, with `rp1fan` running and neither `rp1` nor `rp1gpio` loaded. Nothing in it changes `/etc/rc.conf`, `/boot/loader.conf`, `/boot/modules` or `config.txt`. `gpioctl -l`, `-c` with `IN`, `OUT`, `PU`, `PD`, `-t` and setting a value work on the board as written here **[M]**; `PULLUP` is refused **[M]**. A pin the firmware drives (list below) is never written without a separate decision of the owner, because its function is unknown and a changed level may switch something on the board off.

Pins by what the firmware does with them (from "As the firmware leaves the pins" **[M]**):

| Pins | Entry | State | In this check |
| --- | --- | --- | --- |
| 30, 31 | bank 1, entries 2 and 3 | FUNCSEL `0x1f`, OE 0 | written (steps 4 to 6) |
| 33 | bank 1, entry 5 | FUNCSEL `0x1f`, OE 0 | not written; no known use, owner decides |
| 32 | bank 1, entry 4 | FUNCSEL `0x1f`, OE 0, pad pull-down | not written here; the Ethernet PHY reset **[M]**, driven by `rp1eth` |
| 28, 34, 42, 44, 46, 49 | bank 1, 0; bank 2, 0, 8, 10, 12, 15 | FUNCSEL 5, OE 1, OUT 1 | not written, except pin 44 in step 9 by the owner's decision |
| 45 | bank 2, 11 | fan, PWM1 | refused by the driver, step 3 |

Words to read in the `rp1peek` dump (`tools/rp1peek`, read only; one line is four words, each line starts with its address):

| What | Line | Word of the line |
| --- | --- | --- |
| CTRL of pin 30 | `0x0d4010` | 2nd |
| CTRL of pin 31 | `0x0d4010` | 4th |
| pad of pin 30 | `0x0f4000` | 4th |
| pad of pin 31 | `0x0f4010` | 1st |
| RIO of bank 1 | `0x0e4000` | 1st to 4th: `0x00`, `0x04`, `0x08`, `0x0c` |
| CTRL of pin 45 | `0x0d8050` | 4th |

Pin 30 is bit 2 and pin 31 bit 3 of the RIO words. Start state (step 1): CTRL `0x1f` in the low five bits, RIO words `1 1 3 3`.

Steps, in this order. Repeat 2 to 7 five times (load, write, unload) before step 8; one failure stops the run.

1. Baseline. `kldload ./tools/rp1peek/rp1peek.ko; sysctl -n debug.rp1peek.dump > /var/tmp/before; kldunload rp1peek`. PASS: the dump has the 16 ranges and the fan pin CTRL is as in "Pads" (function 0). Check that the fan spins.
2. Load. `kldload ./rp1.ko; kldload ./rp1gpio.ko` (with `driver/` as the directory of the build), then `ls /dev/gpioc*`. PASS: `/dev/gpioc0` exists, `kldstat` lists both modules, the fan still spins, no panic or `rp1gpio` error in `dmesg`.
3. Listing and the fan pin. `gpioctl -l -v | wc -l` expects 54; the lines for pins 28 to 44 and 46 to 53 show capabilities, pin 45 shows none. `gpioctl 45 1` and `gpioctl -c 45 OUT` expect `Operation not permitted`. PASS: 54 lines, pin 45 has no capabilities, both writes refused, CTRL of pin 45 (table above) equal to the baseline and the fan spinning at the same speed.
4. Write on pin 30. `gpioctl -c 30 OUT`, `gpioctl 30 1`; dump again. Expected: CTRL of pin 30 has FUNCSEL 5 in bits 4:0 and bits 15:12 clear (OUTOVER and OEOVER; INOVER, bits 17:16, stays as it was); bit 2 set in the RIO words at `0x00` and `0x04` (both `5`). Then `gpioctl 30 0`: one of the two words drops to `1` (the word that drops is OUT, the other is OE). `gpioctl -t 30`: bit 2 set again in the same word. PASS: all three states match; the dropping word settles the RIO offsets of OUT and OE (open item "RIO offsets"). `gpioctl 30` reads back the written level when nothing loads the pin; a different reading is recorded, not a failure, since something on the board may hold the line.
5. Write on pin 31, the same, with bit 3 and the CTRL and pad words of pin 31. PASS as step 4; pin 30's bits are untouched.
6. Pad. Compare the pad words of pins 30 and 31 in the dump of step 1 with the dumps taken in steps 4 and 5. IE and OD change, and the pulls follow the `gpio(4)` flags (`setflags` OUT clears them) **[M]** ("Board results", "Pads"). PASS: no change in DRIVE, SCHMITT and SLEWFAST.
7. Unload. Do not set the pins back by hand: the unload has to do it. `kldunload rp1gpio; kldunload rp1`, then the dump of step 1 into `/var/tmp/after` and `diff /var/tmp/before /var/tmp/after`. PASS: CTRL, pad, RIO OE and RIO OUT of every pin are equal in both dumps. A difference is allowed only in the STATUS word of an entry (the even words of `io_bank*`), in RIO `0x08` and `0x0c` (input levels) and in `pcie`; anything else is a FAIL, as is a fan that stopped or slowed. `ls /dev/gpioc*` finds nothing.
8. LED device, pin 30 first. `kenv hw.rp1gpio.led.pin=30`, load as in step 2. Expected: `/dev/led/gpio30` exists; `echo 1 > /dev/led/gpio30` sets bit 2 of the RIO words at `0x00` and `0x04`, `echo 0 >` clears the OUT word's bit; `echo f2 >` makes that bit change at about 200 ms (several dumps show both values). Unload while the pattern runs. PASS: `/dev/led/gpio30` is gone after the unload, the dump equals the baseline as in step 7, no panic. Then `kenv -u hw.rp1gpio.led.pin`.
9. LED device, pin 44, only with the owner's separate decision (the firmware drives it as an output, high **[M]**; that it is the PWR LED is **[U]**). `kenv hw.rp1gpio.led.pin=44`, load, the owner watches the LED: `echo 0 > /dev/led/gpio44`, `echo 1 >`, `echo f2 >`. Unload while it flashes. PASS: the LED goes off, on and flashes as written, `/dev/led/gpio44` is gone after the unload, and the LED shows its start state again with RIO OUT bit 10 of bank 2 set as in the baseline. Owner's report turns "GPIO44 is the PWR LED" and its polarity from **[U]** to **[M]**; if no LED reacts, the pin is something else and the result goes into "Other RP1 pins used on the board".

Which step needs what: all of them need the Pi 5 and the owner's go-ahead for loading modules; 4 to 8 write registers of bank 1 (pins 30 and 31 only); 9 writes pin 44 of bank 2 and needs the owner at the board and a second decision for pin 44; 32, 33 and the firmware-driven pins stay out until the owner decides.

## Board results

Phases 3 and 4 on the Pi 5, `rp1fan` running, no wire on the header. All **[M]**.

- **Listing.** `/dev/gpioc0` appears; `gpioctl -l` lists 54 pins; pin 45 shows no capabilities and both `gpioctl 45 1` and `gpioctl -c 45 OUT` give `Operation not permitted`; the fan kept its speed.
- **Header pin without a jumper.** A pin set as output keeps its pad's input on (`setflags` sets IE), so `gpioctl 17` reads the level the pin drives: 100 of 100 writes read back. This shows the RIO input path, not an external load.
- **Function interface.** GPIO14: firmware value 31 (`NULL`); writing 4, 5 and 0 gives `UART0_TX`, `SYS_RIO[14]`, `PWM0[2]`; 4 on pin 0, and 6 and 31 on pin 14 give `Invalid argument`; pin 30 has no `func` sysctl. Writing back 31 is refused too, so only the unload puts a pin back to the firmware's 31; after the unload CTRL of pin 14 equals the baseline.
- **RIO offsets.** Pin 30 as output: with OUT 1 the words at `0x00` and `0x04` both get bit 2; with OUT 0 only `0x00` drops it; so `0x00` is OUT and `0x04` is OE. Pin 31 sets bit 3 in both and leaves bit 2 alone.
- **Pads.** `setflags` OUT on pin 30 turns pad `0x1a` into `0x52`: IE on, and the pull-up off, because `gpio(4)` `setflags` sets the pulls from its flags and OUT carries none. Step 6 expected the pulls to stay; that expectation was wrong, not the driver. DRIVE, SCHMITT and SLEWFAST stay.
- **Restore.** After `kldunload rp1gpio` CTRL, pad, RIO OE and RIO OUT of all pins equal the baseline; the only differences are STATUS words and the input words `0x08`/`0x0c`, as allowed. `/dev/gpioc0` is gone.
- **LED device on pin 30.** `/dev/led/gpio30` exists; `echo 1` sets the OUT bit, `echo 0` clears it, `f2` reads `000111100001111...` sampled every 50 ms, a 0.4 s period; unloading while it flashes removes the device and the dump equals the baseline.
- **GPIO29.** Its input bit in `0x08`/`0x0c` changed between reads (0, 1, 0, 1) while nothing wrote it; pad `0x5a` (IE, pull-up). Sampled at about 720000 reads per second it is a square wave of 112.0 to 112.5 Hz, constant over 150 s and 60 s, while `hw.rp1fan.rpm` reads 3478 to 3597 **[M]**. At two pulses per revolution 112.2 Hz is 3366 RPM, 3 to 4 % below `rp1fan`'s figure and within its steps of about 3 %, so the pin is the fan's tach line with high confidence; two pulses per revolution is assumed **[U]**. The wave was there with the Ethernet interface without carrier and no USB device attached, so neither drives it **[M]**. At `hw.rp1fan.manual` 75, 125, 175 and 250 it reads 111.5, 191.6, 266.5 and 340.9 Hz; times 30 that is 3346, 5749, 7996 and 10226, each 0.95 to 0.97 of `hw.rp1fan.rpm` in the same window (3455 to 3569, 5889 to 6102, 8167 to 8307, 10463 to 10968) **[M]**. With the fan stopped by the automatic mode the pin held one level over about 7.4 million reads **[M]**, which also explains two earlier windows that read constant. GPIO29 is the fan's tach line; two pulses per revolution fits, the count itself is **[U]**; check: the fan's datasheet.
- **Edge counter.** `dev.gpio.N.pin.J.edges` is a cumulative 64-bit count: a read, `edge=0` and a new `edge=1` do not reset it, so a measurement takes the difference of two reads **[M]**. The counter can only read low (edges close together count once), never high.
- **Restore after `func` writes.** Pins 7 to 11, 16 and 26 set through `func`: CTRL goes from `0x9f` to `0x80` or `0x85` and the pads from `0x9a`/`0x96` to `0x5a`/`0x56`; after `kldunload rp1gpio` all are back exactly, and only the STATUS word of GPIO16 differs **[M]** (`rp1gpioFuncSet` marks the pin through `rp1gpioTouch`, `rp1gpioStateRestore` writes it back **[R]**). `kldunload rp1gpio` is refused while `rp1eth` is loaded or a `gpioc` or `gpioled` consumer holds the bus **[M]**. Writing function 31 through the sysctl gives `EINVAL` **[M]**. The board's shells (`csh`, `/bin/sh`) do not expand `pin.{7..11}`: one `sysctl` call per pin.
- **GPIO32 is the Ethernet PHY reset, active low.** The firmware leaves it undriven with its pad's pull-down on (`0xd6`), which holds the PHY in reset: `cgem` finds no PHY. Driven high through `gpioctl`, the PHY answers at MDIO address 1 ([ethernet.md](ethernet.md)).
- **Edge counting (phase 4).** On GPIO17 as output, edge detection on its own pad: 100 rising edges for 100 pulses with `edge=1`, 100 for 100 toggles with `edge=3`, 50 for 50 pulses with `edge=2`, none after `edge=0`; `dev.rp1.0.intr.0.count` 250, no strays. The same with `hw.rp1.iack=1`. Also on GPIO12 in the PWM function and on GPIO14 as UART TX, GPIO11 as SPI clock ([uart.md](uart.md), [spi.md](spi.md)): the pad input follows any function.

- **End of banks 1 and 2.** Read past the documented end with `rp1peek` (ranges widened for the test): bank 1 entries 6 to 15 and bank 2 entries 20 to 31 read STATUS 0 and CTRL 0, without a bus fault, whereas every implemented entry reads CTRL `0x1f` or `0x9f` or a function value **[M]**. Bank 0 entries 28 to 31 read the same, so the zeros mark "no pin". Banks 1 and 2 therefore hold 6 and 20 entries **[M]**.

## Open items

| Item | Check |
| --- | --- |
| RIO `0x08` and `0x0c` (NOSYNC_IN, SYNC_IN, which is which) | both read the same in every dump; a fast input change would tell |
| GPIO numbering of banks 1 and 2 (28 + entry, 34 + entry) | a write on one pin of each bank seen on the matching header or board net |
| Pin 44 as power LED, polarity | step 9 with the owner watching |
| Pulses per revolution on the tach line (GPIO29) | two fits the measured ratio of 0.95 to 0.97. The Active Cooler's product brief gives a tachometer and a maximum of 8000 RPM +/- 15 % but no pulse count, and names no fan part **[R]** (Pi documentation, "Raspberry Pi Active Cooler" product brief, Specification); check: count the tach edges against a mark on the rotor seen under a strobe or a camera |
| Fan tach path | read PWM1 + `0x3c` at two fan speeds |
| Edge counting between two pins | the jumper check in "Interrupts and edge counting"; on one pin it is done |
