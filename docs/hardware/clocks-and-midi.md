# Clocks and MIDI timing

Evidence is from the boot ROM analysis in `boot-rom.md` (Task 5). All ROM
addresses are in Ensoniq's `mirage.bin`, mapped at `$F000`.

## Two clocks: CPU 1 MHz, VIA and ACIA 2 MHz

The 5503 DOC makes the system clocks from the 8 MHz master:

| Signal | Rate | Drives |
|---|---|---|
| E, Q | 1 MHz (master / 8) | the 6809E |
| CAS (and RAS) | 2 MHz (master / 4) | DRAM, VIA Phi2 (pin 25), ACIA E (pin 14) |

The CPU uses the bus while E is high and the DOC while E is low, so neither ever
waits for the other. **An instruction cycle is therefore 1 us, but a VIA timer
count is 0.5 us.** `clocks.h` has both: `kCpuClockHz` (1 MHz) and `kBusClockHz`
(2 MHz). Emulated time (`Machine::cycles()`, the devices, the CLI trace) counts
0.5 us **ticks** of the 2 MHz clock, and each CPU cycle advances it by two
(`kTicksPerCpuCycle`).

Evidence:

- The 5503 data sheet: E and Q are 1 MHz and RAS and CAS 2 MHz from an 8 MHz clock.
- The expansion-port sheet: "1.0 MHz Master Bus Clock of Microprocessor".
- The DSK-8 digital schematic (1985): VIA pin 25 and ACIA pin 14 are on CAS, the
  6809E's E and Q come from the DOC.
- Sampling rates that the author of the Orovela OS measured on a real Mirage:
  3418.8, 6349.2, 10256.4 and 15503.9 Hz. The same disk in the emulator gives
  3418.5, 6348.0, 10254.8 and 15502.3 Hz with a 1 MHz CPU. With a 2 MHz CPU it does
  not match. Test: `machine CPU speed: a T1-paced sampling loop runs at the measured
  rates`.
- MASOS switches to unrolled sampling loops below 28 us: the plain loop is 28 CPU
  cycles long.

Until 2026-12-26 the emulator ran the CPU at 2 MHz. It had taken the VIA's Phi2,
proved to be 2 MHz below, for the CPU's E clock.

## The MIDI bit clock

The ACIA has no crystal of its own. Its transmit and receive clocks come from
VIA port B bit 7, which is the output of VIA timer 1.

| Setting | Value | ROM evidence |
|---|---|---|
| VIA ACR | `$CC` | `$F16B`. ACR7-6 = 11: T1 free-runs with a square wave on PB7. |
| VIA T1 latch | `$0000` | `$F17D-$F186`: T1L-L, T1L-H, T1C-L, T1C-H all cleared. |
| ACIA control | `$95` | `$F152`, at OS hand-off. CR1-0 = 01: divide by 16. CR4-2 = 101: 8 data bits, no parity, 1 stop bit. CR7 = 1: RX IRQ on. CR6-5 = 00: TX IRQ off, RTS low. |
| ACIA reset | `$03` | `$F1A6`, and again at `$F541` / `$F548`. |

A 6522 in T1 free-run mode with latch N toggles PB7 every N+2 Phi2 cycles. With
N = 0 that is every 2 cycles, so one PB7 period is 4 cycles: **PB7 = Phi2 / 4**.

The ACIA divides that by 16, which gives **Phi2 / 64**. For the MIDI rate of
31,250 baud:

    Phi2 = 31,250 x 64 = 2,000,000 Hz

So the VIA's Phi2 is 2 MHz (`kBusClockHz` in `clocks.h`). It is CAS, not the CPU's
E clock. MAME clocks its VIA at 3 MHz, which would give 46,875 baud, so MAME is
wrong here.

## Byte time

A MIDI byte on the wire is 10 bits (start, 8 data, stop):

    10 / 31,250 = 320 us = 640 ticks at 2 MHz

