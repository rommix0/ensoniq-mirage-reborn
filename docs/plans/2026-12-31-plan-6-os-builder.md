# OS Builder (Plan 6) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `mirage_cli build-os` turns a project file and a folder of 6809 modules into a bootable Mirage disk image.

**Architecture:** A JUCE-free library, `mirage_oskit`, parses module headers and project files, generates one include file, runs `asm6809` in a temporary folder, checks the result and lays it out on a `DiskImage`. `mirage_cli` is a thin front end; the form will use the same library later. Tests use a toy OS, so this plan does not wait for the real one.

**Tech Stack:** C++20, CMake, Catch2 v3.7.1, asm6809 2.17 (separate GPLv3 program).

**Spec:** `docs/specs/2026-12-31-modular-os-design.md`, sections 3, 4.3, 6 and 7.

**The three plans.** The spec covers three separately testable pieces:

| Plan | Piece | Where | When |
|---|---|---|---|
| 6 (this one) | Builder library and command | this repo | first: small, and Plan 7 uses it as its build tool |
| 7 | The OS, its modules and guide | a clean folder outside this repo | second. `2026-12-31-plan-7-modular-os.md` |
| 8, not written | The form | the desktop tool | after the disk builder's design, which decides the tool it lives in |

The spec's section 9 put the OS core first because speed is the main risk. That still holds within Plan 7, whose Task 3 is the speed test. Building this small tool first saves a throwaway build script there.

## Global Constraints

- The library is JUCE-free and links only `mirage_engine`. No emulator behaviour changes.
- `asm6809` is started with an argument list, never through a shell.
- Library images under `../disks and manuals` are never written. `--out` never equals `--sounds-from`.
- An OS image is 15,872 bytes, `$8000-$BDFF`: tracks 0 and 1 whole (sectors 0-5 in order), then sector 5 of tracks 2-10.
- LF line endings, C++20, `/W4` clean. Commit prefixes as in `AGENTS.md`. Branch: `plan-6-os-builder`.
- Tests that need `asm6809` skip when CMake's `MIRAGE_ASM6809` is not a file. Check the skip count.

## Review Focus

1. **A user folder with spaces or non-English letters** (`C:\Users\Jörg\My OS`). It must build. Pinned in Task 2.
2. **A project file edited by hand on Windows**: CRLF, a byte-order mark, trailing spaces. It must parse the same. Pinned in Task 1.
3. **A module that hangs or floods the assembler.** The build must stop after 20 s with a message, not freeze. Pinned in Task 2.
4. **Two modules that define the same option name**, one of them a user's own. A clear error naming both files, not an assembler message. Pinned in Task 1.
5. **Building onto a disk with sounds.** Every byte outside the OS sectors must be unchanged, and the source file untouched. Pinned in Task 3.

## File Structure

| File | Responsibility |
|---|---|
| `oskit/CMakeLists.txt` | Library `mirage_oskit` |
| `oskit/include/mirage/os_source.h`, `oskit/src/os_source.cpp` | Module headers, the OS folder, project files |
| `oskit/include/mirage/os_build.h`, `oskit/src/os_build.cpp` | Generated include, assembling, checks |
| `oskit/src/run_process.h`, `oskit/src/run_process.cpp` | Run a program with arguments, a working folder and a time limit |
| `oskit/include/mirage/os_disk.h`, `oskit/src/os_disk.cpp` | OS bytes to a `DiskImage` |
| `tests/fixtures/toy_os/` | `core.asm`, `tail.asm`, `modules/octave.asm`, `modules/trill.asm` |
| `tests/test_os_source.cpp`, `test_os_build.cpp`, `test_os_disk.cpp` | Tests |
| `tools/mirage_cli/main.cpp` | The `build-os` command |
| `docs/os-builder.md` | Project file, module header and command reference |

## The OS folder contract (Plan 7 relies on this)

