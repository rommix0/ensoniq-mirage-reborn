#pragma once
#include <cstdint>
#include <span>

#include "mirage/disk_image.h"

namespace mirage::os {

// A formatted disk with default saved settings (track 11 sector 5) and no
// sounds. It needs writeOs before it boots.
DiskImage blankOsDisk();

// Writes an OS image (kOsBytes) to the sectors the boot ROM loads: tracks 0
// and 1, then sector 5 of tracks 2-10. Nothing else changes. Throws
// std::invalid_argument for another size, DiskImageError if a track is
// unformatted.
void writeOs(DiskImage& disk, std::span<const uint8_t> ram);

}  // namespace mirage::os
