#pragma once
#include <cstdint>

namespace mirage {

inline constexpr uint32_t kMasterClockHz = 8'000'000;
// The DOC divides the master clock into two clocks (clocks-and-midi.md): CAS at
// 2 MHz, which clocks the VIA and the ACIA, and E at 1 MHz, which clocks the CPU.
// Emulated time is counted in CAS cycles ("ticks", 0.5 us) everywhere outside
// the CPU core: Machine::cycles(), the device tick() calls and the constants below.
inline constexpr uint32_t kBusClockHz = 2'000'000;
inline constexpr uint32_t kCpuClockHz = 1'000'000;
inline constexpr uint32_t kTicksPerCpuCycle = kBusClockHz / kCpuClockHz;
// One MIDI byte on the wire: 10 bits (start + 8 data + stop) at 31250 baud.
inline constexpr double kMidiByteSeconds = 10.0 / 31250.0;
// Floppy: 250 kbit/s MFM = one data byte every 32 us (64 ticks); 300 rpm =
// one index pulse every 200 ms (400000 ticks).
inline constexpr uint32_t kFdcBitRate = 250'000;
inline constexpr uint32_t kFdcByteCycles = kBusClockHz * 8 / kFdcBitRate;
inline constexpr uint32_t kDiskRpm = 300;
inline constexpr uint32_t kDiskIndexCycles = kBusClockHz * 60 / kDiskRpm;
// DOC A/D readings of the wheels at rest (A/D mux 2 and 3). The OS takes its
// pitch-wheel centre from whatever it reads at boot (filters.md 4).
inline constexpr uint8_t kPitchWheelRest = 0x80;
inline constexpr uint8_t kModWheelRest = 0x00;

}  // namespace mirage
