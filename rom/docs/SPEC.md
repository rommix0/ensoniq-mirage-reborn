# Replacement boot ROM: interface specification

Date: 2026-12-19. Status: approved by the owner, 2026-12-19.

This document says what a replacement for the Ensoniq Mirage's 4 KB boot ROM must
do. It describes behaviour only: what each entry point takes, returns and
changes. It contains no code from the original ROM and does not describe how the
original is written. It is meant to be the **only** Mirage-specific document the
implementer needs.

## 1. Rules for the implementer

The author of this document has read the original ROM. The implementer must not
have, and must work in a separate session or be a separate person.

**May use:**

- this document;
- data sheets: 6809, 6522, 6850, WD1772, Ensoniq 5503 (DOC), CEM3328;
- `mirfmt.txt` (disk layout) and the Mirage user and service manuals;
- the emulator as a black box: `mirage_cli run --rom <new ROM>`, always with an
  explicit `--rom`, and `--trace` limited to what the new ROM itself executes.

**Must not use:**

- `mirage.bin`, any other Mirage ROM dump, or `mirage_cli disasm` on one;
- `docs/hardware/`, `docs/plans/`, the other files in `docs/specs/`, `tests/`,
  or this repository's git history (they quote the original);
- disassemblies of the Mirage operating systems;
- the conversation or notes of the analysis session.

**Questions** go to the analysis side in writing. The answer is an edit to this
document, never a code excerpt. Failures found by comparing with the original are
reported back as behaviour ("the cutoff is never written for voice 3"), never as
a listing.

**Work in a folder outside this repository** that holds only copies of permitted
material: this document, the data sheets, the manuals, the test disks, and
`mirage_cli.exe` on its own. The `dist/` folders contain `mirage.bin` beside the
program, so do not copy them whole.

Keep a short log of sources consulted, and commit the work in steps.

Numbers: `$` is hexadecimal; bit 0 is the least significant; words are
big-endian. "Cycle" is one CPU cycle, of the 1 MHz E clock (1 µs).

**Corrected 2026-12-26:** this said 2 MHz (0.5 µs), which was wrong. Only the VIA and the
ACIA run at 2 MHz; a VIA timer count is 0.5 µs. Cycle counts for code are unchanged, but
they last twice as long as was thought, so the times in 3.3, 5.5, 6.5, 6.6 and 10 were
corrected. In the emulator's `--trace`, the first column counts 0.5 µs ticks: **two per
cycle**. Emulator builds from before the correction run the CPU at 2 MHz.

## 2. What the ROM is for

1. At power-on it starts the hardware, loads an operating system (OS) from the
   floppy disk into RAM and jumps to it.
2. Afterwards the running OS calls routines and reads tables in the ROM **at
   fixed addresses**. Those addresses are the compatibility interface and cannot
   move. Everything else about the layout is free.

Software it must support, unchanged: Ensoniq OS 3.2 and MASOS, Ensoniq's pre-3.0
OS disks, Triton's Soundprocess OS, and Ensoniq's formatter disks.

## 3. Hardware reference

### 3.1 Memory map

| Range | Contents |
|---|---|
| `$0000-$7FFF` | A 32 KB window onto the 128 KB sample RAM. VIA PB1-PB0 select the quarter. |
| `$8000-$BFFF` | 16 KB program RAM |
| `$C000-$DFFF` | Expansion port |
| `$E100-$E101` | 6850 ACIA (MIDI): control/status, data |
| `$E200-$E20F` | 6522 VIA, registers in the standard order |
| `$E400-$E41F` | Filter control voltages (3.4) |
| `$E800-$E803` | WD1772: command/status, track, sector, data |
| `$EC00-$ECFF` | 5503 DOC, registers `$00-$FF` |
| `$F000-$FFFF` | This ROM |

### 3.2 VIA port pins

| Pin | Direction | Meaning |
|---|---|---|
| PB1-PB0 | out | Sample RAM quarter |
| PB3-PB2 | out | A/D input select: 0 = voice mix (compressed), 1 = line, 2 = pitch wheel, 3 = mod wheel |
| PB4 | out | Drive select and motor, **active low** (0 = on) |
| PB5 | in | DOC sync |
| PB6 | in | 1 = a disk is in the drive. A plain level, independent of head movement |
| PB7 | out (timer 1) | Clock for the ACIA |
| PA2-PA0 | out | Display segment select, 0..7 = a, b, c, d, e, f, g, decimal point. Also the keypad column |
| PA3 | out | Left digit enable, **active low** |
| PA4 | out | Right digit enable, **active low** |
| PA7-PA5 | in | Keypad rows |

