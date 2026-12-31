#include "mirage/os_disk.h"

#include <algorithm>
#include <array>
#include <stdexcept>

#include "mirage/os_build.h"

namespace mirage::os {

DiskImage blankOsDisk() {
  DiskImage disk;
  const std::array<uint8_t, DiskImage::kTrackBytes> zeros{};
  for (int track = 0; track < DiskImage::kTracks; ++track) disk.setTrack(track, zeros);
  // Master tune 50, bend range 2, velocity sensitivity 30, balance 32 (stored doubled).
  constexpr uint8_t kSettings[] = {0x00, 0x32, 0x02, 0x1E, 0x40};
  std::array<uint8_t, 512> sector{};
  std::copy(std::begin(kSettings), std::end(kSettings), sector.begin());
  disk.writeSector(11, 5, sector);
  return disk;
}

void writeOs(DiskImage& disk, std::span<const uint8_t> ram) {
  if (ram.size() != size_t(kOsBytes)) throw std::invalid_argument("an OS image is 15,872 bytes");
  const auto write = [&](int track, int sector) {
    const size_t n = sector == 5 ? 512 : 1024;
    disk.writeSector(track, sector, ram.first(n));
    ram = ram.subspan(n);
  };
  for (int track = 0; track < 2; ++track)
    for (int sector = 0; sector < 6; ++sector) write(track, sector);
  for (int track = 2; track <= 10; ++track) write(track, 5);
}

}  // namespace mirage::os