- `core.asm` is assembled first, then the chosen modules in project order, then `tail.asm`.
- Before all of them comes a generated `gen.inc`. It holds one `EQU` per option and setting, `SHOW_LEFT` and `SHOW_RIGHT` (ROM font indexes), and one macro per hook, named `HOOK_<NAME>`. A macro contains a `JSR` for each chosen module that uses the hook, and is empty if none does.
- Hooks: `INIT TICK NOTE_ON NOTE_OFF CONTROL VOICE PITCH FILTER VOLUME KEY`.
- `core.asm` starts with `ORG $8000` and `RZB 8`, not `RMB`: asm6809 drops leading reserved space.
- `tail.asm` defines the label `codeend` after the last byte to load, and `varend` after the last variable.
- Header lines, in `core.asm` (general settings: `option` only) and in modules:

```
;@ name: Pitch bend
;@ about: Follows the pitch wheel.
;@ option: BEND_RANGE "Range in semitones" 0..12 = 2
;@ hook: PITCH bend_pitch
;@ needs: other_module
;@ conflicts: another_module
```

Project file:

```
# comment
show = n1
modules = bend, vibrato
BEND_RANGE = 2
```

---

### Task 1: Module headers and project files

**Files:** Create `oskit/CMakeLists.txt`, `os_source.h`, `os_source.cpp`, `tests/test_os_source.cpp`, the toy OS fixture. Modify `CMakeLists.txt` (add `oskit` after `host`), `tests/CMakeLists.txt`.

**Interfaces:**
- Produces, in `namespace mirage::os`:

```cpp
struct BuildError : std::runtime_error {   // what() is fit to show the user
  BuildError(std::string file, const std::string& message);
  std::string file;                        // the file at fault, or empty
};
enum class Hook : uint8_t { Init, Tick, NoteOn, NoteOff, Control, Voice, Pitch, Filter, Volume, Key };
struct Option { std::string symbol, label; int min = 0, max = 0, value = 0; };
struct Module {
  std::string id, name, about;             // id: file name without .asm
  std::vector<Option> options;
  std::vector<std::pair<Hook, std::string>> hooks;
  std::vector<std::string> needs, conflicts;
};
struct OsSource { std::filesystem::path dir; std::vector<Option> settings; std::vector<Module> modules; };
struct Project { std::string show = "--"; std::vector<std::string> modules; std::map<std::string, int> values; };

Module parseModule(const std::string& id, std::string_view text);
OsSource loadSource(const std::filesystem::path& dir);      // modules sorted by id
Project parseProject(std::string_view text);
std::string formatProject(const Project&);
void checkProject(const OsSource&, const Project&);         // throws BuildError
int glyphIndex(char c);                                      // ROM font index, -1 if none
```

- Ids match `[a-z][a-z0-9_]{0,31}`, symbols `[A-Za-z_][A-Za-z0-9_]{0,31}`.
- `glyphIndex` accepts `0-9 A b C d E F L n o P r U _ - ~ c u` in that order, indexes 0 to 26 (`rom/docs/SPEC.md` 7.3; `~` is the high bar).

- [ ] **Step 1: Write the fixture.** `core.asm` plays a 256-byte sawtooth on oscillator 0 with frequency word 1961 (440 Hz), calling `HOOK_TICK` in its main loop between storing the word to `outp` and writing it to the DOC. It enables no interrupts and opens voice 0's filter with `$F5E7` (A `$C0`, B 0, U `$E418`). Option `CORE_TUNE "Tune" 0..99 = 50` is declared and unused. `octave.asm` shifts `outp` left by `OCT_SHIFT` (`0..2 = 1`). `trill.asm` adds a quarter of `outp` to itself while bit 5 of a loop counter is clear.

- [ ] **Step 2: Write the failing tests**

