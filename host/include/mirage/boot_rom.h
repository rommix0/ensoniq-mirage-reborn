#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace mirage {

// The clean-room boot ROM built into the emulator (rom/README.md), and its SHA-1.
std::span<const uint8_t, 4096> builtInBootRom();
inline constexpr std::array<uint8_t, 20> kBuiltInBootRomSha1 = {
    0x3f, 0x5a, 0x37, 0x38, 0xd4, 0x3c, 0x32, 0x0c, 0x87, 0x7c,
    0x6f, 0xfa, 0x48, 0xc5, 0xa8, 0xff, 0x7e, 0x48, 0x64, 0xe8};

// SHA-1 of Ensoniq's original boot ROM (mirage.bin, 4096 bytes), which is optional.
inline constexpr std::array<uint8_t, 20> kOriginalBootRomSha1 = {
    0xec, 0x6e, 0xa5, 0x61, 0x3e, 0xea, 0xfd, 0x21, 0xd8, 0xf3,
    0xa7, 0x43, 0x1a, 0x35, 0xa6, 0xff, 0x16, 0xee, 0xd5, 0x6d};

// The filter-calibration routine, $F571-$F5E6 (boot-rom.md 9). It returns to its
// caller (the OS) by RTS; the original's only jump out is JMP $FC91, the "O.S."
// error. The built-in ROM's ends at $F5E3, with unused bytes up to $F5E6, so the
// one range fits both. The output gate (Machine::setOutputMuteRange) keys on it.
inline constexpr uint16_t kCalibrationRoutineFirst = 0xF571, kCalibrationRoutineLast = 0xF5E6;

// True when `sha1` (Machine::romSha1()) is the hash of one of these two ROMs.
bool isKnownBootRom(const std::array<uint8_t, 20>& sha1);

}  // namespace mirage
