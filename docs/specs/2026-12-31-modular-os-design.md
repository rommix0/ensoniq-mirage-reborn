# Modular Mirage OS and OS builder: design

Date: 2026-12-31
Status: approved by the owner (2026-12-31)

What the owner decided is marked **(owner)**. Everything else is a proposal.

## 1. Intent

Let anyone make their own operating system for the Mirage, as Triton did with
Soundprocess **(owner)**. Two kinds of user, one project **(owner)**:

- **Non-programmers** pick features in a form and press Build.
- **Programmers** edit the source of the same OS, or add modules to it.

Both get a bootable disk image. The owner's main use for the wider tool is building
new disks from their own samples **(owner)**. This OS makes such disks playable without
Ensoniq's OS.

### Goals

1. A new, original OS that plays Mirage-format sounds over MIDI.
2. Features that can be left out, so they cost no memory or CPU time when off.
3. A form that never asks its user to see or install an assembler.
4. A module written by a programmer appears in the form with no change to the form.
5. The source can be published freely under the project's licence.

### Not goals for version 1

- Sampling, the sequencer, saving sounds, formatting disks.
- Glide, arpeggiator, single-cycle waves, voice stacking (later modules).
- Editing Ensoniq's OS or Soundprocess, or loading Soundprocess's sound banks.
- The keys of a real DSK keyboard (section 8).

### What would make it a failure

- A form where some combinations of ticked boxes build a disk that crashes.
- Any code taken from Ensoniq's OS.
- Any change to the emulator to suit this OS. It must run as any disk does.

## 2. Approaches considered

| | Approach | Trade-off |
|---|---|---|
| **A** | One modular OS; the form and the programmers share its source | We must test the feature combinations |
| B | A finished OS whose form only changes stored values, plus a separate starter kit | Simplest, but every result is the same OS, and there are two things to maintain |
| C | A visual builder that generates code from connected blocks | Most freedom, by far the most work, doubtful speed at 1 MHz |

**Chosen: A (owner, 2026-12-31).** No visual builder.

## 3. What is already known

Tested on 2026-12-31 with throwaway code, on the built-in boot ROM and `mirage_cli` 0.4.0:

- A from-scratch OS boots. The ROM checks no signature or checksum.
- A toy OS with two optional modules was built in all four combinations. Each booted and
  played the expected pitch, and its size changed by exactly the modules left out.
- `asm6809` 2.17 reports a mistake in a module by file and line, and `ASSERT` stops a build
  that is too big.
- `asm6809` **drops reserved space (`RMB`) at the start of raw output**. The image then
  sits at the wrong address and may still half work. The OS must start with real zero
  bytes (`RZB`), and the build must check the result (section 6).

### The memory an OS gets

| Address | Use |
|---|---|
| `$8000-$8007` | Disk parameter block shared with the ROM. Not loaded from disk |
| `$8008`, `$800B`, `$800E` | Jumps: IRQ, FIRQ, start |
| `$8011-$802D` | Overwritten at boot by the disk's saved settings |
| `$802E-$8037` | Timers, if the ROM's tick routine is used |
| up to `$BDFF` | Code and data loaded from disk |
| `$BE00-$BF7F` | Not loaded; free for variables after the start. The stack starts at `$BF80` and grows down, so leave it room |

The ROM's routines are in `rom/docs/SPEC.md`, sections 4 to 7. For scale, Orovela, a
complete synth OS, has 9,911 bytes of code.

## 4. The OS

### 4.1 Core, always present

- Plays the Mirage sound format: 8 voices, lower and upper halves, 4 programs and
  8 wavesamples each, top-key mapping, tuning, loops, both envelopes, filter.
- MIDI in: notes with velocity, program change, all notes off.
- Panel: choose a program, load sound 1-3 for each half. The display shows the program,
  and the ROM's disk errors.
- Loads sound 1 at start.

The core works out its own playback data from the documented parameters (start, end, loop,
tuning). It does not need the internal pointers that Ensoniq's OS stores in the block.

A sound should be recognisably the same as under OS 3.2, but not identical.
The owner judges that by ear.

### 4.2 Switchable in version 1

| Feature | Options | Default |
|---|---|---|
| Pitch bend | Range, 0-12 semitones | On, 2 |
| Vibrato | Mod wheel amount | On |
| Second oscillator | None (detune and mix come from the sound) | On |
| Sustain pedal | None | On |
| Panel shortcuts | What two spare keys do: next program, filter cutoff, volume | Off |

General settings: MIDI channel or omni, and two characters to show at start (the display
only has two digits).

### 4.3 Modules

A feature is one `.asm` file. Comment lines at its top describe it to the form:

```
;@ name: Pitch bend
;@ about: Follows the pitch wheel.
;@ option: BEND_RANGE "Range in semitones" 0..12 = 2
;@ hook: PITCH bend_pitch
```

The core calls modules only at fixed places, called hooks:

