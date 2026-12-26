# Built-in boot ROM: design

Approved by the owner, 2026-12-26.

**Goal.** Nobody needs Ensoniq's `mirage.bin`. The clean-room ROM (`rom/`) replaces it.

**Approaches.** Built into the binaries (chosen: it cannot go missing), or shipped as a
separate file (a smaller change, but the ROM prompt and the lookup would stay).

**Design**

- `mirage_host` embeds `rom/boot.bin` (`builtInBootRom()`). The app, the plugin and
  `mirage_cli` use it unless told otherwise. No ROM prompt at start.
- The original stays optional: *Machine → Boot ROM* in the app and the plugin, `--rom` in the
  CLI. The choice is saved under a new key, `customRomPath`. The old `romPath`, which earlier
  versions saved by themselves, no longer selects the ROM.
- Both ROMs are known (`isKnownBootRom`), so the plugin mutes and fast-forwards the
  calibration of either. The original's range `$F571-$F5E6` covers both.
- A plugin project holds the SHA-1 of its ROM and only runs with that ROM. The plugin looks for
  it among the built-in ROM and every place a ROM was ever found (including the old `romPath`
  and `mirage.bin` beside the bundle), and asks for it if none matches.
- `mirage.bin` leaves the repo and the releases. It stays in the git history; rewriting that is
  a separate decision.
- Tests run on the built-in ROM. The few about the original's own quirks need
  `MIRAGE_ORIGINAL_ROM` (default `mirage.bin` in the repo root, git-ignored) and skip without it.
