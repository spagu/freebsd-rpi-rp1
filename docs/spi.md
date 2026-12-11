# SPI: the `rp1spi` module

`rp1spi` drives the nine SPI blocks of RP1 as `spibus(4)` controllers. Marks as in [hardware.md](hardware.md): **[R]** read in a source, **[M]** measured on the board, **[U]** unchecked, with the check. Paths `sys/...` are in the FreeBSD 15.1 sources.

## What the datasheet says, and what it does not

RP1 datasheet section 3.6 **[R]** gives only this about the SPI blocks: each is a Synopsys DW_apb_ssi, v4.02a; nine instances, SPI4 and SPI7 configured as slaves, the others as masters; chip-select counts 4, 3, 2, 2, -, 2, 3, -, 2 for SPI0 to SPI8 (SPI0 quad, SPI1 to 3, 5, 6, 8 dual, I/O width); master SSI_CLK is `spiX_sclk`, `SS_[Y]_N` is `spiX_ss_n[y]`, TXD and RXD are `spiX_sio[3:0]`; `pclk` and `sclk` come from `clk_sys`; DDR is not supported; the base addresses are in Table 52, no atomic aliases. Interrupt vectors 19-24 (SPI0-5) and 54-56 (SPI6-8) are in [interrupts.md](interrupts.md).

**The datasheet prints no register map for the SPI block** (no CTRLR0, BAUDR, SER, SR, ISR, IMR, DR, no FIFO depth); it refers to the IP's own documentation and to a Linux driver, and Linux is not used here. Every register offset, field and reset behaviour in `driver/rp1spi/rp1spi_reg.h` is therefore **[U]**: it is the register map of the DW_apb_ssi IP as published in the IP databook, which this repository does not hold. The board checks below turn the load-bearing ones into **[M]**. No allowed source for the map was found: the FreeBSD 15.1 tree has no DesignWare SSI driver, and its only relative, `sys/dev/spibus/controller/rockchip/rk_spi.c:50-83`, agrees on CTRLR0 `0x00`, CTRLR1 `0x04`, the enable register at `0x08`, SCPH bit 6, SCPOL bit 7 and an even divider, but is a different layout from SER on, so it neither confirms nor refutes the rest. Attach refuses a block whose `SSI_VERSION_ID` reads all ones (clock off, reset, PCIe error) with `ENXIO`.

## Registers used **[U]**

Offsets from the block's base (`rp1` hands out a 16 KiB slot at memory rid 0).

| Offset | Register | Use |
| --- | --- | --- |
| `0x00` | CTRLR0 | DFS (3:0) and DFS_32 (20:16) frame size - 1 = 7; SCPH (6) = CPHA; SCPOL (7) = CPOL; TMOD (9:8) = 0 transmit and receive; SSTE (24) = 0 |
| `0x08` | SSIENR | 0 while programming, 1 for a transfer |
| `0x10` | SER | bit n selects chip select n |
| `0x14` | BAUDR | even divider, 2 to 65534 |
| `0x18`, `0x1c` | TXFTLR, RXFTLR | transmit: interrupt at or below; receive: interrupt above |
| `0x20`, `0x24` | TXFLR, RXFLR | FIFO levels |
| `0x28` | SR | BUSY (0) |
| `0x2c`, `0x30` | IMR, ISR | TXE 0, TXO 1, RXU 2, RXO 3, RXF 4 |
| `0x48` | ICR | read clears the interrupts |
| `0x5c` | SSI_VERSION_ID | reads `0x3430322a` ("402*") |
| `0x60` | DR | data window |
| `0xf0` | RX_SAMPLE_DLY | delay in `clk_sys` cycles from the sampling edge to the MISO sample, bits 7:0; written while the block is disabled, 0 on quiesce |

Checks: `SSI_VERSION_ID` is read at attach and a mismatch is printed (`dmesg`); a wrong map shows there first. The loop-back test below proves CTRLR0, BAUDR, SER and DR together. No allowed source prints the DW_apb_ssi register map: the FreeBSD 15.1 tree has no DesignWare SSI driver **[R]**, and the IP databook is not public. The offset and width of RX_SAMPLE_DLY are **[U]**; check: a write and read-back of `0xf0` with the block disabled (all ones reads back as `0xff`) and the 100 MHz loop-back passing with a non-zero delay.

## Design