```cpp
TEST_CASE("os: a module header is read") {
  auto m = parseModule("bend", ";@ name: Pitch bend\n;@ option: BEND_RANGE \"Range\" 0..12 = 2\n;@ hook: PITCH bend_pitch\n RTS\n");
  CHECK(m.name == "Pitch bend");
  REQUIRE(m.options.size() == 1);
  CHECK((m.options[0].min == 0 && m.options[0].max == 12 && m.options[0].value == 2));
  CHECK(m.hooks.at(0) == std::pair{Hook::Pitch, std::string("bend_pitch")});
}
TEST_CASE("os: header mistakes name the file and line") {
  CHECK_THROWS_WITH(parseModule("x", ";@ name: X\n;@ hook: NOPE f\n"), "x.asm:2: unknown hook NOPE");
  CHECK_THROWS_WITH(parseModule("x", ";@ name: X\n;@ option: A \"a\" 5..1 = 3\n"), "x.asm:2: the range 5..1 is empty");
  CHECK_THROWS_WITH(parseModule("x", " RTS\n"), "x.asm: no \";@ name:\" line");
}
TEST_CASE("os: a project survives Windows editing and a round trip") {
  auto p = parseProject("\xEF\xBB\xBFshow = n1 \r\nmodules = octave , trill\r\n# note\r\nOCT_SHIFT = 2\r\n");
  CHECK(p.show == "n1");
  CHECK(p.modules == std::vector<std::string>{"octave", "trill"});
  CHECK(p.values.at("OCT_SHIFT") == 2);
  CHECK(parseProject(formatProject(p)).values == p.values);
}
```

Also `os: checkProject refuses` with one `SECTION` each: an unknown module; an unknown setting; a value outside its range (message contains the label and `0..2`); a module listed twice; a missing `needs`; a `conflicts` pair; a `show` that is not two glyphs; and a symbol defined by two modules, where the message contains both file names.

- [ ] **Step 3: Run them.** `cmake --build build --config Debug --parallel`. Expected: the build fails, `os_source.h` not found.
- [ ] **Step 4: Implement `os_source.h` and `os_source.cpp`** with the signatures above.
- [ ] **Step 5: Run** `build/tests/Debug/mirage_tests.exe "os: *"`. Expected: all pass, none skipped.
- [ ] **Step 6: Commit** `feat(oskit): read OS modules and project files`

### Task 2: Assemble and check

**Files:** Create `run_process.h`, `run_process.cpp`, `os_build.h`, `os_build.cpp`, `tests/test_os_build.cpp`. Modify the root and `tests/` `CMakeLists.txt`: cache variable `MIRAGE_ASM6809` (FILEPATH, default from `find_program(asm6809)`), passed to the tests as a definition.

**Interfaces:**
- Consumes: Task 1's types.
- Produces:

```cpp
struct BuildResult { std::vector<uint8_t> ram; int codeBytes = 0, freeBytes = 0; };  // ram: 15,872 bytes
std::string generateInclude(const OsSource&, const Project&);
BuildResult buildOs(const OsSource&, const Project&, const std::filesystem::path& assembler);
// run_process.h
struct ProcessResult { int exitCode = 0; bool timedOut = false; std::string output; };  // stdout and stderr, first 64 KB
ProcessResult runProcess(const std::filesystem::path& exe, const std::vector<std::string>& args,
                         const std::filesystem::path& cwd, std::chrono::milliseconds limit);
```

- `codeBytes = codeend - $8000`, `freeBytes = $BE00 - codeend`.

- [ ] **Step 1: Write the failing tests** (`REQUIRE_ASSET(MIRAGE_ASM6809)` where the assembler runs)

```cpp
TEST_CASE("os: the generated include defines every hook") {
  auto inc = generateInclude(loadSource(kToyOs), parseProject("show = n1\nmodules = octave\nOCT_SHIFT = 2\n"));
  CHECK(inc.find("OCT_SHIFT EQU 2") != std::string::npos);
  CHECK(inc.find("CORE_TUNE EQU 50") != std::string::npos);
  CHECK(inc.find("SHOW_LEFT EQU 17") != std::string::npos);
  CHECK(inc.find("HOOK_TICK MACRO\n JSR oct_tick\n ENDM") != std::string::npos);
  CHECK(inc.find("HOOK_KEY MACRO\n ENDM") != std::string::npos);
}
TEST_CASE("os: a module left out takes no space") {
  auto plain = build(""), oct = build("octave"), tri = build("trill"), both = build("octave, trill");
  CHECK(plain.ram.size() == 15872);
  CHECK(plain.ram[8] == 0x7E);
  CHECK(plain.ram[14] == 0x7E);
  CHECK(both.codeBytes - plain.codeBytes ==
        (oct.codeBytes - plain.codeBytes) + (tri.codeBytes - plain.codeBytes));
}
```

