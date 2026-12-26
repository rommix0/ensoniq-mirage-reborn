#include "mirage/boot_rom.h"

namespace mirage {

std::span<const uint8_t, 4096> builtInBootRom() {
  static constexpr uint8_t rom[] = {
#include "boot_rom_data.inc"  // written by host/CMakeLists.txt from rom/boot.bin
  };
  return std::span<const uint8_t, 4096>(rom);  // does not compile unless it is 4096 bytes
}

bool isKnownBootRom(const std::array<uint8_t, 20>& sha1) {
  return sha1 == kBuiltInBootRomSha1 || sha1 == kOriginalBootRomSha1;
}

}  // namespace mirage
