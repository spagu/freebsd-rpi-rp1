# RP1 GPIO and the 40-pin header

Register layout of RP1's pin control, the header map and the other RP1 pins the board uses. Marks and source names as in [hardware.md](hardware.md); `RP1 datasheet` sections 3.1 and 3.3.

## Banks

RP1 has 28 user GPIOs, GPIO0 to 27, in bank 0 (`IO_BANK0`), which implement the 40-pin header; `IO_BANK1` and `IO_BANK2` are "reserved for internal use" **[R]** (RP1 datasheet, section 3.1). Offsets are from the RP1 base **[R]** (RP1 datasheet, Table 2).

| Bank | Pins | Pin control | RIO data | Pads | Interrupt enable / status |
| --- | --- | --- | --- | --- | --- |
| 0 | GPIO0 to 27 | `0xd0000` | `0xe0000` | `0xf0000` | `+0x11c` / `+0x124` |
| 1 | see below | `0xd4000` | `0xe4000` | `0xf4000` | as bank 0 **[U]** |
| 2 | see below | `0xd8000` | `0xe8000` | `0xf8000` | as bank 0 **[U]** |

Bank 2 pin control and pads are **[M]** (fan module, entry 11 of bank 2). The datasheet documents bank 0 only. The pin count of banks 1 and 2, and the numbering that makes them GPIO28 to 33 and GPIO34 to 53 (54 pins in all), is **[U]**; the fan module's name GPIO45 for entry 11 of bank 2 fits it. On the board, entries 0 to 5 of bank 1 and 0 to 19 of bank 2 all hold a FUNCSEL of `0x1f` or a function (table below) **[M]**; the entries after them were not read, so the end of each bank is still **[U]**. Check, read only: read one entry past each end; an entry past the end is expected to read 0.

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

`rp1gpio` selects the alternate function of bank 0 pins (GPIO0 to 27) with the register writes of "Setting a function" above **[R]** (RP1 datasheet, Tables 4, 8 and 21); not run on the board. Banks 1 and 2 are never changed, so the fan pin GPIO45 stays as it is.