Only one segment number is selected at a time, so a digit pattern is shown by
scanning the eight segments repeatedly.

### 3.3 Interrupt lines

| Source | CPU input |
|---|---|
| WD1772 INTRQ (command complete) | NMI |
| WD1772 DRQ (byte ready or wanted) | IRQ |
| VIA, DOC | IRQ |
| ACIA | FIRQ |

At 250 kbit/s a data byte is due every 32 cycles (32 µs). On a 6809, `SYNC` with I and F
set resumes on an interrupt line without vectoring, which is a convenient way to
wait for DRQ.

A Type I, II or III command ends with INTRQ. Force Interrupt `$D0` ends any
command without INTRQ. The chip's own motor spin-up is not used: PB4 controls the
motor, so commands are issued with the spin-up sequence disabled. Use the 6 ms
step rate.

### 3.4 Filter control voltages

One 8-bit DAC feeds 16 sample-and-holds: a cutoff and a resonance for each of 8
voices. A write to `$E400 + offset` addresses voice `offset & 7`:

| Address | Effect |
|---|---|
| `$E400-$E407` | Strobe cutoff and resonance of the voice |
| `$E408-$E40F` | Strobe resonance |
| `$E410-$E417` | Strobe cutoff |
| `$E418-$E41F` | Load the DAC only |

A strobed sample-and-hold takes the value the DAC held **before** that write. So to
set a voltage, write the value to `$E418 + voice` first, then write the same value
to the strobe address.

### 3.5 DOC registers used here

| Register | Meaning |
|---|---|
| `$00-$1F`, `$20-$3F` | Frequency low, frequency high, per oscillator |
| `$40-$5F` | Volume |
| `$80-$9F` | Wavetable pointer |
| `$A0-$BF` | Control |
| `$C0-$DF` | Bank select / table size / resolution |
| `$E0` | Interrupt status. Reading it clears the reported interrupt |
| `$E1` | Oscillator enable |
| `$E2` | A/D converter. A read returns the conversion started by the **previous** read and starts a new one, so discard the first read after a change of input. A conversion takes 26 DOC clocks (3.25 µs) |

Voice `v` (0..7) uses oscillators `4v` to `4v+3`.

### 3.6 Disk

80 tracks, one side. Each track has sectors 0-4 of 1024 bytes and sector 5 of 512
bytes.

## 4. Shared RAM

`$8000-$8007` is a parameter block shared between the ROM's disk routines and the
OS. It must survive loading the OS (5.3).

| Address | Use |
|---|---|
| `$8000` | The last WD1772 command issued. Written **before** the command goes to the chip |
| `$8001` | Retry counter. Section 6.2 says which routines may change it |
| `$8002` | Track: the seek target, and the current track |
| `$8003` | Sector number |
| `$8004-$8005` | Buffer address |
| `$8006` | Result. 0 = success, otherwise the masked status (6.1) |
| `$8007` | Error code for the display: 0 none, 6 unreadable disk, 7 no disk |

`$8008`, `$800B` and `$800E` hold jumps supplied by the OS: IRQ, FIRQ and the OS
entry point.

During boot the ROM may use `$BE00-$BFFF` freely. **After the hand-off the OS owns
all RAM.** A routine called by the OS may use only registers, the stack and the
parameter block. Two exceptions: the tick timers (6.4) and the display routine
(6.6).

Stack use by a called routine, beyond its return address: at most 20 bytes for
disk routines (12 of them are the NMI frame), at most 8 for the others.

## 5. Boot

### 5.1 Vectors

| Vector | Target |
|---|---|
| `$FFFE` RESET | The reset entry (5.2) |
| `$FFFC` NMI | Command-complete handler (6.1) |
| `$FFF8` IRQ | `$8008` |
| `$FFF6` FIRQ | `$800B` |
| `$FFFA` SWI, `$FFF4` SWI2, `$FFF2` SWI3, `$FFF0` reserved | The reset entry |

### 5.2 Reset

1. If `$C000-$C00F` contains the bytes `00 01 02 ... 0F`, jump to `$C010`. This is
   the expansion cartridge hook. Touch no hardware before this test.