- Class `spi`, one `rp1spi` per `spi` child of `rp1` (`RP1_IVAR_UNIT` says which block). SPI4 and SPI7 refuse to attach with a message (`ENXIO`).
- One child `spibus` (`sys/dev/spibus/spibus.c:275`, `DRIVER_MODULE(spibus, spi, ...)`); `spigen(4)` attaches to it by hint and gives `/dev/spigen*`.
- `spibus_transfer` (`sys/dev/spibus/spibus_if.m`): the transfer is one stream of 8-bit frames, `tx_cmd` then `tx_data`; the received frames fill `rx_cmd` then `rx_data`. tx and rx sizes must be equal (`EINVAL` otherwise), as `spigen` and the other controllers assume. A NULL rx buffer drops the frames, a NULL tx buffer sends zeros.
- Chip select, mode and maximum clock come from `spibus_get_cs`, `spibus_get_mode`, `spibus_get_clock`. A clock of 0 means 1 MHz. The divider is the smallest even value of at least 2 that does not exceed the request (`rp1spiDivider`); a request below clk / 65534 gives `EINVAL`.
- Refused with an errno: `SPIBUS_CS_HIGH` (the controller's `ss_n` is active low; a high-active chip needs a GPIO as chip select, not done here) gives `EINVAL`; `SPI_FLAG_KEEP_CS` gives `EOPNOTSUPP` (disabling the block drops `ss_n`). The chip-select delay ivar is not used.
- Input clock: `rp1ClockRate(RP1_CLK_SYS)`; while rp1 cannot say (`ENOENT`, `ENXIO`, [clocks.md](clocks.md)) the datasheet's typical 200 MHz **[R]** is used, with an attach message and `dev.spi.N.clkFallback=1`. On the board **[U]**: compare the clock on a scope or with the loop-back at a high rate against `clkHz`.
- FIFO depth is probed at attach: the first value written to TXFTLR that does not read back as written. A result outside 2 to 256 gives 8 and the module continues at that size. **[U]**: shown at attach and in `dev.spi.N.fifoDepth`; the IP databook value for RP1 is not in the repository.
- FIFO accounting (`rp1spiTxBudget`): every frame sent comes back, so at most `depth` frames are in the two FIFOs together and the receive FIFO cannot overflow.
- One transfer at a time: `sc->busy` under a mutex, the next caller sleeps; a caller that passes `SPI_FLAG_NO_SLEEP` (it may be an ithread) gets `EBUSY` instead. Detach waits for the running transfer and refuses new ones.
- Interrupt: RP1 vector of the block (rid 0, shareable; [interrupts.md](interrupts.md)), ithread handler. Transmit interrupt at half the FIFO while frames wait, receive interrupt above `min(depth / 2, frames out) - 1` so the last frames always announce themselves, overflow and underflow end the transfer with `EIO`. When `bus_setup_intr` or the allocation fails, or the caller passes `SPI_FLAG_NO_SLEEP`, the transfer polls the FIFOs instead (`dev.spi.N.polled`). C1 for RP1 interrupts is **[U]** ([interrupts.md](interrupts.md)): without it a transfer takes the 10 ms slice below.
- Safety net: while waiting for the interrupt the FIFOs are also served every `hz / 100` ticks, so a missed interrupt, or a receive threshold the block ignores while enabled **[U]**, costs at most 10 ms per slice, not the transfer.
- Timeout: twice the line time plus 100 ms; `ETIMEDOUT`, the block is stopped and the next transfer starts clean.
- Frames are 8 bits. With SCPH = 0 (modes 0 and 2) the IP can toggle `ss_n` between frames; SSTE = 0 asks for it to stay low **[U]**. Check: a logic-level view of `ss_n` during a multi-byte transfer in mode 0; if it toggles, the 8-bit frame must become a wider frame (DFS_32 up to 32 bits) in a later change. Separately, a transfer longer than the FIFO depth can let the transmit FIFO run empty between refills (at 25 MHz and depth 8 the FIFO lasts about 2.6 us, less than an interrupt's latency), and the IP may then raise `ss_n` mid-transfer **[U]**. Check: a logic-level view of `ss_n` during a transfer of 64 bytes or more, interrupt and polled.

## Start and stop

| Start step | Mirrored stop step |
| --- | --- |
| mutex; refuse SPI4 and SPI7 | destroy the mutex |
| allocate and check the register slot | release it |
| quiesce (IMR, SER, SSIENR = 0), version check, FIFO depth probe | quiesce again |
| input clock | none (read only) |
| interrupt: allocate rid 0, `bus_setup_intr`; on failure polled mode | teardown, release |
| sysctls in a context of their own | context freed first in detach |
| add `spibus` child, `bus_attach_children` | `bus_generic_detach` first: fails while `spigen` is open, nothing undone |

Detach after a failed attach is safe: each stop step checks whether its start step happened.

## Precondition: pin muxing

`rp1spi` does not touch the pins. Before use the header pins must have their SPI function, set with `sysctl dev.gpio.N.pin.J.func=0` for GPIO7 to 11 ([gpio.md](gpio.md), "Pin function interface"; `funcname` reads `SPI0_CSn[1]`, `SPI0_CSn[0]`, `SPI0_SIO[1]`, `SPI0_SIO[0]`, `SPI0_SCLK`). The pins ([gpio.md](gpio.md), "Header map"): SPI0 is GPIO11 SCLK, GPIO10 SIO0 (MOSI), GPIO9 SIO1 (MISO), GPIO8 CS0, GPIO7 CS1, all alt0 **[R]**.

## sysctls

`dev.spi.N.`: `unit`, `fifoDepth`, `clkHz`, `clkFallback`, `rxSampleDelay`, `polled`, `transfers`, `failures`, `timeouts`.

`dev.spi.N.rxSampleDelay` (also a loader tunable of the same name) sets how many `clk_sys` cycles (5 ns at 200 MHz) after its own sampling edge the controller samples MISO, through RX_SAMPLE_DLY. Values 0 to 255, more gives `EINVAL`; default 0, no delay; a change applies from the next transfer **[R]** (`rp1spiRxDelay` in `rp1spi_logic.c`, `rp1spi_xfer.c`). Which value makes 100 MHz hold is **[U]**; check: step 3 at 100 MHz with the delay stepped from 0 to 6, then 1 to 50 MHz again with the chosen value.

## Board test: loop-back

Setup: SPI0 pins muxed (above), the `spigen` hints set with `kenv` (one variable per call) before `rp1spi` is loaded, since `spibus` reads them when it attaches; jumper GPIO10 (MOSI) to GPIO9 (MISO), `rp1`, `rp1spi`, `spibus` and `spigen` loaded, `/etc/rc.conf` unchanged, hint `hint.spigen.0.at="spibus0"`, `hint.spigen.0.cs=0`, `hint.spigen.0.clock=1000000`, `hint.spigen.0.mode=0` (set with `kenv` before loading `spigen`, nothing written to files).

1. `dmesg`: `SSI_VERSION_ID` line absent (match), FIFO depth printed, polled or interrupt printed.
   The transfers of steps 2 and 3 run through `tools/spilb` (`make -C tools/spilb`, then `kldload spigen`): `tools/spilb/spilb /dev/spigenB.C mode hz size rounds [mmap]`, with mode 0 to 3, hz the clock in Hz, size 1 to 1048576 bytes per transfer, rounds the number of transfers, and `mmap` for the mmap transfer. Each round sends one random command byte and size random data bytes and compares what comes back; the tool prints `mode=M hz=H size=S [mmap] equal=E of R usec=T` and exits 0 when every round was equal, 3 when not, 1 on a system error, 2 on bad arguments. With `SPILB_DUMP` in the environment the first mismatching round prints the first bytes sent and received **[R]** (`tools/spilb/spilb.c`; arguments, pattern, comparison and report are covered by the host test). It builds on FreeBSD 15.1 arm64 and, without a `spigen` device, exits 1 at open and 2 without arguments **[M]**. A transfer through it has not run **[U]**; check: one run with the wire (all rounds equal) and one without (exit status 3).
2. For each of the sizes 1, 7, 8, 9, 32, 33, 255, 4096 bytes and each mode 0 to 3: send a pseudo-random pattern through `spigen` (`SPIGENIOC_TRANSFER`, tx and rx the same size) and compare. Count: 8 sizes x 4 modes = 32 transfers, 32 of 32 must be identical byte for byte. Then the same 8 sizes in mode 0 through `SPIGENIOC_TRANSFER_MMAP` (data part only): 8 of 8.
3. Rates: 1, 10, 25 MHz and the highest the input clock gives; 4 x 8 transfers of 4096 bytes, all identical; note the highest rate at which the loop-back holds.
4. Interrupt versus poll: `dev.spi.0.polled` 0 and 4096 bytes in under 100 ms means the interrupt works; otherwise (C1) polled is expected and `timeouts` stays 0.
5. Chip-select count: with a scope or logic analyser on CS0 and CS1 that only the selected line falls during a transfer.
6. Stop: `kldunload spigen`, `kldunload rp1spi` 20 of 20 times with the fan still running; `kldload` again and repeat step 2 once.
7. Refusals: `SPI4`/`SPI7` message in `dmesg`; a child with `cs` 4 on SPI0 gives `EINVAL`.

## Board results

All **[M]**, Pi 5, `rp1fan` running. The first five items ran without a jumper (what the controller sends was counted on its own pins), the loop-back items with header pin 19 (GPIO10, MOSI) wired to pin 21 (GPIO9, MISO). The loop-back transfers ran through a small `spigen(4)` test program (random pattern, `SPIGENIOC_TRANSFER` with one command byte, compare), the scratch version of what is now `tools/spilb`.

- **Step 1.** SPI0 to 3, 5, 6 and 8 attach (`spi0` to `spi8`, `spibus0` to `spibus6`); no `SSI_VERSION_ID` mismatch is printed; each reports `FIFO 64` and interrupt mode, chip selects 4, 3, 2, 2, 2, 3, 2 as the datasheet gives. SPI4 and SPI7: "slave-only block; not attached" (step 7, first half).
- **Clock and divider.** `/dev/spigen0.0` (CS0, hints as above), GPIO7 to 11 in function 0. 1024 bytes asked at 10 kHz: 8192 of 8192 rising SCLK edges counted on GPIO11, 0.82 s; at 20 kHz 0.41 s. With the divider `rp1spi` computes from 200 MHz (20000 and 10000) that is a `clk_sys` of 200 MHz; BAUDR, SER, SSIENR and DR at the offsets of `rp1spi_reg.h` work, since a transfer only runs with all four right.
- **Chip select.** CS0 falls once for a 64-byte transfer at 1 MHz (edge counter on GPIO8). A 4096-byte transfer at 25 MHz completes (MISO open, 4096 zero bytes back); CS during it was not watched.
- **Interrupts.** Vector 19 counts one interrupt per transfer; `polled` 0, `timeouts` 0, `failures` 0.
- **Cycles.** 20 of 20 load and unload cycles of all seven modules together, fan running.
- **Step 2, loop-back.** Sizes 1, 7, 8, 9, 32, 33, 255 and 4096 bytes in modes 0 to 3 at 1 MHz: 32 of 32 identical. Through `SPIGENIOC_TRANSFER_MMAPPED` (command length 0) in mode 0: 8 of 8.
- **Step 3, rates.** 16 transfers of 4096 bytes per rate, modes 0 and 3: 1, 10, 25, 33.3 and 50 MHz all 16 of 16. At 100 MHz (divider 2) 0 of 16, with `failures` 0: every received byte is the sent one shifted right by one bit, its top bit the low bit of the byte before (sent `c9`, received `64`). The controller samples MISO one clock early at that rate; an RX sample delay (DW_apb_ssi `RX_SAMPLE_DLY`, offset not confirmed **[U]**) would be the fix. The highest rate that holds is 50 MHz.
- **Step 4, interrupt.** `polled` 0 and 4096 bytes at 1 MHz in 32.8 ms (32.78 ms on the wire, so the 200 MHz `clk_sys` assumption holds at divider 200); `timeouts` 0.
- **Step 5, chip selects** (edge counter, falling edges): five 64-byte transfers on CS0 move GPIO8 by 5 and GPIO7 by 0; five on CS1 move GPIO7 by 5 and GPIO8 by 0. Four 4096-byte transfers on CS1 in mode 3 at 10 MHz move GPIO7 by 4: CS stays low across the transfer in mode 3. Mode 0 over a long transfer (the SSTE question above) is not watched.
- **Step 6, cycles with the loop-back.** 20 of 20 `kldunload spigen; kldunload rp1spi; kldload` cycles with one 4096-byte transfer each, then step 2 again 32 of 32; fan running.
- **Step 7, refusal.** A `spigen` child hinted at `cs` 4 on SPI0 attaches as `/dev/spigen0.4`; its transfer returns `EINVAL`.
