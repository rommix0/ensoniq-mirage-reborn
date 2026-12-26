# The built-in boot ROM

`boot.bin` is a clean-room replacement for the Mirage's 4 KB boot ROM, free software under
the project's licence (AGPL-3.0-or-later). The app, the plugin and `mirage_cli` have it built in.

It was written from `docs/SPEC.md`, a description of behaviour only, by an implementer with no
access to Ensoniq's ROM or to notes on it. This folder is a copy: the ROM's own project, with
its tests and its log of sources, is separate, and changes are made there, never here. Anyone
who has read `docs/hardware/boot-rom.md` or the original ROM must not edit `src/`.

To rebuild it (needs Python 3 and [asm6809](https://www.6809.org.uk/asm6809/) on the PATH):

    python rom/src/build.py

That writes `rom/build/boot.bin`, which must be identical to `rom/boot.bin`.

- SHA-1 `3f5a3738d43c320c877c6ffa48c5a8ff7e4864e8`
- Calibration code `$F571-$F5E3`
- To install a new version: replace `boot.bin`, `src/` and `docs/SPEC.md`, and update
  `kBuiltInBootRomSha1` in `host/include/mirage/boot_rom.h`.