2. Otherwise do a cold start. The cold start is also an entry point in its own
   right, at `$F0F0`: Soundprocess jumps there to reboot the machine. Assume
   nothing about registers, interrupt masks, the direct page or the devices.

### 5.3 Cold start

1. Mask IRQ and FIRQ. They stay masked until after the hand-off.
2. Motor off. Set cutoff and resonance of all 8 voices to 0.
3. Stack at `$BF80`.
4. Fill all 128 KB of sample RAM with `$7F`. (Zero bytes would halt an oscillator.)
5. Initialise the devices to the state in 5.4, with all interrupt sources off, and
   clear the parameter block.
6. Motor on, and wait at least 0.5 s.
7. If PB6 is 0: motor off, error 7, show it (5.5), and go to step 5.
8. Load the OS:
   - Restore the head to track 0.
   - Read tracks 0 and 1, sectors 0 to 5 in order, to `$8000-$ABFF`.
   - Read sector 5 of tracks 2 to 10 in order, to `$AC00-$BDFF`.
   - The first 8 bytes of track 0 sector 0 must **not** end up in `$8000-$8007`.
     Bytes 8 onwards go to `$8008` onwards.
   - Read track 11 sector 5 to a scratch area and copy its first 29 bytes to
     `$8011-$802D`. This is the OS's saved configuration. If sample RAM is the
     scratch area, put it back to `$7F`.
   - Use the retry behaviour of 6.2 for every seek and read.
9. Motor off. If anything failed, error 6, show it, and go to step 5. Retry for
   ever.
10. Hand off (5.4).

There is no signature or checksum on the disk. Do not add a check: any disk whose
sectors read correctly is started.

### 5.4 State at hand-off

Jump to `$800E` with this state:

| Item | State |
|---|---|
| CPU | I and F set, DP = `$E8`, S = `$BF80`. Other registers are undefined |
| `$8002` | The WD1772 track register (11) |
| `$8006`, `$8007` | 0 |
| ACIA | Master reset, then control `$95`: divide by 16, 8 data bits, no parity, 1 stop bit, receive interrupt on |
| VIA data direction | Port A `$1F`, port B `$1F` |
| VIA port B | `$30`: motor off, quarter 0, A/D input 0 |
| VIA port A | Both digits off |
| VIA ACR | `$CC`: timer 1 free-running with output on PB7, timer 2 one-shot, shift register in under external clock |
| VIA PCR | `$0E` |
| VIA timer 1 | Latch 0, running. With the VIA's 2 MHz clock this gives MIDI its 31,250 baud |
| VIA timer 2 | Low latch `$88`. Load 5000 (`$1388`): 2.5 ms at the VIA's 2 MHz |
| VIA IER | Only timer 2, shift register and CA1 enabled (write `$7F`, then `$A6`) |
| DOC `$E1` | `$FF`: all 32 oscillators |
| DOC oscillators | Registers `$00-$7F` and `$C0-$DF` zero, then the state left by 6.5's "silence the DOC" |
| Head | Over track 11 |

### 5.5 Error display

Patterns are bytes with bit 7 = segment a down to bit 1 = segment g, bit 0 = decimal
point.

| Code | Text | Left, right |
|---|---|---|
| 6 | `ud` (unformatted disk) | `$38`, `$7A` |
| 7 | `nd` (no disk) | `$2A`, `$7A` |

Show the text for about 2 s, blinking at about 0.27 s on and 0.27 s off. When lit,
each segment is selected for about 2 ms in turn, so a full scan takes 16 to 18 ms.

## 6. Entry points

All addresses are fixed. The smallest gap between two entry points is 9 bytes, so a
3-byte jump fits at every one and the bodies can go anywhere.

General rules:

- Called with `JSR`, unless stated otherwise.
- A register is preserved unless it is listed under "Changes". Condition codes N, Z,
  V and C are never preserved. I and F are unchanged unless stated.
- **Do not depend on DP.** Callers use both `$80` and `$E8`. Never change it, except
  where stated.

### 6.1 Command completion (the NMI handler)

The OS relies on the handler, not only on the ROM's routines: the formatter disks
bring their own disk routines and use the ROM's NMI vector to finish them.

A disk primitive issues a command, then waits or moves bytes in an endless loop. When
the command completes, the NMI handler must end that loop and return **to the caller
of the primitive**:

1. Discard the 12-byte interrupt frame. The return address of the primitive is now on
   top of the stack.
