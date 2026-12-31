#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <ostream>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "mirage/boot_rom.h"
#include "mirage/clocks.h"
#include "mirage/disasm6809.h"
#include "mirage/disk_image.h"
#include "mirage/machine.h"
#include "mirage/os_build.h"
#include "mirage/os_disk.h"
#include "mirage/panel.h"
#include "mirage/wav_writer.h"
#include "non_interactive.h"
#include "run_options.h"

using namespace mirage;

namespace {

int usage() {
  std::fputs(
      "usage:\n"
      "  mirage_cli disasm <file> [--org ADDR] [--from ADDR --to ADDR]\n"
      "      Linear 6809 disassembly of a raw binary. --org defaults to 0xF000 for\n"
      "      a 4096-byte file (the boot ROM), else 0. --from/--to (inclusive)\n"
      "      default to the whole file. Addresses accept 0x/$ hex or decimal.\n"
      "\n"
      "  mirage_cli run [--disk <img>] [--rom <bin>] [--seconds S]\n"
      "                 [--key NAME@T[:HOLD]]... [--note N:VEL@T:DUR]...\n"
      "                 [--midi-hex \"90 3C 64\"@T]...\n"
      "                 [--import \"FILE@T[,rate=R][,start=S][,end=E][,half=lower|upper]\n"
      "                            [,page=P][,normalize=0|1]\"]...\n"
      "                 [--audio-in \"FILE@T[,gain=G][,loop=0|1]\"]...\n"
      "                 [--wav out.wav --rate 48000] [--trace trace.txt [--trace-from T]]\n"
      "                 [--snapshot-out f] [--snapshot-in f] [--save-disk f]\n"
      "      Powers on and runs the machine headless for S emulated seconds\n"
      "      (default 10); without --disk the drive is empty. --rom replaces\n"
      "      the built-in boot ROM with a 4096-byte file. Times T are\n"
      "      seconds from power-on. NAME is a panel key in any case (LoadUpper,\n"
      "      K0..K9, Enter, Up, Down, Param, Value, Cancel, ...), held HOLD s\n"
      "      (default 0.1). --note sends note-on N VEL (channel 1) at T and\n"
      "      note-off at T+DUR. --trace writes one line per instruction from\n"
      "      --trace-from (default 0). At the end prints the display segments,\n"
      "      the illegal-opcode count, the FDC sectors read and the\n"
      "      emulated time in 0.5 us ticks (\"cycles\").\n"
      "      --import converts a WAV file (the Import WAV dialog's conversion) and\n"
      "      writes it into wave RAM at T: rate R Hz (10101-33333, default 29412),\n"
      "      the file from S to E seconds (default 0 to the end), the lower or upper\n"
      "      64 KB half, from 256-byte page P (0-255, default 0), peak-normalised\n"
      "      unless normalize=0. If the drive is busy at T it prints that the import\n"
      "      is refused and goes on. A file that cannot be read, or settings the\n"
      "      import refuses, exit 1 before the run; the file name cannot contain a\n"
      "      comma.\n"
      "      --audio-in plays a WAV file into the emulated audio input jack from T\n"
      "      at its own rate (resampled to --rate), times gain G (default 1; 1.0 is\n"
      "      full scale of the line path) and repeating if loop=1 (default 0). A\n"
      "      later --audio-in replaces the earlier from its T; when a file ends the\n"
      "      jack stays plugged in, silent. Without --wav the audio is still\n"
      "      rendered and discarded. A file that cannot be read exits 1 before the\n"
      "      run; the file name cannot contain a comma. At the end it prints\n"
      "      \"audio-in: FILE N frames played\" per entry (frames fed to the jack at\n"
      "      --rate).\n"
      "      --wav writes the audio as a 16-bit mono WAV at --rate (default 48000).\n"
      "      --snapshot-out writes the whole machine state (Machine::saveState) at\n"
      "      the end of the run. --snapshot-in loads one after power-on instead of\n"
      "      booting: --seconds and the event times are then relative to the loaded\n"
      "      state, and the snapshot carries its own disk (so no --disk).\n"
      "      --save-disk writes the disk in the drive (a 450,560-byte image) at the\n"
      "      end of the run, e.g. after saving a sound from the panel; it fails\n"
      "      (exit 1) if there is no disk, a track is unformatted or the file\n"
      "      cannot be written.\n"
      "\n"
      "  mirage_cli build-os PROJECT --source DIR --out FILE\n"
      "                      [--sounds-from DISK] [--asm EXE]\n"
      "      Assembles the OS modules in DIR chosen by the project file and writes a\n"
      "      bootable disk (.edm: Giebler format, else raw). --sounds-from starts\n"
      "      from a copy of that disk, so its sounds are kept. --asm is the asm6809\n"
      "      assembler; without it, asm6809 beside mirage_cli or on the PATH is used.\n"
      "      See docs/os-builder.md.\n",
      stderr);
  return 2;
}

std::optional<uint32_t> parseAddr(std::string_view s) {
  std::string t(s);
  int base = 0;
  if (!t.empty() && t[0] == '$') {
    t.erase(0, 1);
    base = 16;
  }
  if (t.empty()) return std::nullopt;
  char* end = nullptr;
  const unsigned long v = std::strtoul(t.c_str(), &end, base);
  if (*end != '\0' || v > 0xFFFF) return std::nullopt;
  return uint32_t(v);
}

int disasm(int argc, char** argv) {
  if (argc < 1) return usage();
  const std::string path = argv[0];
  std::optional<uint32_t> org, from, to;
  for (int i = 1; i < argc; ++i) {
    const std::string_view opt = argv[i];
    if (i + 1 >= argc) return usage();
    const auto v = parseAddr(argv[++i]);
    if (!v) {
      std::fprintf(stderr, "bad address for %s: %s\n", argv[i - 1], argv[i]);
      return 2;
    }
    if (opt == "--org") org = v;
    else if (opt == "--from") from = v;
    else if (opt == "--to") to = v;
    else return usage();
  }

  std::ifstream f(path, std::ios::binary);
  if (!f) {
    std::fprintf(stderr, "cannot open %s\n", path.c_str());
    return 1;
  }
  const std::vector<uint8_t> data{std::istreambuf_iterator<char>(f),
                                  std::istreambuf_iterator<char>()};
  if (data.empty()) {
    std::fprintf(stderr, "%s is empty\n", path.c_str());
    return 1;
  }
  const uint32_t base = org.value_or(data.size() == 4096 ? 0xF000u : 0u);
  const uint32_t last = base + uint32_t(data.size()) - 1;
  if (last > 0xFFFF) {
    std::fprintf(stderr, "%zu bytes at $%04X do not fit in 64 KB\n", data.size(), base);
    return 1;
  }
  const uint32_t start = from.value_or(base);
  const uint32_t stop = to.value_or(last);
  if (start < base || stop > last || start > stop) {
    std::fprintf(stderr, "range $%04X-$%04X is outside the file ($%04X-$%04X)\n", start, stop,
                 base, last);
    return 1;
  }

  // Bytes past the end of the file read as $FF (erased EPROM).
  const auto peek = [&](uint16_t a) -> uint8_t {
    return (a >= base && a <= last) ? data[a - base] : 0xFF;
  };
  for (uint32_t pc = start; pc <= stop;) {
    const Disasm d = disassemble6809(peek, uint16_t(pc));
    std::string bytes;
    for (int i = 0; i < d.length; ++i) {
      char b[4];
      std::snprintf(b, sizeof b, "%02X ", peek(uint16_t(pc + i)));
      bytes += b;
    }
    std::printf("%04X  %-15s %s\n", pc, bytes.c_str(), d.text.c_str());
    pc += uint32_t(d.length);
  }
  return 0;
}

// ---- run ---------------------------------------------------------------------

std::vector<uint8_t> readAll(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return {};
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// One trace line per instruction: cycle count, PC, instruction, registers.
void traceLine(std::ostream& out, Machine& m, uint16_t pc, const Regs& r) {
  const Disasm d = disassemble6809([&m](uint16_t a) { return m.peek(a); }, pc);
  char line[128];
  const int n = std::snprintf(
      line, sizeof line,
      "%10llu %04X  %-22s A=%02X B=%02X X=%04X Y=%04X U=%04X S=%04X DP=%02X CC=%02X\n",
      static_cast<unsigned long long>(m.cycles()), pc, d.text.c_str(), r.a, r.b, r.x, r.y, r.u,
      r.s, r.dp, r.cc);
  out.write(line, std::min<std::streamsize>(n, std::streamsize(sizeof line - 1)));
}

int run(int argc, char** argv) {
  auto parsed = cli::parseRunArgs(std::vector<std::string>(argv, argv + argc), "");
  if (const auto* err = std::get_if<cli::RunArgsError>(&parsed)) {
    if (err->message.empty()) return usage();
    std::fprintf(stderr, "%s%s", err->message.c_str(),
                 err->message.back() == '\n' ? "" : "\n");
    return err->exitCode;
  }
  cli::RunOptions& o = std::get<cli::RunOptions>(parsed);
  if (const std::string problem = cli::prepareImports(o); !problem.empty()) {
    std::fprintf(stderr, "%s\n", problem.c_str());
    return 1;
  }

  if (const std::string problem = cli::prepareAudioIn(o); !problem.empty()) {
    std::fprintf(stderr, "%s\n", problem.c_str());
    return 1;
  }

  const auto builtIn = builtInBootRom();
  const std::vector<uint8_t> rom =
      o.rom.empty() ? std::vector<uint8_t>(builtIn.begin(), builtIn.end()) : readAll(o.rom);
  if (rom.size() != Machine::kBootRomSize) {
    std::fprintf(stderr, "%s: cannot read a 4096-byte boot ROM\n", o.rom.c_str());
    return 1;
  }
  auto m = std::make_unique<Machine>(rom);  // large: keep it off the stack
  if (!o.disk.empty()) {
    try {
      m->insertDisk(DiskImage::loadFile(o.disk));
    } catch (const std::exception& e) {
      std::fprintf(stderr, "%s: %s\n", o.disk.c_str(), e.what());
      return 1;
    }
  }
  m->powerOn();
  if (!o.snapshotIn.empty()) {
    const std::vector<uint8_t> snap = readAll(o.snapshotIn);
    if (snap.empty()) {
      std::fprintf(stderr, "%s: cannot read the snapshot\n", o.snapshotIn.c_str());
      return 1;
    }
    try {
      m->loadState(snap);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "%s: not a usable snapshot (%s)\n", o.snapshotIn.c_str(), e.what());
      return 1;
    }
  }

  std::ofstream trace;
  if (!o.trace.empty()) {
    trace.open(o.trace, std::ios::binary);
    if (!trace) {
      std::fprintf(stderr, "cannot write %s\n", o.trace.c_str());
      return 1;
    }
  }
  Machine& mm = *m;
  std::vector<float> audio;
  cli::runSchedule(
      mm, o, [&trace, &mm](uint16_t pc, const Regs& r) { traceLine(trace, mm, pc, r); },
      o.wav.empty() ? nullptr : &audio, &std::cout);
  if (!o.wav.empty()) {
    try {
      writeWav(o.wav, audio, o.rate);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "%s\n", e.what());
      return 1;
    }
    double peak = 0, sumSq = 0;
    for (float x : audio) {
      peak = std::max(peak, double(std::fabs(x)));
      sumSq += double(x) * x;
    }
    const double rms = audio.empty() ? 0.0 : std::sqrt(sumSq / double(audio.size()));
    std::printf("wav: %s %zu samples at %d Hz, peak %.4f, rms %.4f\n", o.wav.c_str(),
                audio.size(), o.rate, peak, rms);
  }