- Function names are the cells of Table 4 (`driver/rp1gpio/rp1gpio_funcs.h`), a0 to a8 = FUNCSEL 0 to 8. A cell the datasheet leaves empty is reserved and refused (`EINVAL`), as is a6 (`PROC_RIO`, RP1's own processors) and FUNCSEL 31 (no function). a5 is plain GPIO (`SYS_RIO`).
- Setting a pin: the pad gets IE on and OD off, then CTRL gets OUTOVER = 0, OEOVER = 0 and FUNCSEL = n, under the driver's mutex. Pulls, drive, Schmitt, slew and the interrupt bits are left as they are; a pin that needs a pull (I2C) gets it first with `gpioctl -c J IN PULLUP` (which also selects a5), then the mux write, which keeps the pull **[U]** (check on the board: read the pad before and after).
- Sysctl, for board tests: `sysctl dev.gpio.N.pin.J.func` reads the FUNCSEL of pin J and writes a new one (`sysctl dev.gpio.0.pin.14.func=4` puts GPIO14 on UART0 TX); `dev.gpio.N.pin.J.funcname` is the datasheet name of the current function, `reserved` for an empty cell, `NULL` for 31. N is the unit of the `gpio` child of `rp1`.
- Kernel interface for other modules (`driver/include/rp1gpio.h`, `MODULE_DEPEND(mod, rp1gpio, 1, 1, 1)`): `rp1gpioDevice()` returns the attached `rp1gpio` controller found in devclass `gpio` (NULL if none), `rp1gpioPinFunc(dev, pin, funcsel)` sets, `rp1gpioPinGetFunc(dev, pin, &funcsel)` reads.
- `gpio(4)` stays consistent: `setflags` with INPUT or OUTPUT writes FUNCSEL 5 with the overrides cleared (the same CTRL arithmetic as a function write), so `gpioctl -c J IN` takes a pin back to plain GPIO; pull-only flags leave the function alone.
- Detach: attach records CTRL, pad and RIO OE of all 28 pins; detach puts OE, FUNCSEL, the two overrides, IE, OD and the pulls back for each pin whose function or flags were set (`gpioctl -c` counts too; other bits stay), and the IRQMASK bits the firmware left on every bank 0 pin, after the edge sysctls and counters are stopped.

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

What `rp1gpio` does (`driver/rp1gpio/rp1gpio_intr.c`; not run on the board):

- At attach it clears every bank 0 bit of `PCIE_INTE`, allocates `SYS_RES_IRQ` rid 0 (vector 0) from `rp1` and sets up one filter. Without the vector, for example because `rp1` has no `PINT`, the pins work as before and only edge counting is refused (`ENXIO`).
- `sysctl dev.gpio.N.pin.J.edge=M` for a bank 0 pin J (0 to 27): M = 0 none, 1 rising (IRQMASK edge high), 2 falling (edge low), 3 both. The pin's `PCIE_INTE` bit is cleared, IRQMASK set to the plain edge bits only (level and filtered sources off), the latch reset, and the `PCIE_INTE` bit set again for M > 0; under the driver's mutex, as other CTRL writes. Pins 28 to 53 get no such sysctl, so banks 1 and 2 and the fan pin are never touched.
- The filter reads `PCIE_INTS`, keeps the pins it enabled, writes IRQRESET for each through the CTRL SET alias and adds one to `dev.gpio.N.pin.J.edges`. Edges that arrive between the read and the reset of the same pin are counted once.
- The pin has to be an input with its pad's input enabled for the edge detector to see it; `gpioctl -c J IN` does that (see "Pads").
- Detach: the sysctls go first, then every enabled pin is set back to 0, then the handler and the vector go.

Not through `gpio(4)` interrupt flags: `gpioc` and `gpio_alloc_intr_resource` map pin interrupts through an INTRNG interrupt controller (`sys/dev/gpio/gpiobus.c:95-115`) **[R]**, and `rp1gpio` cannot be one, because `intr_pic_deregister()` panics in 15.1 ([bus-design.md](bus-design.md)).

Board check, phase 4: jumper GPIO17 (pin 11) to GPIO27 (pin 13); `gpioctl -c 27 IN`, `gpioctl -c 17 OUT`; `sysctl dev.gpio.N.pin.27.edge=1` (N the unit of the `gpio` child of `rp1`); toggle 17 one hundred times; expect `dev.gpio.N.pin.27.edges` 100 and `dev.rp1.0.intr.0.count` at least 1; `sysctl dev.gpio.N.pin.27.edge=0`.

## RIO data block

Base is the RIO address of the bank. The datasheet names four registers, `RIO_OUT`, `RIO_OE`, `RIO_NOSYNC_IN` (input sampled directly) and `RIO_SYNC_IN` (input through a two-stage synchroniser to `clk_sys`), one bit per pin, with SET, CLEAR and XOR aliases **[R]** (RP1 datasheet, section 3.3). It gives no offsets.

| Offset | Register |
| --- | --- |
| `0x00` | OUT **[U]** |
| `0x04` | OE **[U]** |
| `0x08` | NOSYNC_IN **[U]** |
| `0x0c` | SYNC_IN **[U]** |

The offsets assume the order of section 3.3 at 4-byte steps. The firmware's state fits them ("As the firmware leaves the pins" above) **[M]**, without telling OUT from OE or the two inputs apart. Check on the board: with a header pin jumpered to another, set the first as output through `0x04` and `0x00`, and read `0x08` and `0x0c` of the second.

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
| 32 (bank 1, entry 4) | Ethernet PHY reset, active low | **[U]**; with no Ethernet driver the entry has FUNCSEL `0x1f` and RIO OE bit 4 is 0 **[M]**, so the firmware does not drive it. The only bank 1 pin it drives is entry 0 (GPIO28), high **[M]**. Check: read bank 1 again while `rp1eth` has the link up |
| 44 (bank 2, entry 10) | power LED "PWR" | **[U]**; entry 10 has FUNCSEL 5 and RIO OE and OUT bit 10 set, a driven high output **[M]**. Check: the LED's state at the same time, or toggle the bit once with the owner watching |
| fan tach | the fan connector has a tach line (Pi documentation) | which pin, and whether PWM1 + `0x3c` holds a speed, is **[U]**; the datasheet lists `0x3c` as `CHAN2_PHASE` (Table 25). Check: read PWM1 + `0x3c` at two fan speeds |

Which pin drives the activity LED "ACT", and whether it is an RP1 pin at all, is in no allowed source read **[U]**; check: look for a bank 1 or 2 RIO output that follows disk activity.

## Open items

| Item | Check |
| --- | --- |
| RIO offsets of OUT, OE, NOSYNC_IN, SYNC_IN | jumpered pin, see above |
| End of banks 1 and 2 | read one entry past entries 5 and 19 |
| Pins 32 and 44 as PHY reset and power LED | the reads in the table above |
| Fan tach path | read PWM1 + `0x3c` at two fan speeds |
| Edge counting on bank 0 | the jumper check in "Interrupts and edge counting" |
| Function write, restore at detach, pulls kept | the check in "Pin function interface" |