2. Read the WD1772 status. This also releases INTRQ.
3. Mask it according to the command in `$8000`:
   - Type II and III (read/write sector, read/write track): keep `$5C`, that is
     write protect, record not found, CRC error, lost data.
   - Type I (restore, seek, step): keep `$18`, that is seek error and CRC error.
4. Store the result in `$8006` and return it in B. Return to the caller.

A is destroyed. **X, Y, U and DP keep the values they had in the interrupted loop**:
callers use X as the end-of-data pointer. `$8001` must not change. I and F are set on
return. Work without assuming DP.

So while a command is outstanding, nothing may be on the stack above the primitive's
return address.

### 6.2 Disk routines

For all of these the caller has masked IRQ and FIRQ. Except for the last two, the
motor is already on. All report in `$8006`, and change A and B. "Primitive" means one
command with no retry, which must not touch `$8001`. The restore and step routines update
only the chip's track register: they leave `$8002` alone, and callers keep it up to date
themselves.

Callers also quiet the VIA, DOC and ACIA before disk work, so the routines may assume that
DRQ is the only source that can wake a `SYNC`.

| Address | Routine | Details |
|---|---|---|
| `$F013` | Verify sector (primitive) | Read sector `$8003` of the current track and throw the data away. X unchanged. On return the WD1772 **data register must still hold the last byte** of the sector: the OS reads it from `$E803`. |
| `$F037` | Fill sector (primitive) | Write sector `$8003`, every byte equal to the byte at X. X unchanged. |
| `$F058` | Write track (primitive) | Format the current track with the bytes from X upwards, until the command ends. X ends after the last byte taken. |
| `$F066` | Restore (primitive) | Head to track 0, with verify. |
| `$F07D` | Step in (primitive) | One track towards 79, updating the track register, no verify. |
| `$F086` | Step out (primitive) | One track towards 0, updating the track register, no verify. |
| `$F08F` | Force interrupt | Issue `$D0`, record it in `$8000`, wait until the busy bit clears, store the status (unmasked) in `$8006`. There is no NMI. Changes A, B, Y. |
| `$F448` | Read sector, with retries | Read sector `$8003` of the current track to the buffer at `$8004`. On return X = buffer + sector size. `$8004` is unchanged. |
| `$F476` | Write sector, with retries | Write sector `$8003` from the buffer at `$8004`. X as for `$F448`. |
| `$F4A4` | Seek, with retries | Head to track `$8002`, with verify. |
| `$F4C6` | Motor on | Clear PB4, leaving the other port B bits alone, then wait at least 0.5 s. Does not touch `$8006`. Changes A, Y. |
| `$F4D6` | Motor off | Set PB4, leaving the other port B bits alone. Does not touch `$8006`. Changes A. |

**Read and write retries.** Make up to 10 attempts, each starting again from the buffer
address. If all fail, move the head one track away and back, and try once more. The
head must finish on the track it started on, including at track 0 and track 79.
`$8006` is the result of the last attempt. `$8001` may be used as the counter.

**Seek retries.** Make 2 attempts with a restore between them. Report failure if the last
seek failed. `$8001` may be used as the counter.

### 6.3 General helpers

| Address | Routine | Details |
|---|---|---|
| `$F0A7` | Delay | Wait 16 cycles for each count in Y, plus at most 30. Y = 0 means 65,536. Returns Y = 0. Changes only Y. May be interrupted. |
| `$F55B` | Copy | Copy Y bytes from X to U, ascending. X and U end after the last byte, Y = 0. Changes A. |
| `$F564` | Exchange | Exchange Y bytes between X and U, ascending. Pointers as for copy. Changes A, B. No caller is known. |

### 6.4 Timer

**`$F52D`: start the tick.** Load timer 2 with 5000. Enable the timer 2, shift register
and CA1 interrupts (IER `$A6`). **Set DP to `$80`.** Changes A, B, DP.

**`$F4DF`: tick.** Reached with `JMP` from the OS's IRQ handler when timer 2 has expired.
DP is `$80` and the stack holds the full interrupt frame. It runs 400 times a second.

1. At once (within about 10 cycles) restart timer 2 by writing `$13` to its high
   byte. This also clears its interrupt. The low latch already holds `$88`.
2. Unmask FIRQ, so MIDI input is not delayed. Leave IRQ masked.
3. Update the software timers below.
4. Return with `RTI`.