`kMidiByteSeconds = 10.0 / 31250.0` in `clocks.h`. `Machine` derives its
per-byte cycle count from `kMidiByteSeconds * kBusClockHz`.

## How the emulator uses it

- The PB7 bit clock is **not** emulated. `Machine` instead delivers one queued
  MIDI byte to the ACIA every 640 ticks of emulated time, whatever the ACIA's
  divide setting. With the ROM's `$95` setting the two agree.
- The first byte queued onto an idle line arrives one byte time after it is
  queued. Later bytes follow back to back.
- If the OS has not read the previous byte when the next one arrives, the ACIA
  sets OVRN and the new byte is lost, as on hardware. The host-side queue itself
  is unbounded.
- The MIDI interface ties CTS and DCD active, so status bits 2 (DCD) and 3
  (CTS) read 0. After `$03` then `$95` the status register reads `$02` (TDRE).
- The ACIA IRQ output is wired to the CPU **FIRQ** line.
- Transmit is double-buffered and paced, as on a 6850. A write to `$E101` goes
  to the holding register (TDRE=0). When the shift register is idle the byte
  moves to it at once (TDRE=1 again) and `Machine::onMidiOut(byte, cycle)`
  fires; `cycle` is `Machine::cycles()` when the byte starts on the wire. The
  shift register stays busy for one byte time (640 ticks), then the held
  byte, if any, follows. A write while TDRE=0 replaces the held byte, which is
  lost. The TX interrupt (CR6:5 = 01) follows TDRE, which matters to the OS: it
  writes `$B5` (TX IRQ on) when it queues bytes and `$95` when its queue is
  empty. Master reset empties both registers. The holding byte, its full flag and
  the shifter's cycles left are part of the snapshot (version 2).
- The test `machine paces 1000 MIDI bytes ...` runs a ROM program that sets up
  the ACIA with `$95`, polls RDRF and stores each byte. All 1,000 bytes (including
  `F8` and `FE`) arrive in order with no OVRN, in 1000 x 640 ticks +/- one byte.

## Checked in Task 9: the OS keeps the boot ROM's settings

The OS (SND-A01) reprograms the VIA timer and the ACIA, but with the same
values, so the MIDI rate stays 31,250 baud and the pacing above holds.

| OS address | Write | Meaning |
|---|---|---|
| `$9F80-$9F8E` | ACR `$CC`; T1L-L, T1L-H, T1C-L, T1C-H cleared | T1 free-run on PB7, latch 0, as the ROM |
| `$A07E-$A085` | ACIA `$03`, then `$95` | master reset, then RX IRQ, 8N1, divide by 16, as the ROM |
| `$A14B-$A14D` | ACIA `$B5` | queueing a byte to send: the same, plus the TX interrupt (CR6-5 = 01) |
| `$A1D3-$A1D5` | ACIA `$95` | transmit queue empty: TX interrupt off again |
| `$F541` (ROM, called from `$9F6B`/`$9F71`) | ACIA `$03` | reset before the re-init above |

The divide bits (CR1-0 = 01) are the same in every value the OS writes, and no
other write to T1 (`$E204-$E207`), the ACR (`$E20B`) or `$E100` was executed.
(T2, `$E208/$E209`, is reloaded by the 400 Hz tick `$F4DF` and `$F52D`; it does
not affect PB7.) Evidence: every PC
executed after `$800E` in a 100 s boot of SND-A01, disassembled and filtered
for `$E1xx`/`$E2xx` operands (indexed accesses through a pointer register
would not show up this way; none of the OS's VIA/ACIA accesses seen use one).
In that run `$9F80` and `$A07E` execute at 98.07 s, after the sound load, and
`$A14B` at 70.27 s, when the OS sends its first 5 MIDI bytes. (Times from Task 9's
model; the current boot timeline is in `boot-rom.md` 13.6.)
