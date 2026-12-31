# Modular Mirage OS (Plan 7) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not start before Plan 6 has created the clean folder this plan runs in.

**Goal:** An original Mirage operating system that plays Mirage-format sounds over MIDI, with five features that can be left out of the build.

**Architecture:** One 6809 core, one file per feature, joined by ten hooks. The core keeps a small record per voice, with room for a second oscillator pair that stays silent unless a module uses it. The 2.5 ms tick updates envelopes, filters and pitch; the DOC's interrupts move each voice through its sample blocks; MIDI bytes arrive by FIRQ into a ring and are handled in the main loop. Tests are Python scripts that run built disks in `mirage_cli` as a black box.

**Tech Stack:** 6809 assembly (asm6809 2.17), Python 3 standard library, `mirage_cli`.

**Spec:** `docs/DESIGN.md`. Interfaces: `docs/SPEC.md` (boot ROM and hardware), `docs/os-builder.md` (folder contract, hooks, project files).

## Stay clean

This OS must contain nothing taken from Ensoniq's.

- **Work only inside this folder.** Never open, list or search the folder above it, or Claude's memory or transcripts for that project. They hold notes on Ensoniq's software.
- **May use:** everything in `docs/`, general 6809 knowledge, and `disks/os32` run as a black box: play notes, press keys, measure the sound.
- **Must not use:** a disassembly, trace or RAM dump of any Ensoniq OS or ROM; `mirage_cli disasm` on a disk; MAME's Mirage driver; Orovela's or Phantasm's source.
- `--trace` and `--snapshot-out` only on disks built here.
- Log every source in `SOURCES.md`. Put questions in `QUESTIONS.md`; the other side answers by editing the documents.

## Global Constraints

- CPU 1 MHz. Loaded code and data end at or below `$BDFF`; variables end at or below `$BEFF`; the stack grows down from `$BF80`.
- The disk block `$8000-$8007` belongs to the ROM's routines, `$802E-$8037` to its tick. `$8011-$802D` is loaded from the disk.
- 8 voices. Voice `v` uses DOC oscillators `4v` to `4v+3`.
- MIDI only. No sampling, sequencer, saving or formatting.
- A module that is off adds no bytes.
- Never write to `disks/`. Licence AGPL-3.0-or-later, with an SPDX line in every source file.
- Commit after every task.

## Review Focus

1. **The sustain pedal held while more than 8 notes are played.** The oldest held note is reused; none hangs after the pedal is lifted. Pinned in Task 7.
2. **A program change or sound load while notes sound.** Load: silence, then the new sound, no stuck voice. Program change: sounding notes finish. Pinned in Task 6.
3. **A disk with a damaged or empty sound.** The display shows the error and the OS keeps running. Pinned in Task 4.
4. **Nonsense parameters**, such as end before start or an initial wavesample of 200. Clamped, never a crash. Pinned in Task 4.
5. **MIDI running status, real-time bytes inside messages, and SysEx for another device.** Notes stay correct. Pinned in Task 1.

## Reference: the Mirage sound format

**On disk.** Sound `n` (1-3), one half: one 1,024-byte parameter sector, then 64 data sectors of 1,024 bytes, going through sectors 0-4 of each track. First tracks: lower 2, 28, 54; upper 15, 41, 67; the parameters are in sector 0. Sound directory: the last byte of track 32 sector 5; bit `2n-1` = lower half of sound `n` present, bit `2n` = upper. The ROM has tables for these (SPEC 7.5, 7.6).

**In sample RAM.** Lower half `$00000-$0FFFF`, upper `$10000-$1FFFF`. Unsigned, `$80` is silence, and a `$00` byte halts an oscillator.

**The parameter sector.** Only the first 625 bytes matter:

| Offset | Contents |
|---|---|
| 0 | Revision. Ignore |
| 1 + 24k | Wavesample k (0-7), 24 bytes |
| 193-480 | Another OS's internal data. **Ignore** |
| 481 + 36p | Program p (0-3), 36 bytes |

Wavesample (bytes 0-7 are internal: ignore):

| Byte | Meaning | Range | Byte | Meaning | Range |
|---|---|---|---|---|---|
| 8 | Loop on | 0-1 | 14 | Top key, counted from 0 | 0-60 |
| 9 | Coarse tune, octaves | 0-7 | 15 | Start page | 0-254 |
| 10 | Fine tune, 1/256 octave | 0-255 | 16 | End page, included | 1-255 |
| 11 | Relative amplitude | 0-63 | 17 | Loop start page | 0-254 |
| 12 | Relative filter, half semitones | 0-198 | 18 | Loop end page, included | 1-255 |
| 13 | Maximum filter, half semitones | 0-198 | 19 | Last byte used in the loop end page | 0-255 |