| Address | Every tick |
|---|---|
| `$802E` | Complement all bits |
| `$802F` | If the new `$802E` is not 0: decrement (wraps) |
| `$8030` | If the new `$802E` is 0: decrement (wraps) |
| `$8036` | If the new `$802E` is 0: increment (wraps) |
| `$8033` | Decrement (wraps) |
| `$8031`, `$8032`, `$8037` | Decrement, stopping at 0 |
| `$8034-$8035` | 16-bit word: decrement, stopping at 0 |

Registers need not be preserved, because `RTI` restores them.

### 6.5 Sound

**`$F1BB`: silence the DOC.** For all 32 oscillators set the wavetable pointer to `$10`
and the control register to `$63` (halted, no interrupt). Then read the interrupt
status register 32 times, about 200 cycles apart, to flush pending interrupts. Leave
all other DOC registers alone. Changes A, B, X, Y.

**`$F541`: quiet the I/O.** In this order: disable all VIA interrupts; master reset the
ACIA (`$03`); write port B `$00`, then `$30`; turn both display digits off by writing
port A through the no-handshake register (`$E20F`). Changes A.

**`$F514`: pitch to frequency.** Input: A = octave (signed), B = position in the octave.
Output: D = pitch table entry B (7.2), shifted right, with zeros shifted in, by
`10 - A` places. No shift if A is 10 or more. Changes D and X. Called thousands of
times a second while notes play, so keep it under about 180 cycles for A from 0 to 9.