`build(modules)` is a local helper. Further cases, each on a temporary copy of the toy OS:
  - `os: a mistake is reported by file and line`: `RTX` in `trill.asm` gives `BuildError` with `file == "modules/trill.asm"` and `RTX` in the message.
  - `os: too big is refused`: a module with `RZB 16000`; the message says how many bytes over.
  - `os: a misplaced core is refused`: `RZB 8` changed to `RMB 8`; the message contains `$8008`.
  - `os: variables may not reach the stack`: `varend` above `$BF00` is refused.
  - `os: it builds in a folder named "Jörg OS"`.
  - `os: a stuck assembler is stopped`: `runProcess` on a program that waits (`cmake -E sleep 30`) with a 500 ms limit returns `timedOut` within 5 s.

- [ ] **Step 2: Run them.** Expected: the build fails, `os_build.h` not found.
- [ ] **Step 3: Implement `runProcess`.** Windows: `CreateProcessW` with each argument quoted by the `CommandLineToArgvW` rules, `CREATE_NO_WINDOW`, and a job object that kills on close. Others: `fork`/`execv`, killed on timeout. Read the pipe while waiting, so a flood of output cannot block the child.
- [ ] **Step 4: Implement `generateInclude` and `buildOs`.** `buildOs` calls `checkProject`, copies the OS folder to a new temporary folder and works there with relative names only: asm6809 takes 8-bit file names, so the user's own path must never reach it. Command: `-B -o os.bin -s os.sym gen.inc core.asm modules/<id>.asm... tail.asm`, limit 20 s. Symbol values in `os.sym` are decimal (`name<TAB>equ<TAB>32912`). Then require: `codeend` and `varend` exist; `os.bin` is exactly `codeend - $8000` bytes; `$7E` at offsets 8, 11 and 14; `codeend <= $BE00`; `varend <= $BF00`. Pad `ram` with zeros. Remove the temporary folder on every path.
- [ ] **Step 5: Run** the `os: *` tests with `-DMIRAGE_ASM6809=<path to asm6809.exe>`. Expected: pass, none skipped.
- [ ] **Step 6: Commit** `feat(oskit): assemble an OS and check the result`

### Task 3: Lay it out and boot it

**Files:** Create `os_disk.h`, `os_disk.cpp`, `tests/test_os_disk.cpp`.

**Interfaces:**
- Consumes: `BuildResult`, `DiskImage`.
- Produces: `DiskImage blankOsDisk();` and `void writeOs(DiskImage& disk, std::span<const uint8_t> ram);`

`blankOsDisk` has 80 formatted tracks of zeros, so its sound directory (track 32 sector 5) says there are no sounds. Track 11 sector 5 starts `00 32 02 1E 40`: master tune 50, bend range 2, velocity sensitivity 30, balance 32 (stored doubled).

- [ ] **Step 1: Write the failing tests**
  - `os: the OS lands on its sectors`: `ram[i] = uint8_t(i * 7 + i / 256)`. Read tracks 0 and 1, sectors 0-5, then sector 5 of tracks 2-10, and require the joined bytes to equal `ram`.
  - `os: sounds are left alone`: on a disk filled with a pattern, every byte outside those sectors is unchanged after `writeOs`.
  - `os: writeOs wants 15,872 bytes`: another size throws `std::invalid_argument`.
  - `os: every toy combination boots and plays`: for `""`, `octave`, `trill` and `octave, trill`, run a `Machine` on the built-in ROM for 6 s, then render 1 s. Require no illegal opcodes. The pitch is 440 Hz ±1% plain and 880 Hz ±1% with `octave`; with `trill`, 100 ms windows differ by more than 5%.
- [ ] **Step 2: Run them.** Expected: the build fails, `os_disk.h` not found.
- [ ] **Step 3: Implement both functions** with `DiskImage::setTrack` and `writeSector`.
- [ ] **Step 4: Run the tests.** Expected: pass, none skipped. Then the full suite: no existing test changes.
- [ ] **Step 5: Commit** `feat(oskit): write an OS onto a disk image`

### Task 4: The command, the guide, the release