  if (!o.saveDisk.empty()) {
    try {
      if (!m->disk()) throw DiskImageError("no disk in the drive");
      m->disk()->saveFile(o.saveDisk);
    } catch (const std::exception&) {
      std::fprintf(stderr, "cannot write %s\n", o.saveDisk.c_str());
      return 1;
    }
    std::printf("disk: %s %d bytes\n", o.saveDisk.c_str(), DiskImage::kImageBytes);
  }

  if (!o.snapshotOut.empty()) {
    const std::vector<uint8_t> snap = m->saveState();
    std::ofstream f(o.snapshotOut, std::ios::binary);
    f.write(reinterpret_cast<const char*>(snap.data()), std::streamsize(snap.size()));
    f.close();
    if (!f) {
      std::fprintf(stderr, "cannot write %s\n", o.snapshotOut.c_str());
      return 1;
    }
    std::printf("snapshot: %s %zu bytes\n", o.snapshotOut.c_str(), snap.size());
  }

  const DisplayState d = m->display();
  std::printf("display: %02X %02X\n", d.left, d.right);
  std::printf("illegal: %llu\n", static_cast<unsigned long long>(m->cpu().illegalCount()));
  std::printf("sectors: %llu\n", static_cast<unsigned long long>(m->fdc().sectorsRead()));
  std::printf("cycles: %llu\n", static_cast<unsigned long long>(m->cycles()));
  return 0;
}

