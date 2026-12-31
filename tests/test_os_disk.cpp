#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <vector>

#include "asset_paths.h"
#include "mirage/boot_rom.h"
#include "mirage/disk_image.h"
#include "mirage/machine.h"
#include "mirage/os_disk.h"
#include "toy_os.h"

using namespace mirage;

namespace {

std::vector<uint8_t> pattern(size_t n) {
  std::vector<uint8_t> v(n);
  for (size_t i = 0; i < n; ++i) v[i] = uint8_t(i * 7 + i / 256);
  return v;
}

bool osSector(int track, int sector) { return track < 2 || (track <= 10 && sector == 5); }

// Hz, from rising zero crossings; a crossing counts once the signal has been
// below a third of the peak.
double pitch(const float* audio, size_t n, double rate) {
  float peak = 0;
  for (size_t i = 0; i < n; ++i) peak = std::max(peak, audio[i]);
  double first = 0, last = 0;
  int count = 0;
  bool low = false;
  for (size_t i = 1; i < n; ++i) {
    if (audio[i] < -peak / 3) low = true;
    if (!low || audio[i] < 0) continue;
    low = false;
    last = double(i) - audio[i] / (audio[i] - audio[i - 1]);
    if (count++ == 0) first = last;
  }
  return count > 1 ? (count - 1) * rate / (last - first) : 0;
}

}  // namespace

TEST_CASE("os: the OS lands on its sectors") {
  const auto ram = pattern(15872);
  auto disk = os::blankOsDisk();
  os::writeOs(disk, ram);
  std::vector<uint8_t> joined;
  for (int track = 0; track < DiskImage::kTracks; ++track)
    for (int sector = 0; sector < 6; ++sector) {
      if (!osSector(track, sector)) continue;
      std::vector<uint8_t> s(size_t(disk.sectorSize(track, sector)));
      disk.readSector(track, sector, s);
      joined.insert(joined.end(), s.begin(), s.end());
    }
  CHECK(joined == ram);
}

TEST_CASE("os: a new disk has saved settings and no sounds") {
  const auto disk = os::blankOsDisk();
  CHECK(disk.formattedTracks() == DiskImage::kTracks);
  std::vector<uint8_t> s(512);
  disk.readSector(11, 5, s);
  CHECK(std::vector<uint8_t>(s.begin(), s.begin() + 6) ==
        std::vector<uint8_t>{0x00, 0x32, 0x02, 0x1E, 0x40, 0x00});
  disk.readSector(32, 5, s);
  CHECK(s.back() == 0);
}

TEST_CASE("os: sounds are left alone") {
  const auto before = pattern(DiskImage::kImageBytes);
  auto disk = DiskImage::fromBytes(before);
  os::writeOs(disk, std::vector<uint8_t>(15872, 0xEE));
  const auto after = disk.toBytes();
  int changed = 0;
  for (size_t i = 0; i < before.size(); ++i) {
    const int track = int(i / 5632), sector = int(i % 5632 / 1024);
    if (!osSector(track, sector)) changed += before[i] != after[i];
  }
  CHECK(changed == 0);
}

TEST_CASE("os: writeOs wants 15,872 bytes") {
  auto disk = os::blankOsDisk();
  CHECK_THROWS_AS(os::writeOs(disk, std::vector<uint8_t>(15871)), std::invalid_argument);
}

TEST_CASE("os: every toy combination boots and plays") {
  REQUIRE_ASSET(kAssembler);
  constexpr int kRate = 48000, kWindow = kRate / 10;
  for (const std::string modules : {"", "octave", "trill", "octave, trill"}) {
    CAPTURE(modules);
    auto disk = os::blankOsDisk();
    os::writeOs(disk, buildToy(modules).ram);
    auto m = std::make_unique<Machine>(builtInBootRom());
    m->insertDisk(std::move(disk));
    m->powerOn();
    m->runCycles(12'000'000);  // 6 s in 0.5 us ticks
    std::vector<float> audio(kRate);
    m->render(audio.data(), audio.size(), kRate);
    CHECK(m->illegalOps() == 0);

    double low = 1e9, high = 0;
    for (int at = 0; at + kWindow <= kRate; at += kWindow) {
      const double hz = pitch(audio.data() + at, kWindow, kRate);
      low = std::min(low, hz);
      high = std::max(high, hz);
    }
    const double base = modules.starts_with("octave") ? 880 : 440;
    // The trill switches faster than a window, so windows blend its two notes.
    if (modules.ends_with("trill")) {
      CHECK(low > base * 0.99);
      CHECK(high > low * 1.05);
    } else {
      CHECK(low == Catch::Approx(base).epsilon(0.01));
      CHECK(high == Catch::Approx(base).epsilon(0.01));
    }
  }
}