Program:

| Byte | Meaning | Range |
|---|---|---|
| 0 | Mono | 0-1 |
| 1, 2 | LFO speed, depth | 0-99 |
| 3 | Oscillator 2 detune | 0-99 |
| 4 | Mix, 0 = oscillator 1 only | 0-252 (panel value × 4) |
| 5 | Mix velocity (× 4). 0 = the mod wheel sets the mix | 0-124 |
| 6 | Filter cutoff, half semitones | 0-198 |
| 7 | Resonance (× 4) | 0-160 |
| 8 | Filter keyboard tracking | 0-4 |
| 10 | First wavesample | 0-7 |
| 11 | Mix mode: oscillator 2 plays the next wavesample | 0-1 |
| 12-16 | Filter envelope: attack, peak, decay, sustain, release | 0-31 |
| 17-21 | Its velocity amounts, same order; decay follows the key instead (× 4) | 0-124 |
| 22-26, 27-31 | The same ten for the amplitude envelope | |

What the parameters do: *Advanced Sampler's Guide*, "Program Parameters" and "Wavesample Parameters" (printed pages 10-21).

**Key split and tuning,** measured from OS 3.2 as a black box, within 2 cents from note 36 to 96:

- Key index = note - 36. The lower half plays a key if one of its usable wavesamples has a top key at or above it; every other key goes to the upper half. So the lower half's highest top key is the split: with 30, notes 36-66 are lower and 67-96 upper.
- A key above every top key of the upper half still plays the upper half. Which wavesample it gets was not measured: use the last one considered.
- Notes outside 36-96 move by octaves into that range.
- With master tune 50, playback rate = `29411.76 × 2^(x/256)` samples per second, where `x = 256 × (coarse - 4) + fine - 78.4 + (256/12) × (note - r)` and `r` is 48 in the lower half, 72 in the upper.
- Master tune adds `tune - 50` to `x` (measured from 25 to 99). It is byte 1 of the saved settings, `$8012` after the start.
- The ROM's pitch routine takes octave and 1/256-octave steps, which fits this directly.
- A key plays the first wavesample, counting up from the program's first one, whose top key is at or above the key. In mix mode only every second wavesample is considered.

## File Structure

| File | Responsibility |
|---|---|
| `os/core.asm` | Start, interrupts, main loop. Includes the files below; holds the general settings |
| `os/midi.asm` | Byte ring, message parser, control messages |
| `os/voice.asm` | Allocation, envelopes, filter, pitch, volume |
| `os/blocks.asm` | Moving voices through sample blocks |
| `os/sound.asm` | Loading and checking sounds, key map, the built-in sound |
| `os/panel.asm` | Keys and display |
| `os/tail.asm` | Variables, `codeend`, `varend` |
| `os/modules/{bend,vibrato,osc2,pedal,shortcuts}.asm` | The features |
| `os/projects/{plain,full}.txt` | No modules; all modules |
| `tests/rig.py` | Build, run, measure |
| `tests/sounddisk.py` | Generates test sounds |
| `tests/test_*.py` | One per task; `tests/all.py` runs them |
| `docs/GUIDE.md` | The programmer's guide |

---

### Task 1: Start-up, MIDI and the test rig

**Files:** Create `tests/rig.py`, `tests/test_boot.py`, `os/core.asm`, `os/midi.asm`, `os/tail.asm`, `os/projects/plain.txt`.

**Interfaces — produces:**

```python
# rig.py
def build(modules=(), values=None, sounds_from=None, show="--") -> Path
def run(disk, seconds, notes=(), midi=(), keys=(), wav=False, snapshot=False) -> Run
    # notes: (note, velocity, start, length); midi: ("90 3C 64", time); keys: ("K1", time)
class Run: display: str; illegal: int; sectors: int; audio: list[float]; rate: int
    def ram(self, address, count) -> bytes      # snapshot bytes from 45, for $8000-$BFFF
    def symbol(self, name) -> int
def pitch(audio, rate) -> float                 # Hz; crossings with hysteresis at a third of the peak
def level(audio) -> float                       # RMS
def check(what, ok, detail=""); def finish()    # exit code 1 if anything failed
```

Assembly: the main loop calls `midi_poll`, which turns ring bytes into calls to `note_on` (A = note, B = velocity), `note_off` (A = note, B = velocity) and `control` (A = status high nibble, X = the two data bytes). At this stage they count calls in `dbg_on`, `dbg_off` and `dbg_ctl`.