// ---- build-os ----------------------------------------------------------------

int buildOs(int argc, char** argv) {
  if (argc < 1 || argv[0][0] == '-') return usage();
  const std::string projectPath = argv[0];
  std::string source, out, soundsFrom, assembler;
  for (int i = 1; i < argc; i += 2) {
    const std::string_view opt = argv[i];
    std::string* value = opt == "--source"        ? &source
                         : opt == "--out"         ? &out
                         : opt == "--sounds-from" ? &soundsFrom
                         : opt == "--asm"         ? &assembler
                                                  : nullptr;
    if (!value || i + 1 >= argc) return usage();
    *value = argv[i + 1];
  }
  if (source.empty() || out.empty()) return usage();

  const auto fail = [](const std::string& message) {
    std::fprintf(stderr, "%s\n", message.c_str());
    return 1;
  };
  std::ifstream file(projectPath, std::ios::binary);
  if (!file) return fail(projectPath + ": cannot be read");
  const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  file.close();

  std::error_code ec;  // set, with a false result, when `out` does not exist yet
  if (!soundsFrom.empty() && std::filesystem::equivalent(out, soundsFrom, ec))
    return fail(out + " would overwrite the disk the sounds come from");
  // Mistyping --out must not cost anyone their source, so only a disk image is replaced.
  if (std::filesystem::exists(out, ec)) {
    try {
      DiskImage::loadFile(out);
    } catch (const std::exception&) {
      return fail(out + " already exists and is not a disk image; choose another name");
    }
  }
  const auto exe =
      assembler.empty() ? os::findAssembler() : std::filesystem::path(assembler);
  if (exe.empty()) return fail("asm6809 was not found; give its place with --asm");

  try {
    DiskImage disk = soundsFrom.empty() ? os::blankOsDisk() : DiskImage::loadFile(soundsFrom);
    const os::BuildResult built = os::buildOs(os::loadSource(source), os::parseProject(text), exe);
    os::writeOs(disk, built.ram);
    std::string extension = std::filesystem::path(out).extension().string();
    for (char& c : extension) c = char(std::tolower(static_cast<unsigned char>(c)));
    disk.saveFile(out, extension == ".edm" ? DiskFormat::GieblerEdm : DiskFormat::Raw);
    std::printf("os: %d bytes, %d free\nwrote %s\n", built.codeBytes, built.freeBytes,
                out.c_str());
  } catch (const os::BuildError& e) {
    return fail(e.file.empty() ? projectPath + ": " + e.what() : e.what());
  } catch (const std::exception& e) {
    return fail(e.what());
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  cli::makeNonInteractive();
  if (argc >= 2 && std::string_view(argv[1]) == "disasm") return disasm(argc - 2, argv + 2);
  if (argc >= 2 && std::string_view(argv[1]) == "run") return run(argc - 2, argv + 2);
  if (argc >= 2 && std::string_view(argv[1]) == "build-os") return buildOs(argc - 2, argv + 2);
  return usage();
}