| Hook | When |
|---|---|
| `INIT` | Once, at start |
| `TICK` | At a fixed rate, for slow changes |
| `NOTE_ON`, `NOTE_OFF` | Before the core acts on a note |
| `CONTROL` | MIDI controller, pitch wheel or pressure received |
| `VOICE` | A voice is set up and about to start (added while planning; the second oscillator needs it) |
| `PITCH`, `FILTER`, `VOLUME` | While a voice's value is worked out; the module may change it |
| `KEY` | Panel key pressed; the module may claim it |

- The build generates the calls. A module that is off is not assembled at all.
- Modules on the same hook run in the order of the project file. The form writes a fixed order.
- A module may state `;@ needs:` or `;@ conflicts:` with another. The form enforces it.
- The programmer's guide states, per hook, the registers passed in and kept, and the time
  allowed.

### 4.4 Original code only

The OS is written from `rom/docs/SPEC.md`, Ensoniq's published manuals and the sound-block
layout in the *Advanced Sampler's Guide*. It is **not** written from a disassembly of any
Ensoniq OS, nor from notes on one (`docs/hardware/` contains some). As with the boot ROM,
it is written in its own folder by a session without access to those, and copied here.
Licence: AGPL-3.0-or-later, like the rest.

## 5. The form

A page in the planned desktop tool that also builds sound disks. The disk builder has its own
design; either part can be finished first.

```
My OS                                       Shown at start: [ n1 ]
 MIDI       (•) All channels   ( ) Channel [ 1 ]
 Features   [x] Pitch bend          Range [ 2 ] semitones
            [x] Vibrato             Mod wheel amount [ 50 ]
            [x] Second oscillator
            [x] Sustain pedal
            [ ] Panel shortcuts
 Memory     ████████░░░░░░░░   free: n bytes
 Sounds     [ Take from a disk... ]
                [ Save disk image... ]   [ Try it ]
```

- Features and options come from the module files, never from a list in the program.
- Each change rebuilds in the background, so the memory figure is measured, not estimated.
- **Try it** boots the disk in the emulator engine inside the tool, played from MIDI.
- **Save** writes a new `.img` or `.edm`. It never overwrites a disk the user took sounds from.
- **Open source** opens the OS folder, for people who want to go further.
- Assembler messages are shown only for the user's own modules. For the supplied ones, a
  failure is our bug, and the message says so.

## 6. The build

One JUCE-free library does the work for the form and the command line:

```
mirage_cli build-os my-os.txt --out my-os.img
```

`my-os.txt` is a plain text project file: the features chosen and their values. The form
saves the same file, so the two kinds of user can swap projects.

1. Read the project and module headers. Refuse unknown features and values out of range.
2. Write the options and hook calls to a generated file in a temporary folder.
3. Run `asm6809` with a list of arguments, never through a shell.
4. Check the result: jumps at `$8008`, `$800B` and `$800E`, the length matches the symbol table,
   and the code ends at or below `$BDFF`.
5. Lay it out: tracks 0 and 1 whole, then sector 5 of tracks 2-10. Write valid saved settings to
   track 11 sector 5. Keep the sounds and directory if building onto an existing disk.

`asm6809` is GPL-3.0-or-later and about 190 KB on Windows. It ships beside the tool as a
separate program, with its licence and an offer of its source. The Linux release includes a
Linux build of it.

## 7. Testing

- **Every combination of the version 1 features** (32) is built, booted, and plays a note
  with no illegal opcodes. Each option is also tried at its lowest and highest value.
- Each module has one test that shows it does its job, for example that a full bend moves the
  pitch by its range.
- A stress test holds 8 voices with every feature on while MIDI arrives. No notes or ticks may
  be lost.
- The build's checks have tests: misplaced code, oversized code, bad option values.
- Test sounds are generated, so the tests need no Ensoniq disk.
- The owner compares a few library sounds with OS 3.2 by ear.

With more features, testing every combination stops being practical. From then on: each feature
alone, every pair, and everything on.

## 8. Limits and risks

- **Real keyboards.** The emulator is the rack model and has no keyboard controller, so support
  for a DSK's own keys cannot be tested here. Version 1 is played over MIDI. Someone with a
  DSK could add the keys as a module.
- **Real hardware is untested.** Nobody here has a Mirage. Say so in the guide.
- **Speed.** The CPU runs at 1 MHz, and 8 voices with envelopes and filters may be tight. The
  core comes first, with the stress test, before any module.
- **End of sound.** How the core stops a one-shot sound cleanly must be settled early. The sound
  chip halts on a zero byte, and only about half of the library's one-shot wavesamples have zeros
  where the first check looked.

## 9. Order of work

1. The core playing one generated sound over MIDI, then the stress test.
2. Loading sounds from disk, the panel, the rest of the sound format.
3. The hooks and the five modules.
4. The build library and `mirage_cli build-os`.
5. The programmer's guide, with one worked example module.
6. The form.

Steps 1 to 5 already give programmers a usable kit.

## 10. Left to the builder

Voice allocation, the tick rate, the exact register rules of each hook, the display characters,
the key layout beyond section 4.1, and the names of the OS and the tool.