- [ ] **Step 1: Write `rig.py`** around `tools/mirage_cli.exe build-os` and `run`. Symbols come from assembling the same files with `-s`.
- [ ] **Step 2: Write the failing tests:** the display shows `n1` for `show="n1"`; no illegal opcodes after 10 s; `$802F` changes, so the tick runs. Then the counts after:
  - `90 3C 64 3E 64 3C 00` gives 2 note-ons and 1 note-off (running status; velocity 0 is off);
  - `90 3C F8 64` gives 1 note-on; `F0 41 10 3C 64 F7 90 3C 64` gives 1 note-on;
  - 200 notes sent back to back give 200 note-ons;
  - with `MIDI_CHANNEL = 2`, a note on channel 1 is ignored and one on channel 2 counts.
- [ ] **Step 3: Run** `python tests/test_boot.py`. Expected: fails, `os/core.asm` missing.
- [ ] **Step 4: Implement.** Interrupts per SPEC 3.3, 5.4 and 6.4. FIRQ stores the ACIA byte in a 128-byte ring and nothing else. General option: `MIDI_CHANNEL "MIDI channel, 0 = all" 0..16 = 0`. Calibrate the eight filters with `$F571` at start and keep the offsets.
- [ ] **Step 5: Run it.** Expected: all `ok`.
- [ ] **Step 6: Commit** `feat: start up, show the name, receive MIDI`

### Task 2: One voice in tune

**Files:** Create `os/voice.asm`, `os/blocks.asm`, `os/sound.asm`, `tests/test_voice.py`.

**Interfaces — produces:** `sound_builtin` fills both halves with one looped 256-byte sawtooth in page 0, with matching parameters: fine 126, coarse 4 in the lower half and 6 in the upper (concert pitch: note 69 is 440 Hz), loop 0-0, top key 30 in the lower half and 60 in the upper, open filter, fast attack, full sustain, release about 0.1 s. It is used whenever a disk has no sound, so an OS disk always makes a noise.

- [ ] **Step 1: Write the failing tests.** For notes 36, 48, 60, 66, 67, 72, 84 and 96, `pitch` is within 5 cents of `440 × 2^((note-69)/12)`. After note-off the level falls below 1% within 0.5 s. A note held for 5 s does not change pitch or stop.
- [ ] **Step 2: Run.** Expected: FAIL, no sound.
- [ ] **Step 3: Implement** note on, note off, pitch, and the loop case of `blocks.asm` for one voice.
- [ ] **Step 4: Run.** Expected: `ok`.
- [ ] **Step 5: Commit** `feat: play one voice in tune`

### Task 3: Eight voices, and the speed test

This task decides whether the design fits in a 1 MHz CPU. **Stop here and report to the owner before going on.**

**Files:** Modify `os/voice.asm`. Create `tests/test_load.py`.

**Interfaces — produces:** the voice record and `voice_tick`, called 400 times a second. The main loop counts passes in the 16-bit word `idle`.

- [ ] **Step 1: Write the failing tests:**
  - 8 notes sound together: the spectrum has all 8 fundamentals.
  - A 9th takes over the oldest released voice, or the oldest voice if none is released.
  - All Notes Off (controller 123) silences everything within 1 s.
  - **Stress:** 8 looped voices with both envelopes moving, while controller messages fill the MIDI line for 5 s. The tick count is within 1% of 2,000, no MIDI byte is lost, no opcode is illegal, and `idle` advances in every 100 ms.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement** allocation and both envelopes, with the ROM's rate table (one entry = change per tick on a 16-bit range), and the filter through `$F5E7` with the calibration offsets. Cutoff control: 24 steps per octave, `$7A` + offset = 607 Hz. The sound's filter values are half semitones, so they add directly.
- [ ] **Step 4: Run.** If the stress test fails, apply these in order and stop at the first that passes: update filters for 4 voices per tick in turn; do the same for envelopes at double steps; skip writes whose value has not changed.
- [ ] **Step 5: Report** the share of time left idle at 8 voices. If all three measures fail, stop: the owner chooses between fewer voices and simpler envelopes.
- [ ] **Step 6: Commit** `feat: eight voices with envelopes and filters`

### Task 4: Sounds from disk

**Files:** Modify `os/sound.asm`, `os/blocks.asm`. Create `tests/sounddisk.py`, `tests/test_sound.py`.

