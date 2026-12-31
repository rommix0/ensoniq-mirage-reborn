![](interface.png)

# Ensoniq Mirage Reborn

A cycle-level emulator of the Ensoniq Mirage DSK-8 sampler that runs the
original OS from the original disk images (Triton's Soundprocess disks
included). It comes as a standalone app and as a VST3 plugin. No ROM file is
needed: a free, clean-room boot ROM is built in ([`rom/`](rom/README.md)).

It emulates the hardware: the 6809 CPU, the WD1772 floppy controller, the DOC
5503 sound chip, the VIA, the ACIA (MIDI), the voice filters and the analog
input stage. The Mirage's own software does everything else, as on a real unit:
play it over MIDI, edit sounds from the front panel, save them to disk, format
blank disks, import WAV files into wave RAM, and sample from the computer's
audio input.

Disk images for use with this emulator can be grabbed here:
[Ensoniq Mirage disks and manuals](https://github.com/rommix0/mirage_disk_and_manuals).

This is an early release, and a program created with the assistance of Claude.
If you notice anything off, please raise an issue. Pull requests are also
welcome.

| Part               | What it is                                                                                                |
| ------------------ | --------------------------------------------------------------------------------------------------------- |
| `engine/`          | `mirage_engine`: the chips and the machine, JUCE-free and deterministic, with exact snapshots             |
| `host/`            | `mirage_host`: real-time host (`RealtimeHost`), disk sessions, MIDI input feeding; JUCE-free              |
| `oskit/`           | `mirage_oskit`: builds custom OS disks from 6809 modules ([`docs/os-builder.md`](docs/os-builder.md))     |
| `rom/`             | the built-in clean-room boot ROM, its source and its specification                                        |
| `app/`             | the JUCE 8 standalone, `Mirage.exe`, with a replica front panel ([`docs/app.md`](docs/app.md))            |
| `plugin/`          | the JUCE 8 VST3 plugin, `Mirage.vst3`, the same machine inside a DAW ([`docs/plugin.md`](docs/plugin.md)) |
| `tools/mirage_cli` | headless runs, disassembly, WAV rendering, scripted panel keys, building an OS disk                       |
| `tests/`           | Catch2 unit and end-to-end tests (`ctest`)                                                                |
| `docs/`            | the design specs, the plans, the hardware notes and the guides                                            |

## Running a release

Download the latest `Mirage-<version>-win64.zip` from
[Releases](https://github.com/rommix0/mirage_reborn/releases), unzip it and
start `Mirage.exe`; nothing needs installing. *File → Open Disk Image...* a Mirage disk (for
example `SND-A01.img` from the Factory Library) and it boots from it, then play
it from a MIDI keyboard chosen in *MIDI*. To boot another disk later: *Open*,
then *Machine → Reset*. `Mirage guide.md` in the zip is the full guide.

For the plugin, copy the `Mirage.vst3` folder into `C:\Program Files\Common Files\VST3` (or add the unzipped folder to your
DAW's VST3 paths). `Mirage plugin guide.md` is its guide.

On Linux, unpack `Mirage-<version>-linux-x64.tar.gz` and run `./Mirage`; the plugin
goes in `~/.vst3`. 0.4.0 needs Ubuntu 24.04, Debian 13, Fedora 39 or newer.

## Building and testing

You need Visual Studio 2019 (MSVC x64), CMake 3.20+ and git. Clone the disk
library next to this repo as `disks and manuals`, where the build and the tests
look for it by default:

```
git clone https://github.com/rommix0/mirage_reborn.git
git clone https://github.com/rommix0/mirage_disk_and_manuals.git "disks and manuals"
cd mirage_reborn
```

Then, from the repo root:

```
cmake -S . -B build -G "Visual Studio 16 2019" -A x64
cmake --build build --config Debug --parallel
ctest --test-dir build -C Debug --parallel 8 --output-on-failure
```

The first configure fetches Catch2 and JUCE 8.0.4 from git, and the first build
takes several minutes. `-DMIRAGE_BUILD_APP=OFF` skips the app and the plugin.
From Git Bash use `--parallel`, not `-- /m`.

**Build Release for live play**; the Debug build is unoptimised and may glitch:

```
cmake --build build --config Release --target MirageApp MiragePlugin_VST3 mirage_cli --parallel
```

| Target              | Output                                                         |
| ------------------- | -------------------------------------------------------------- |
| `MirageApp`         | `build/app/MirageApp_artefacts/Release/Mirage.exe`             |
| `MiragePlugin_VST3` | `build/plugin/MiragePlugin_artefacts/Release/VST3/Mirage.vst3` |
| `mirage_cli`        | `build/Release/mirage_cli.exe`                                 |

(`MiragePlugin` alone builds only the plugin's shared-code library, not the
`.vst3`.)

### The boot ROM and the disk library

The boot ROM, `rom/boot.bin`, is built into the app, the plugin and
`mirage_cli`, and the tests boot it. Two CMake cache variables locate files of
your own:

- `MIRAGE_ORIGINAL_ROM`, Ensoniq's original boot ROM, is optional and defaults to
  `mirage.bin` in the repo root (git-ignored). Only a few tests about that ROM's
  own quirks use it.
- `MIRAGE_ASSET_ROOT`, the disk library, defaults to `../disks and manuals`.
  The tests use these files under it: `Factory Library/IMG/SND-A01.img`,
  `SND-A02.img`, `SND-A04.img`; `EnsoniqOS/os32`, `masos`, `resmos32.s`,
  `fmt2`; `MetascapeMetaSounds/mp1.edm`;
  `Soundprocess/Soundprocess OS/Soundprocess OS.img`;
  `Soundprocess/Soundprocess Sound Packs/*.img`; `Soundprocess/TritonSoundprocess/`
  (`SP1.EDM`-`SP6.EDM`, `SoundProcess_Vol1.edm`-`Vol7.edm`, `SNDPROCS.EDM`,
  `Triton - Soundprocess OS.edm`); and `DaDash Collection/M_10.EDM`-`M_12.EDM`.

Override either with `-DMIRAGE_ORIGINAL_ROM=<file>` / `-DMIRAGE_ASSET_ROOT=<path>`; an
existing build directory keeps its cached values until you pass new ones. Tests
that need a missing asset skip, so check the skip count, not only the pass
count (`ctest` prints them as "Not Run" or "Skipped").

## The standalone app (`app/`)

A replica front panel, menus, audio and MIDI devices, disk open and save, New
Blank Disk, Import WAV, and sampling from an audio input. It opens raw
450,560-byte images and Giebler `.edm` files (by content) and saves in the
format a disk was read in. The app keeps the real machine's timing: disks load
at floppy speed and the boot filter-calibration tones are heard. The full
guide, with the menus, shortcuts, threading model, decisions, the acceptance
checklists and the known limitations, is [`docs/app.md`](docs/app.md).

It starts with the built-in boot ROM; *Machine → Boot ROM* can switch to a ROM
file of your own, such as the original `mirage.bin`. Settings are
kept in `%APPDATA%\MirageEmulator\MirageEmulator.settings`.
`Mirage.exe --panel-png out.png` renders the front panel to a PNG and exits;
`Mirage.exe --import-dialog-png in.wav out.png` does the same for the Import WAV
dialog.

## The VST3 plugin (`plugin/`)

`Mirage.vst3` is the same machine as a VST3 instrument (Windows x64). It mutes
the boot calibration tones and makes disk loads near-instant; the DAW project
stores the whole machine. Copy it to `C:\Program Files\Common Files\VST3` or
add its folder to your DAW's VST3 paths. It uses the built-in boot ROM; a
project saved with the original one (as all from 0.3.0 are) still needs that
file, which the plugin looks for and otherwise asks for. Guide (with the `MIRAGE_PLUGIN_ROM` test override):
[`docs/plugin.md`](docs/plugin.md).

## The command-line tool (`mirage_cli`)

`mirage_cli run` boots the machine headless and scripts it: `--disk`, `--note`,
`--key` (front-panel presses), `--midi-hex`, `--import`, `--audio-in`, `--wav`,
`--save-disk`, `--snapshot-in`/`--snapshot-out` and `--trace`.
`mirage_cli disasm` is a linear 6809 disassembler. Run either with no arguments
for the full usage. The examples below run from the repo root with
`build/Release` on `PATH`.

The OS needs about 17.7 s of emulated time after power-on to load a factory
disk's first sound, so a note fired earlier plays nothing; start notes at 19 s
or later. Boot timing is in `docs/hardware/boot-rom.md` sections 13.5 and 13.6.

### Rendering a note to a WAV

```
mirage_cli run --disk "../disks and manuals/Factory Library/IMG/SND-A04.img" --note 48:100@19:3 --seconds 23 --wav a04.wav
```

### Saving the disk from a headless run

`--save-disk out.img` writes the disk in the drive (a 450,560-byte raw image)
at the end of the run, for example after the OS has saved a sound from `--key`
presses:

```
mirage_cli run --disk "../disks and manuals/Factory Library/IMG/SND-A01.img" --key Param@19 --key K1@20 --key K1@21 --key K1@22 --key Enter@23 --seconds 33 --save-disk edited.img
```

It exits 1 if there is no disk, a track is unformatted or the file cannot be
written. `--disk` also reads a Giebler `.edm` file (detected by content); the
disk file formats are in `docs/hardware/fdc.md`.

### Importing a WAV into wave RAM

```
mirage_cli run --disk "../disks and manuals/Factory Library/IMG/SND-A01.img" --import "sine.wav@18,rate=29412,half=lower,page=0" --note 48:100@19:2 --seconds 22 --wav out.wav
```

`--import "FILE@T[,rate=R][,start=S][,end=E][,half=lower|upper][,page=P][,normalize=0|1]"`
converts the file and writes it into wave RAM at T seconds of emulated time.
The drive must be idle (SND-A01 loads until about 15.7 s); the OS plays the
imported bytes through whatever wavesample start, end and tuning its sound
already has. See `docs/app.md` ("WAV import") for the halves and the pitch
hint.

### Sampling from the audio input jack

```
mirage_cli run --disk "../disks and manuals/Factory Library/IMG/SND-A01.img" --audio-in "sine.wav@18,gain=0.08,loop=1" --key SampleLower@19 --key Enter@22 --note 52:100@26:0.5 --seconds 27 --wav sampled.wav
```

`--audio-in "FILE@T[,gain=G][,loop=0|1]"` plays a WAV file into the emulated
input jack from T seconds of emulated time, at its own rate (resampled to
`--rate`), times gain G (default 1), repeating with `loop=1`. Repeat the option
to change the input later; a later entry replaces the earlier from its T. The
example boots SND-A01, feeds a 440 Hz sine, and the OS samples it into the
lower half (Sample Lower, then Enter once the level-detect display is up); the
note at 26 s plays it back. The mic input (parameter 75 off, the default) is 11
times hotter than line and clips a full-scale sine, hence `gain=0.08`. How the
OS samples is in `docs/hardware/filters.md` section 3.3.

## Making a release zip

Bump `VERSION` in `app/CMakeLists.txt` and `plugin/CMakeLists.txt` (both
targets) and commit. Then build from a clean clone of `main` with the C++
runtime linked in, so the binaries run on a PC without the Visual C++
redistributable. `dist/` and `build-dist/` are git-ignored. From the repo root
in Git Bash:

```
V=0.4.0
ASM=<unpacked asm6809-2.17-w64>  ASM_SOURCE=<asm6809-2.17.tar.gz>
git clone . build-dist/src
cmake -S build-dist/src -B build-dist/out -G "Visual Studio 16 2019" -A x64 -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build build-dist/out --config Release --target MirageApp MiragePlugin_VST3 mirage_cli --parallel
mkdir -p dist/Mirage-$V-win64 && cd dist/Mirage-$V-win64
cp ../../build-dist/out/app/MirageApp_artefacts/Release/Mirage.exe ../../build-dist/out/Release/mirage_cli.exe .
cp -r ../../build-dist/out/plugin/MiragePlugin_artefacts/Release/VST3/Mirage.vst3 .
cp ../../LICENSE ../../README.md ../../app/resources/fonts/OFL-Michroma.txt .
cp ../../docs/app.md "Mirage guide.md" && cp ../../docs/plugin.md "Mirage plugin guide.md"
cp ../../docs/os-builder.md "Mirage OS builder guide.md"
mkdir asm6809 && cp "$ASM/asm6809.exe" . && cp "$ASM/COPYING.GPL" "$ASM_SOURCE" asm6809/
cd .. && powershell -Command "Compress-Archive -Path Mirage-$V-win64 -DestinationPath Mirage-$V-win64.zip -Force"
```

`mirage_cli build-os` runs the [asm6809](https://www.6809.org.uk/asm6809/) assembler, so it ships
beside `mirage_cli`. It is a separate program under GPL-3.0-or-later: its licence and the source
archive of the same version go in the `asm6809` folder. For Linux, build it from that source archive
(`./configure && make`) and copy `src/asm6809`.

The Linux tarball is built in WSL on **Ubuntu 24.04** (glibc 2.39, GCC 13). Linux
binaries only load where glibc and libstdc++ are new enough: this one needs glibc
2.38 and GLIBCXX 3.4.32, so Ubuntu 24.04, Debian 13, Fedora 39 or newer. It does
not start on Ubuntu 22.04 or Debian 12 (0.3.0 was built on 22.04 for them). The
packages:

```
sudo apt-get install -y g++ cmake ninja-build git pkg-config libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxcomposite-dev
```

Clone inside WSL, build with `cmake -G Ninja -DCMAKE_BUILD_TYPE=Release` and the same three
targets, lay out `Mirage-$V-linux-x64` like the win64 folder (`Mirage`, `mirage_cli`,
`Mirage.vst3` from `MiragePlugin_artefacts/Release/VST3`) and `tar -czf` it there, which
keeps the files executable. This prints the newest versions the binaries need; if they
change, update the paragraph above and "Running a release":

```
for f in Mirage mirage_cli Mirage.vst3/Contents/x86_64-linux/Mirage.so; do objdump -T "$f" | grep -oE 'GLIBC(XX)?_[0-9.]+' | sort -uV | awk -F_ '{m[$1]=$0} END {for (k in m) print m[k]}'; done
```

`LICENSE` goes with the binaries as the AGPL requires, and `OFL-Michroma.txt`
because the panel font embedded in the exe asks for its licence to travel with
it.

## Licence

Copyright (C) 2026 rommix0. Mirage Reborn is free software under the GNU Affero
General Public License, version 3 or (at your option) any later version; see
[`LICENSE`](LICENSE). Source: <https://github.com/rommix0/mirage_reborn>.

The app and the plugin use JUCE 8 under its AGPLv3 option. The plugin also
builds in the VST3 SDK that JUCE bundles, under its GPLv3 option (its
`pluginterfaces` are Steinberg VST3 Licence or GPLv3; its `base` and
`public.sdk` files are BSD-style). The engine and `mirage_host` contain no JUCE
code.

The built-in boot ROM is part of this project and under the same licence. It was
written from a description of the original's behaviour, without access to its
code ([`rom/README.md`](rom/README.md)). The licence does not cover any disk
image or Ensoniq's own boot ROM; they are not part of this project's work.

Panel lettering: the "Mirage" wordmark is traced from a photo of a DSK panel
(`tools/fonts/trace_wordmark.py`) and the "DIGITAL SAMPLING KEYBOARD" legend
uses the Michroma font (SIL Open Font License 1.1, licence in
`app/resources/fonts/`), a free stand-in for the panel's Microgramma-style face.
Both are embedded in the exe.