**Files:** Modify `tools/mirage_cli/main.cpp`, the root `CMakeLists.txt` (link `mirage_oskit`, add `cli_build_os_*` tests), `README.md`, `AGENTS.md` (layout table). Create `docs/os-builder.md`.

**Interfaces:**
- Produces: `mirage_cli build-os PROJECT --source DIR --out FILE [--sounds-from DISK] [--asm EXE]`
  - Prints `os: N bytes, M free`, then `wrote FILE`. Exit 0; 1 on failure, message on stderr; 2 on a usage error.
  - `--sounds-from` starts from a copy of that disk. The output is `.edm` if the name ends so, otherwise raw.
  - Without `--asm`: `asm6809` beside `mirage_cli`, then on the PATH, else exit 1 with `asm6809 was not found; give its place with --asm`.

- [ ] **Step 1: Write the failing CLI tests** with `mirage_cli_test`: no arguments (2, usage); a missing project (1); a good build (0, `^os: [0-9]+ bytes, [0-9]+ free/wrote `); `--out` naming the same file as `--sounds-from` through a different spelling of its path (1, `would overwrite the disk the sounds come from`), after which the file is unchanged.
- [ ] **Step 2: Run** `ctest --test-dir build -C Debug -R cli_build_os`. Expected: FAIL.
- [ ] **Step 3: Implement the command.** Compare paths with `std::filesystem::equivalent`. Save with `DiskImage::saveFile`, which is atomic.
- [ ] **Step 4: Run them.** Expected: PASS. Then `mirage_cli run --disk <the output> --seconds 7` prints `illegal: 0`.
- [ ] **Step 5: Write `docs/os-builder.md`**: the contract above, the command, the error messages and a five-line example.
- [ ] **Step 6: Extend the release recipe in `README.md`**: ship `asm6809` beside `mirage_cli`, with `COPYING.GPL` and the asm6809 source archive of the same version. The Linux recipe builds it from that archive.
- [ ] **Step 7: Commit** `feat(cli): build-os makes a bootable disk from an OS project`

### Task 5: Hand over to the clean folder

Done by a session on this side. It writes no OS code.

- [ ] **Step 1: Create** `Ensoniq Mirage/Mirage Modular OS/`, a new git repository holding exactly:
  - `docs/PLAN.md`, a copy of Plan 7; `docs/DESIGN.md`, a copy of the spec; `docs/SPEC.md`, a copy of `rom/docs/SPEC.md`; `docs/os-builder.md`;
  - `docs/datasheets/` and `docs/manuals/`, copied from the boot ROM project's permitted sets;
  - `tools/mirage_cli.exe`, a Release build from this plan, and `tools/asm6809.exe` with its licence;
  - `tools/stock_sound.py`, see step 2;
  - `disks/os32`, for black-box comparison only; `LICENSE`; an empty `SOURCES.md` and `QUESTIONS.md`;
  - `CLAUDE.md`: Plan 7's "Stay clean" section and the folder table.
- [ ] **Step 2: Write `tools/stock_sound.py`** with `fill_internal(sector: bytearray, half: int)`. OS 3.2 plays a sound only if the parameter sector also holds its internal pointers and block lists (wavesample bytes 0-7, sector bytes 193-480), and it does not rebuild them on load. The function fills them in from the documented parameters. Test it on this side: for the library's in-use wavesamples it reproduces the stored lists (97% did on 2026-12-31; look at the rest), and a generated sound plays in tune under `EnsoniqOS/os32`.
- [ ] **Step 3: Check** that a search of the folder for `mirage.bin`, `boot-rom.md` and `resmos32` finds no such file.
- [ ] **Step 4: Tell the owner** to start Plan 7 in a new session opened in that folder.

### Task 6: Bring the OS back (after Plan 7)

- [ ] **Step 1:** Copy its `os/` folder to `emulator/os/`, with a `README.md` that says where changes are made, as `rom/README.md` does.
- [ ] **Step 2:** Add `tests/test_modular_os.cpp`: all 32 feature combinations build, boot, show the `show` text and play MIDI note 60 with no illegal opcodes.
- [ ] **Step 3:** Run the full suite. Expected: pass, and no skips on a machine with the assembler.
- [ ] **Step 4:** Commit `feat(os): add the modular OS`