**Interfaces — produces:** `sound_load` (A = sound 1-3, B = half, 0 lower or 1 upper; returns B = 0 or the ROM's error). In Python: `make_disk(path, sounds)` and `Sound(wave, wavesamples, programs)`, which write the layout above. Bytes 193-480 are filled with `$55`, to prove they are ignored.

**Blocks.** An oscillator plays a table of 1, 2, 4 ... 128 pages that starts on a multiple of its size. A wavesample is therefore a list of blocks:

- Main list: from the start page, take the largest aligned block, repeat until the end page (or loop end page) is covered. The last block may reach past it.
- Loop list: the same from loop start to loop end, but no block larger than the largest power of two that is not greater than the loop's length in pages.
- The oscillators of a pair swap at the end of a block. The interrupt points the finished one at the next block.

**Where a sound stops.** After loading, put 16 zero bytes directly after a loop's last byte, or in the last 16 bytes of a one-shot's end page, when the last block reaches past that point. Do not do it where another wavesample used by the key map plays through those bytes. In that case the sound runs on into its neighbour's memory, which the Guide warns about too.

- [ ] **Step 1: Write the failing tests** with generated sounds (a different sine per page range):
  - Sound 1, both halves, loads at start; the notes give the expected pitches.
  - Key map: 8 wavesamples with different top keys; every note from 36 to 96 plays the right one.
  - The split moves with the lower half: with its highest top key at 20, 40 and 60, note 60 plays the upper half, then the lower, then the lower.
  - First wavesample = 3 skips the first three. In mix mode only every second one is used.
  - One-shot over pages `2C-33`: it plays 2,048 samples and stops, within 5%.
  - Loops `1E-1E`, `3C-3D`, `60-FE` and `B0-E0` run for 3 s with no gap above 1 ms and no wrong page heard.
  - Loop end byte `$7F` halves a one-page loop's length.
  - Master tune 75 raises every note by 25/256 octave. The other saved settings are ignored in this version.
  - An empty directory gives the built-in sound. A sound whose pages are all `$00` gives silence, and the OS still answers notes.
  - Nonsense values (end before start, top key 255, first wavesample 200, coarse 99): no illegal opcode, and the other half still plays.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.** Load sectors with the ROM's routines into a 1 KB buffer, clamp every parameter to its range, and turn `$00` sample bytes into `$01` before the end markers are written. The buffer may share memory with nothing the interrupts use. Stop all voices and quiet the I/O first (SPEC 6.2, 6.5), then restart the tick.
- [ ] **Step 4: Run** this test and all earlier ones. Expected: `ok`.
- [ ] **Step 5: Commit** `feat: load and play Mirage sounds`

### Task 5: The rest of the sound format

**Files:** Modify `os/voice.asm`. Create `tests/test_params.py`.

- [ ] **Step 1: Write the failing tests.** Compare the same generated sound under this OS and under a copy of `disks/os32`. For the copy, `sounddisk.py` writes only the sound and directory sectors, after `tools/stock_sound.py` has filled in the internal data OS 3.2 needs:
  - Attack, decay and release at 5, 15 and 25: time to 90%, or to 10%, within 25% of OS 3.2.
  - Peak and sustain at 8, 16 and 31, and velocities 20, 64 and 127: levels within 3 dB.
  - Relative amplitude at 63, 32 and 8: within 3 dB.
  - Cutoff, relative filter, maximum filter, keyboard tracking, and the filter envelope's peak: spectral centre within 25%.
  - Release velocity and decay by key change in the same direction.
  - Mono: a second note replaces the first.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement** with the ROM's velocity and depth tables. Without the `osc2` module, only oscillator 1 sounds, at full level.
- [ ] **Step 4: Run** everything, including the stress test. Expected: `ok`.
- [ ] **Step 5: Commit** `feat: the full Mirage sound format`

### Task 6: Panel and program changes

**Files:** Create `os/panel.asm`, `tests/test_panel.py`.

**Behaviour.** The display shows the program as `L1`-`L4` or `U1`-`U4` for the half last chosen.

| Keys | Action |
|---|---|
| `0/Prog`, then 1-4 | Program for the shown half |
| `0/Prog`, `0/Prog` | Switch the shown half |
| Load Lower or Load Upper, then 1-3 | Load that half of the sound |
| Load Lower, Load Upper, then 1-3 | Load both halves |
| Cancel | Forget a half-entered command |

MIDI program change 0-3 sets the lower program, 4-7 the upper; higher numbers are ignored.

- [ ] **Step 1: Write the failing tests:** each row of the table; program change 5 shows `U2`; an absent sound shows `nF` for 1 s and changes nothing; a program change lets a held note finish; loading with 4 notes held leaves silence, then the new sound plays; keys still work while 8 voices sound.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement** with the ROM's key and font tables, one display segment per pass. A key counts after two equal scans.
- [ ] **Step 4: Run** everything. Expected: `ok`.
- [ ] **Step 5: Commit** `feat: front panel and program change`

### Task 7: Hooks and the five features

**Files:** Create the five modules, `os/projects/full.txt`, `tests/test_modules.py`. Modify the core files to call the hooks.

**Hook rules.** `DP`, `S` and the interrupt masks are always kept. A module may change every other register except those listed.

| Hook | In | Out |
|---|---|---|
| `INIT` | none | none |
| `TICK` | none | none. 400 times a second |
| `NOTE_ON`, `NOTE_OFF` | A = note, B = velocity | the same, perhaps changed. Carry set = the core ignores it |
| `CONTROL` | A = status high nibble, X = two data bytes | keeps A and X |
| `VOICE` | Y = voice record, just set up and not yet started | keeps Y. May set the record's second-oscillator fields, which start silent |
| `PITCH` | Y = voice record, D = pitch in 1/256 octave | D. Keeps Y |
| `FILTER`, `VOLUME` | Y = voice record, B = value | B. Keeps Y |
| `KEY` | A = key code (SPEC 7.4) | Carry set = the module used it. Keeps A |

| Module | Options |
|---|---|
| `bend` Pitch bend | `BEND_RANGE "Range in semitones" 0..12 = 2` |
| `vibrato` Vibrato | `VIB_WHEEL "Mod wheel amount" 0..99 = 50` |
| `osc2` Second oscillator (uses `VOICE` and `VOLUME`) | none |
| `pedal` Sustain pedal | none |
| `shortcuts` Panel shortcuts | `KEY_A "Play Seq key" 0..3 = 1`, `KEY_B "Load Seq key" 0..3 = 2`: 0 nothing, 1 next program, 2 filter, 3 volume |

With 2 or 3, the key picks what Up and Down change until another command starts.

- [ ] **Step 1: Write the failing tests:**
  - `bend`: full up and down move the pitch by the range ±5 cents, for ranges 0, 2 and 12; the centre is exact.
  - `vibrato`: the program's LFO depth is heard; the wheel adds to it; both at 0 give a steady pitch.
  - `osc2`: detune 50 with mix 32 beats; mix 63 plays only oscillator 2; mix mode plays the next wavesample; mix velocity 0 follows the wheel.
  - `pedal`: notes released with the pedal down go on and end when it rises; 12 notes with the pedal down leave none hanging after it rises.
  - `shortcuts`: each action does what it says, and the unused key does nothing.
  - Each module alone leaves the pitch and level of a plain note unchanged while its controls are at rest.
  - The `plain` build has the same size as before this task, plus at most 40 bytes.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement the hooks, then one module at a time.** Commit each: `feat: pitch bend module`, and so on.
- [ ] **Step 4: Run** everything. The stress test now uses the `full` project. Expected: `ok`.

### Task 8: Every combination

**Files:** Create `tests/test_combinations.py`, `tests/all.py`.

- [ ] **Step 1: Write the test.** For all 32 sets of modules: build, boot, play note 60 at velocity 100, require the right pitch and no illegal opcodes. Then each option at its lowest and highest value with only its own module on. Run 4 at a time.
- [ ] **Step 2: Run** `python tests/all.py`. Expected: `ok`. Fix any failure in the module or hook at fault, never by forbidding the pair unless the two truly contradict each other.
- [ ] **Step 3: Commit** `test: every feature combination boots and plays`

### Task 9: The guide and the hand-over

**Files:** Create `docs/GUIDE.md`, `docs/LISTENING.md`. Modify `CLAUDE.md` (status).

- [ ] **Step 1: Write `GUIDE.md`** for someone who knows some 6809: the memory map, the hook table with the time each hook may take (from the stress test), the voice record, how to build and run, and one worked example, a 20-line module that transposes by an option. State that nothing has run on a real Mirage and that a DSK's own keys are not supported.
- [ ] **Step 2: Prove the example.** Extract it from the guide in a test, build it and check the transposed pitch.
- [ ] **Step 3: Write `LISTENING.md`** for the owner: 6 library sounds to play under OS 3.2 and this OS, what to compare, and a yes/no line for each. The target is recognisably the same, not identical.
- [ ] **Step 4: Run** `python tests/all.py`. Expected: `ok`.
- [ ] **Step 5: Commit**, then report the sizes of the `plain` and `full` builds, the idle share at 8 voices, and anything left open. The other side then does Plan 6, Task 6.