**`$F5E7`: set one voice's filter.** Input: A = cutoff, B = resonance, U = `$E418 +
voice`. Set the cutoff, then the resonance, using the sequence in 3.4. **Returns U + 1
with A, B, X and Y preserved**: callers loop over the voices without reloading
anything. Do not change I or F.

**`$F5F1`: set one voice's frequencies.** Input: X = `$EC7F + 4v`. The caller pushes
two frequency words before the `JSR`. On entry the stack is:

| Offset from S | Contents |
|---|---|
| 0 | Return address |
| 2 | Frequency for oscillators `4v+2` and `4v+3` |
| 4 | Frequency for oscillators `4v` and `4v+1` |

Write the low and high frequency registers of all four oscillators, the two bytes of
one oscillator back to back, with IRQ and FIRQ masked. **Remove the 4 argument bytes**
from the stack, **unmask IRQ and FIRQ**, and return. Changes D, U. Preserves X, Y. Keep
it under about 120 cycles.

**`$F6DD`: set one voice's volumes.** Input: Y = `$EC7F + 4v`. The caller pushes two
bytes before the `JSR`. On entry the stack is:

| Offset from S | Contents |
|---|---|
| 0 | Return address |
| 2 | Volume for oscillators `4v` and `4v+1` |
| 3 | Volume for oscillators `4v+2` and `4v+3` |

Write the four volume registers with IRQ and FIRQ masked. **Remove the 2 argument
bytes, unmask IRQ and FIRQ**, and return. Changes D. Preserves X, Y, U.

**`$F571`: calibrate one voice's filter.** Finds how far this filter's cutoff is from
nominal, by making it oscillate and measuring the pitch.

- Input: X = `$E418 + voice`, U = the voice's record. B is `$10` from OS 3.x and `$00`
  from older versions: **ignore it**. IRQ and FIRQ are masked.
- Write `$10` to port B: motor off, quarter 0, A/D input 0 (the voice mix).
- Set the voice's resonance to `$FF`. The filter then oscillates at its cutoff
  frequency, and a higher cutoff value gives a higher frequency. The DOC is silent.
- Find the cutoff value at which **4 periods take 6,520 to 6,680 cycles** (about
  607 Hz). Measure on the A/D: a period is a rise to `$90` or above followed by a fall to
  `$70` or below, with silence at `$80`. Poll about every 50 cycles or faster, but not
  faster than the converter allows (3.5). Discard at least one period after each change
  of cutoff.
- **How it must sound** (added 2026-12-26, after the owner's listening test). In the app the
  owner hears this search, so its sound is part of the behaviour. For a filter near nominal
  it is one smooth fall in pitch, from about 2.9 kHz to 607 Hz, in about 0.27 s:
  - The first cutoff value is `$B0` (54 above nominal).
  - The value then moves by **one step at a time in one direction**, each step held for about
    4 to 6 periods of the tone, until the measured value is right. It never jumps or turns
    back audibly. A binary search is therefore wrong, even though it finds the same value.
  - If the filter is already too low at `$B0`, the value rises one step at a time instead.
- The search must work for the whole range of the stored byte: values `$00` to `$F9`, offsets
  -122 to +127. **Never let the value or the offset wrap**: at an end of the range, stop and
  store the offset of that end.
- Store `value - $7A`, as a signed byte, at `U + $18`.
- Set the voice's cutoff and resonance to 0 and return.
- Changes A, B, Y. **Preserves X and U.**

The search must always end. If no value is in the window, use the nearer of the two values on
either side of it; the last one need not be played again. (One step of
cutoff can change the period by more than the width of the window, so this is normal. Always
choosing the value nearest to 6,600 cycles is also correct.) If the filter
does not oscillate within about 2 s, store 0 (a filter 125 steps low needs 1.5 s to start). A call for a filter near nominal should take
0.24 to 0.30 s, and one for a filter far out of tune may take several seconds; there are 8 per boot.

All code that runs during a calibration must sit in **one contiguous address range that
contains nothing else**. The plugin mutes its output while the CPU is in that range, and
the build must report the range (9).

### 6.6 Display

**`$F33C`: one display scan.** Not used by any Ensoniq OS, but published in *Transoniq
Hacker* (issue 28) and used by programs based on it. Show the two patterns stored at
`$BF8A` (left) and `$BF8B` (right), in the format of 5.5, for one scan of 8 segments
(16 to 18 ms), blinking as in 5.5. Leave `$BF8A-$BF8B` unchanged. It may keep its blink
state in `$BF80-$BF89`. Changes A, B, Y.

## 7. Tables

All addresses are fixed. Generate the tables from the rules here with a script, and keep
the script. `round` rounds halves up.

### 7.1 Overview

| Address | Bytes | Table |
|---|---|---|
| `$F77D-$F7FC` | 128 | Modulation depth |
| `$F7FD-$F83C` | 64 | Envelope rates, 32 words |
| `$F84D-$F94C` | 256 | Vibrato waveform |
| `$F94D-$FB4C` | 512 | Pitch, 256 words |
| `$FB4D-$FB67` | 27 | Display font |
| `$FB68-$FB7F` | 24 | Key codes |
| `$FB88-$FBD3` | 76 | Disk areas, 19 entries of 4 bytes |
| `$FBD4-$FBF7` | 36 | Directory masks |
| `$FBF8-$FC7D` | 134 | Velocity curve |

### 7.2 Sound tables

**Pitch.** Entry `i` = `floor(18705.35 x 2^(i/256))`. One equal-tempered octave in 256
steps. Check: entry `$C7` is `$7D3C`, the example published in *Transoniq Hacker*.

**Vibrato waveform.** A triangle with slightly rounded peaks. The OS points at the middle
of the table, `$F8CD`, and indexes it with a signed byte. Let `t(p) = min(2p, 58 + p)` for
`p` from 0 to 64, and `t(p) = t(128 - p)` for `p` from 65 to 127. Entries 0-127 are
`t(i)`. Entries 128-255 are `-t(i - 128)`, as signed bytes.

**Envelope rates.** Index 0 is the fastest. The value is how much of a 16-bit range is
covered in one 2.5 ms tick.

- Entry 0 is 65535 and entry 1 is 32768.
- Entries 2-7 are `round(65536 / 2^(i/2 + 1))`.
- Entries 8-31 are `round(2048 / 10^((i - 8)/10))`, ten steps to a decade.

**Modulation depth.** Maps 0-127 to 0-127, gently at first:

- `i` from 0 to 47: `round(i^2 / 144)`
- `i` from 48 to 96: `i - 32`
- `i` from 97 to 127: `min(127, round(64 + (k^2 + 29k) / 24))`, with `k = i - 96`

**Velocity curve.** Straight lines between these points, rounded:

| Index | 0 | 45 | 75 | 100 | 106 | 115 | 119 | 124 | 125 | 133 |
|---|---|---|---|---|---|---|---|---|---|---|
| Value | 1 | 8 | 12.5 | 19 | 24 | 50 | 72 | 121 | 127 | 127 |

Software enters it at `$FBF8`, `$FBFB` or `$FBFE` and indexes from there with 0-127, so all
134 bytes are needed.

### 7.3 Display font

Bit 7 = segment a down to bit 1 = segment g; bit 0 (decimal point) is 0. Each entry lists
the lit segments.

| Index | Glyph | Segments | Index | Glyph | Segments |
|---|---|---|---|---|---|
| 0 | 0 | abcdef | 14 | E | adefg |
| 1 | 1 | bc | 15 | F | aefg |
| 2 | 2 | abdeg | 16 | L | def |
| 3 | 3 | abcdg | 17 | n | ceg |
| 4 | 4 | bcfg | 18 | o | cdeg |
| 5 | 5 | acdfg | 19 | P | abefg |
| 6 | 6 | acdefg | 20 | r | eg |
| 7 | 7 | abc | 21 | U | bcdef |
| 8 | 8 | abcdefg | 22 | low bar | d |
| 9 | 9 | abcfg | 23 | dash | g |
| 10 | A | abcefg | 24 | high bar | a |
| 11 | b | cdefg | 25 | c | deg |
| 12 | C | adef | 26 | u | cde |
| 13 | d | bcdeg | | | |

### 7.4 Key codes

The index is `column x 3 + row`, where column is PA2-PA0 and rows 0, 1, 2 are PA5, PA6,
PA7. The value is the code the OS expects for that key.

| Column | Row 0 | Row 1 | Row 2 |
|---|---|---|---|
| 0 | Load Upper = 16 | 3 = 3 | 1 = 1 |
| 1 | Load Lower = 17 | 6 = 6 | 4 = 4 |
| 2 | Sample Upper = 18 | 9 = 9 | 7 = 7 |
| 3 | Play Seq = 21 | 5 = 5 | Up = 14 |
| 4 | Load Seq = 22 | 8 = 8 | Param = 12 |
| 5 | Save Seq = 23 | 0 = 0 | Down = 15 |
| 6 | Rec Seq = 20 | 2 = 2 | Value = 13 |
| 7 | Sample Lower = 19 | Enter = 10 | Cancel = 11 |

### 7.5 Disk areas

Each entry is four bytes: first track, first sector, last track, last sector. Decimal:

| Address | Area | Entries |
|---|---|---|
| `$FB88` | Configuration | 11,5,11,5 |
| `$FB8C` | Directory | 32,5,34,5 |
| `$FB90` | Sounds 1-3, lower half | 2,0,14,4 / 28,0,40,4 / 54,0,66,4 |
| `$FB9C` | Sounds 1-3, upper half | 15,0,27,4 / 41,0,53,4 / 67,0,79,4 |
| `$FBA8` | Short sequences 1-8, 4 tracks each, sector 5 | Starting at tracks 20, 35, 55, 24, 28, 39, 43, 59; the last track is start + 3 |
| `$FBC8` | Long sequences 1-3, 20 tracks each, sector 5 | Starting at tracks 12, 35, 55; the last track is start + 19 |

### 7.6 Directory masks

Bit masks the OS uses on its disk directory bytes.

| Address | Contents |
|---|---|
| `$FBD4` (11 bytes) | Masks for one half of sound `n` (1-3), all other bytes 0. Offset `n + 2`: the lower half, bit `2n - 1`. Offset `2(n + 2)`: the upper half, bit `2n`. |
| `$FBDF` (3 bytes) | Both halves of sound `n`: the two masks above combined |
| `$FBE2` (8 bytes) | Short sequences 1-8: bits 0 to 7 |
| `$FBEA` (3 bytes) | Long sequences 1-3: bits 0 to 2 |
| `$FBED` (3 bytes) | For each long sequence: all ones, except a 0 for every short sequence that shares a track with it |
| `$FBF0` (8 bytes) | For each short sequence: all ones, except a 0 for every long sequence that shares a track with it |

The last two follow from the track ranges in 7.5.

## 8. Space

The vectors take 16 bytes and the tables 1,281 bytes, including small gaps. That leaves
`$F000-$F77C` and `$FC7E-$FFEF`, 2,799 bytes in all, for code and entry jumps. Fill
unused bytes with `$FF`.

Entry points, in address order: `$F013`, `$F037`, `$F058`, `$F066`, `$F07D`, `$F086`,
`$F08F`, `$F0A7`, `$F0F0`, `$F1BB`, `$F33C`, `$F448`, `$F476`, `$F4A4`, `$F4C6`, `$F4D6`,
`$F4DF`, `$F514`, `$F52D`, `$F541`, `$F55B`, `$F564`, `$F571`, `$F5E7`, `$F5F1`, `$F6DD`.

## 9. Deliverables

1. 6809 assembly source, commented, under the project's AGPL-3.0-or-later licence.
2. The script that generates the tables.
3. A build that produces exactly 4096 bytes and **fails** if an entry point or table is not
   at its fixed address, or if anything overlaps.
4. The address range of the calibration code, reported by the build.
5. The log of sources from section 1.

## 10. Acceptance

Disk names are those in the `disks and manuals` library. Times are emulated seconds from
power-on. "Settled" means the display is lit and steady, the drive is off and no sector has
been read for 2 s.

| # | Test | Pass |
|---|---|---|
| 1 | No disk | `nd` blinks, for ever |
| 2 | Blank (unformatted) disk | `ud` blinks, for ever; `$800E` is never reached |
| 3 | Insert a good disk during test 1 | It boots without a reset |
| 4 | `Factory Library/IMG/SND-A01.img` | Reaches `$800E` by 6 s. Settles by 18 s showing `2.` `1` (CLI `display: DB 06`), 155 sectors, no illegal opcodes |
| 5 | `EnsoniqOS/os32`, `masos`, `pianos`, `rhodes` | As test 4 |
| 6 | `Soundprocess/Soundprocess OS/Soundprocess OS.img` | Settles showing `01` (CLI `display: 3F 06`), 142 sectors |
| 7 | `EnsoniqOS/fmt2` | Shows `Fd`, and formats a blank disk that then reads back |
| 8 | Pre-3.0 OS disks: eBay bundle `#1-3-piano+bass.img`, `#2-1-os24-splits.img`, `#4-rockdrums.img` | Settle with 155 sectors and play notes |
| 9 | Calibration, every voice, tests 4 and 5 | Offset at `U + $18` is -1, 0 or +1 |
| 10 | Notes at velocities 40, 100 and 120, OS 3.2, MASOS and Soundprocess | Level of each note within 0.5 dB of the original ROM |
| 11 | Every panel key, on OS 3.2 | Each does what its label says |
| 12 | Save a sound to a copy of a disk, reboot, load it back | The sound is identical |
| 13 | Load and save short and long sequences. The OS uses long ones when it finds expansion RAM at `$C000`, which the CLI always has, so the analysis side runs the short ones | They read back, and the directory stays correct |
| 14 | Sample from the audio input | A usable recording |
| 15 | Read and write errors at track 0 and track 79 | The head is back on its track afterwards; the error is reported |
| 16 | Cartridge bytes `00`-`0F` at `$C000` | Control goes to `$C010` with no device touched |
| 17 | Each entry point alone, from a small test program | Registers, stack and memory as section 6 says |
| 18 | Listening | The owner approves by ear. The boot tones are part of this test |
| 19 | Cutoff values written during a normal calibration, every voice | Start at `$B0`, fall by 1 each time, end within 1 of `$7A`; 0.24 to 0.30 s per voice |
| 20 | Calibration with every filter out of tune by -120, -100, -64, -30, -1, 1, 30, 64, 100 and 125 steps | The offset at `U + $18` is that number, within 1, for all 8 voices |
| 21 | As 20, by 128 and 131 steps | The offset is 127 or 0, never negative |

Tests 9 and 10 compare with the original ROM, so the analysis side runs them and reports
only the results.

## 11. Intended differences from the original

These are improvements or simplifications, not faults:

- All four quarters of sample RAM are filled at power-on.
- A failed first sector, or a failed seek, is always reported as an error.
- Retries at track 0 return to track 0.
- The calibration accepts any B, so pre-3.0 OS disks boot. It stores 0 for a filter that
  does not oscillate.
- The display is off while the OS loads.
- The pitch, envelope rate, depth and velocity tables are generated from simple rules and
  differ slightly from the original's. Pitch is within 0.1 cent, envelope times within
  6 %, and the depth and velocity curves within 2 steps in 127.

## 12. Changes needed elsewhere

Not part of the ROM, and not for the ROM's implementer:

- `host/include/mirage/boot_rom.h` recognises only the original ROM by checksum. It must
  also know the new ROM's checksum and calibration range, so that the plugin's calibration
  mute works and no "unknown ROM" warning appears.
- Tests that check addresses inside the original ROM must be limited to that ROM or
  rewritten.
- The default ROM, the release recipe and the README's licence note change if the new ROM
  ships in place of `mirage.bin`.
