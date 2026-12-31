# Building a Mirage OS

`mirage_cli build-os` puts a Mirage operating system together from a folder of 6809 source files
and a small project file, and writes a disk image that boots in the emulator. The builder knows
nothing about any particular OS; it relies on the folder contract below.

It needs the [asm6809](https://www.6809.org.uk/asm6809/) assembler (GPL-3.0-or-later, a separate
program).

## The command

```
mirage_cli build-os PROJECT --source DIR --out FILE [--sounds-from DISK] [--asm EXE]
```

| Part | Meaning |
|---|---|
| `PROJECT` | The project file |
| `--source DIR` | The OS folder |
| `--out FILE` | The disk image to write: Giebler format if the name ends in `.edm`, otherwise 450,560 raw bytes. An existing disk image is replaced; any other existing file is refused |
| `--sounds-from DISK` | Start from a copy of this disk. Only its OS is replaced; sounds, sequences and saved settings stay. It is never written |
| `--asm EXE` | The assembler. Without it, `asm6809` beside `mirage_cli`, then on the PATH |

It prints `os: N bytes, M free` and `wrote FILE`. The exit code is 0, 1 for a failure (the reason
is on stderr) or 2 for a wrong command line.

## Project files

```
# My OS
show = n1
modules = bend, vibrato
BEND_RANGE = 2
```

- `show`: the two characters on the display after start-up, from `0-9 A b C d E F L n o P r U _ -`,
  `~` (a high bar), `c` and `u`. Default `--`.
- `modules`: the features to include. The order is the order in which they are called.
- Every other line sets an option. Options left out keep their default. A value for a module that is
  not included is ignored.

## The OS folder

| File | Contents |
|---|---|
| `core.asm` | Always included, first |
| `modules/<id>.asm` | One feature each. `<id>`: a-z, 0-9 and `_`, starting with a letter |
| `tail.asm` | Always included, last |

The files may `INCLUDE` others by a path relative to the OS folder. Files and folders whose names
start with a dot are ignored. A module may keep its own variables at its end (`RMB`); they count as
part of the OS's size. Characters outside plain ASCII are allowed only in comments and strings.

**The generated file.** Before `core.asm` comes `gen.inc`, which the builder writes. It holds:

- one `EQU` for each option of the core and of the chosen modules;
- `SHOW_LEFT` and `SHOW_RIGHT`, the `show` characters as indexes into the boot ROM's font;
- one macro per hook, `HOOK_<NAME>`, with a `JSR` for each chosen module that uses it. A hook
  nobody uses is an empty macro, so it costs nothing.

The hooks are `INIT TICK NOTE_ON NOTE_OFF CONTROL VOICE PITCH FILTER VOLUME KEY`. What each one
passes in registers is up to the core.

**What the builder requires:**

- `core.asm` starts with `ORG $8000` and `RZB 8` (not `RMB`: asm6809 leaves out reserved space at
  the start of its output), then three `JMP`s: `$8008` IRQ, `$800B` FIRQ, `$800E` start.
- `tail.asm` defines `codeend` after the last byte to load and `varend` after the last variable.
- `codeend` is at most `$BE00`, `varend` at most `$BF00`. The stack is above that.

`$8011-$802D` is overwritten with the disk's saved settings during start-up, and the boot ROM's tick
uses `$802E-$8037`. See [`rom/docs/SPEC.md`](../rom/docs/SPEC.md).

## Module headers

```
;@ name: Pitch bend
;@ about: Follows the pitch wheel.
;@ option: BEND_RANGE "Range in semitones" 0..12 = 2
;@ hook: PITCH bend_pitch
;@ needs: other_module
;@ conflicts: another_module
```

Only `name` is required. `option`, `hook`, `needs` and `conflicts` may appear more than once. An
option is a symbol, a label, a range and a default. `core.asm` may have `option` lines too, for
settings that belong to no module.

A complete module, which plays everything an octave higher in the tests' toy OS
(`tests/fixtures/toy_os`):

```
;@ name: Octave up
;@ hook: TICK oct_tick
oct_tick ASL outp+1
        ROL outp
        RTS
```

## When it fails

| Message | What to do |
|---|---|
| `x.asm:2: ...` | A `;@` line in that module is wrong |
| `... modules/x.asm:13: ...` | asm6809 refused that line, which is shown below the message |
| `... a character the assembler does not know` | Retype the spaces, dashes and quotes on the line shown; they were probably pasted |
| `the assembler did not read this file to its end` | Remove an `END` line, or close an `IF` |
| `the OS is N bytes too big` | Leave a module out |
| `the variables end N bytes too far` | The same; the variables would reach the stack |
| `core.asm must start with ORG $8000 and RZB 8 ...` | The three jumps are not where the boot ROM expects them |
| `the assembler was stopped` | It ran for more than 20 seconds |
| `... would overwrite ...`, `... is not a disk image` | Choose another name for `--out` |

On Windows, the names on the command line can only use characters of the PC's own language setting
(`Jörg` works on a Western European or US PC, `日本` does not).

A disk that builds is not a disk that works: play it in the emulator first. Nothing made with this
has been tried on a real Mirage.
