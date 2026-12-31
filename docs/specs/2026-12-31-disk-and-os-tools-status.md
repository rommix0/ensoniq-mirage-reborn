# Making disks and operating systems: where things stand

Date: 2026-12-31. A status note, not a design. Work was paused here by the owner.

## The aim

What the owner asked for:

- Build new Mirage disks from one's own samples.
- Let people make their own operating system, programmers and non-programmers alike.
- One modular OS, with a form for choosing features and open source. No visual builder.

## Done

| Part | State |
|---|---|
| Feasibility | Yes. The sound format is known well enough to write disks that play under OS 3.2 |
| [Modular OS design](2026-12-31-modular-os-design.md) | Approved by the owner |
| [Plan 6](../plans/2026-12-31-plan-6-os-builder.md), the builder | Tasks 1-5 done: the `oskit/` library, `mirage_cli build-os` and [its guide](../os-builder.md). 602 of 602 tests passed on Windows. On local `main` |
| [Plan 7](../plans/2026-12-31-plan-7-modular-os.md), the OS | All nine tasks done, in the separate folder `Mirage Modular OS` (own git repository, `e5059f9`). The boxes in the plan were never ticked |

The OS plays Mirage sounds over MIDI with 8 voices. It has five optional modules: pitch bend,
vibrato, second oscillator, sustain pedal and panel shortcuts. The owner compared it with OS 3.2
by ear and, after one round of corrections, said the sounds "sound right".

Nothing has been pushed: neither the 9 commits on this repository's `main` nor the OS folder.

## Not done

1. **Plan 6, Task 6:** copy the OS into `emulator/os/` and test all 32 feature combinations here.
2. **The disk builder:** no design yet. See below.
3. **Plan 8, the form:** waits for the disk builder's design, since both live in one desktop tool.
4. **Checks by the owner:** programs 2-4, the pitch wheel and the pedal by hand (with
   `build/listening/this-os.img` in the OS folder), and a real Mirage.
5. **Small known faults in the builder:**
   - Windows folder names outside the PC's language setting do not work (in the guide).
   - A misspelt hook routine is reported without its module's name.
   - Errors in subfolders other than `modules/` do not show the source line.
   - `.ASM` in capitals is ignored, and `Show` with a capital is not understood.
   - The assembler's messages can be repeated.
   - On Linux the time limit is not checked while the assembler keeps printing.
   - On Windows an inherited pipe could delay a build. This matters for the form.

## The disk builder so far

Known limits of the machine and its format:

- A disk holds three lower and three upper sounds.
- A sound has 64 KB of 8-bit audio, about 2 seconds at 30 kHz, shared by up to 8 samples
  (wavesamples), and 4 programs.
- OS 3.2 plays keys up to the lower sound's highest top key from the lower sound, and the rest
  from the upper one. The split is not a fixed note.
- OS 3.2 also needs its internal pointers and block lists in each sound, and does not rebuild them
  on loading. `tools/stock_sound.py` in the OS folder writes them. Its rule matches 98% of 5,989
  library samples. The modular OS ignores them.

Not worked out:

- The exact rule for the end markers OS 3.2 writes into the audio when a loop or end changes.
- Soundprocess's own sound format.

Settled by the approved OS design: one desktop tool holds both the disk builder and the OS form.
**Try it** plays a disk in the emulator engine inside the tool. Saving never overwrites a disk
that sounds were taken from.

**The open question,** asked but not answered: what would the first disk be made from, and what
would it be used for? The answer decides what the tool is built around: preparing samples, laying
them out on the keyboard, packing many short hits, or reworking sounds from old disks.

## Keep in mind when resuming

- The modular OS's source is written only in its own folder, by a session that has not seen notes
  on Ensoniq's software. Sessions opened in this project have. Task 6 only copies.
- Faults found in the OS are fixed there, then copied over again.
